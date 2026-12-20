#include <Arduino.h>
#include <WiFi.h>

#include <ctime>
#include <string>
#include <vector>

#include <gobuddy/console_state.h>
#include <gobuddy/format.h>
#include <gobuddy/time_util.h>

#include "app_config.h"
#include "opencode_api.h"
#include "setup_portal.h"
#include "touch.h"
#include "ui.h"

namespace {

constexpr uint32_t kGoBaseMs = 60000;
constexpr uint32_t kConsoleBaseMs = 300000;
constexpr uint32_t kMaxBackoffMs = 1800000;
constexpr uint32_t kAuthRetryMs = 300000;
constexpr uint32_t kWifiRetryMs = 30000;
constexpr uint32_t kNtpRetryMs = 15000;
constexpr uint32_t kWifiConnectTimeoutMs = 20000;
constexpr uint32_t kNtpWaitMs = 15000;
constexpr time_t kMinValidTime = 1700000000;
constexpr time_t kNtpResyncSec = 6 * 3600;

enum class Page { Go, Billing, ApiKeys };

struct AppState {
  AppConfig cfg;
  Page page = Page::Go;

  std::string userId;
  std::string workspaceId;

  gobuddy::GoUsage goUsage;
  bool haveGo = false;
  bool goAuth = false;
  int goAuthCode = 0;
  bool goStale = false;
  const char* goMessage = "CONNECTING WIFI...";
  uint32_t nextGoAt = 0;
  uint32_t goIntervalMs = kGoBaseMs;

  gobuddy::BillingPeriod period;
  gobuddy::UsageStats stats;
  bool haveStats = false;
  bool statsTransient = false;
  std::vector<gobuddy::ApiKeyUsage> apiKeys;
  size_t keyPage = 0;
  bool haveKeys = false;
  bool keysTransient = false;
  bool consoleAuth = false;
  int consoleAuthCode = 0;
  uint32_t nextConsoleAt = 0;
  uint32_t consoleIntervalMs = kConsoleBaseMs;

  bool wifiWasConnected = false;
  bool timeWasOk = false;
  uint32_t nextWifiAt = 0;
  uint32_t nextNtpAt = 0;
  time_t lastNtpSyncAt = 0;
  int64_t lastDay = -1;
  time_t lastMinuteKey = -1;
  bool dirty = true;
};

AppState app;

bool isDue(uint32_t now, uint32_t at) {
  return static_cast<int32_t>(now - at) >= 0;
}

uint32_t nextBackoff(uint32_t current, uint32_t cap) {
  return current >= cap / 2 ? cap : current * 2;
}

GoView makeGoView(time_t now) {
  GoView view;
  view.nowEpoch = static_cast<int64_t>(now);
  if (app.goAuth) {
    view.kind = PageViewKind::AuthError;
    view.authCode = app.goAuthCode;
    return view;
  }
  if (app.haveGo) {
    view.kind = PageViewKind::Data;
    view.usage = app.goUsage;
    view.stale = app.goStale;
    return view;
  }
  view.kind = PageViewKind::Message;
  view.message = app.goMessage;
  return view;
}

BillingView makeBillingView() {
  BillingView view;
  if (app.consoleAuth) {
    view.kind = PageViewKind::AuthError;
    view.authCode = app.consoleAuthCode;
    return view;
  }
  if (!app.haveStats) {
    view.kind = PageViewKind::Message;
    view.message = app.statsTransient ? "CONSOLE DATA\nUNAVAILABLE" : "FETCHING DATA...";
    return view;
  }
  view.kind = PageViewKind::Data;
  view.period = app.period;
  view.stats = app.stats;
  view.stale = app.statsTransient;
  return view;
}

KeysView makeKeysView() {
  KeysView view;
  if (app.consoleAuth) {
    view.kind = PageViewKind::AuthError;
    view.authCode = app.consoleAuthCode;
    return view;
  }
  if (!app.haveKeys) {
    view.kind = PageViewKind::Message;
    view.message = app.keysTransient ? "CONSOLE DATA\nUNAVAILABLE" : "FETCHING DATA...";
    return view;
  }
  view.kind = PageViewKind::Data;
  view.keys = app.apiKeys;
  view.page = app.keyPage;
  view.stale = app.keysTransient;
  return view;
}

void renderCurrentPage() {
  const time_t now = std::time(nullptr);
  if (app.page == Page::Go) {
    uiRenderGo(makeGoView(now));
  } else if (app.page == Page::Billing) {
    uiRenderBilling(makeBillingView());
  } else {
    uiRenderKeys(makeKeysView());
  }
}

void startSetupPortal() {
  Serial.println("[setup] opening configuration portal");
  uiShowSetup();
  runSetupPortal(app.cfg);
  ESP.restart();
}

bool connectWifiBlocking() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(app.cfg.ssid.c_str(), app.cfg.wifiPass.c_str());
  const uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED &&
         static_cast<uint32_t>(millis() - start) < kWifiConnectTimeoutMs) {
    delay(100);
  }
  return WiFi.status() == WL_CONNECTED;
}

bool syncTimeBlocking() {
  configTime(0, 0, "pool.ntp.org", "time.google.com");
  const uint32_t start = millis();
  while (std::time(nullptr) < kMinValidTime &&
         static_cast<uint32_t>(millis() - start) < kNtpWaitMs) {
    delay(100);
  }
  return std::time(nullptr) >= kMinValidTime;
}

void pollGo(uint32_t ms) {
  gobuddy::GoUsage fresh;
  const ApiResult result = fetchGoUsage(app.cfg, fresh);
  app.dirty = true;
  if (result.status == ApiStatus::Ok) {
    app.goUsage = fresh;
    app.haveGo = true;
    app.goAuth = false;
    app.goAuthCode = 0;
    app.goStale = false;
    app.goMessage = "";
    app.goIntervalMs = kGoBaseMs;
    app.nextGoAt = ms + app.goIntervalMs;
    Serial.println("[go] ok");
  } else if (result.status == ApiStatus::Auth) {
    app.goAuth = true;
    app.goAuthCode = result.code;
    app.goIntervalMs = kAuthRetryMs;
    app.nextGoAt = ms + kAuthRetryMs;
    Serial.printf("[go] auth error (%d)\n", result.code);
  } else {
    app.goStale = app.haveGo;
    if (!app.haveGo) {
      app.goMessage = "NO GO DATA YET\nRETRYING...";
    }
    app.goIntervalMs = nextBackoff(app.goIntervalMs, kMaxBackoffMs);
    app.nextGoAt = ms + app.goIntervalMs;
    Serial.println("[go] transient failure");
  }
}

void finishConsoleRound(uint32_t ms, bool roundAuth, int roundAuthCode, bool roundTransient) {
  const gobuddy::ConsoleRoundKind kind =
      roundAuth ? gobuddy::ConsoleRoundKind::Auth
                : (roundTransient ? gobuddy::ConsoleRoundKind::Transient : gobuddy::ConsoleRoundKind::Clean);
  const gobuddy::ConsoleRoundState previous(app.consoleAuth, app.consoleAuthCode, app.consoleIntervalMs);
  const gobuddy::ConsoleRoundState next =
      gobuddy::nextConsoleRoundState(previous, kind, roundAuthCode, kConsoleBaseMs, kAuthRetryMs, kMaxBackoffMs);
  app.consoleAuth = next.auth;
  app.consoleAuthCode = next.authCode;
  app.consoleIntervalMs = next.intervalMs;
  app.nextConsoleAt = ms + next.intervalMs;
  app.dirty = true;
  if (roundAuth) {
    Serial.printf("[console] auth error (%d)\n", roundAuthCode);
  }
}

void pollConsole(uint32_t ms, time_t now) {
  bool roundAuth = false;
  int roundAuthCode = 0;
  bool roundTransient = false;

  if (app.userId.empty()) {
    std::string userId;
    std::string workspaceId;
    const ApiResult result = fetchIdentity(app.cfg, userId, workspaceId);
    if (result.status == ApiStatus::Ok) {
      app.userId = userId;
      app.workspaceId = workspaceId;
      Serial.println("[console] identity ok");
    } else if (result.status == ApiStatus::Auth) {
      roundAuth = true;
      roundAuthCode = result.code;
      Serial.printf("[console] identity auth error (%d)\n", result.code);
    } else {
      roundTransient = true;
      app.statsTransient = true;
      app.keysTransient = true;
      Serial.println("[console] identity transient failure");
    }
    if (roundAuth || roundTransient) {
      finishConsoleRound(ms, roundAuth, roundAuthCode, roundTransient);
      return;
    }
  }

  if (!app.haveGo) {
    // The Go monthly meter reset anchors the billing period.
    app.statsTransient = true;
    app.keysTransient = true;
    app.nextConsoleAt = ms + 5000;
    app.dirty = true;
    return;
  }

  const gobuddy::BillingPeriod freshPeriod(
      gobuddy::oneMonthBeforeUtc(app.goUsage.monthly.resetsAt), app.goUsage.monthly.resetsAt);
  char from[11];
  char to[11];
  gobuddy::periodSummaryDates(freshPeriod.startsAt, freshPeriod.resetsAt,
                              static_cast<int64_t>(now), from, to);
  gobuddy::UsageStats freshStats;
  const ApiResult statsResult =
      fetchPeriodStats(app.cfg, app.workspaceId, app.userId, from, to, freshStats);
  if (statsResult.status == ApiStatus::Ok) {
    app.period = freshPeriod;
    app.stats = freshStats;
    app.haveStats = true;
    app.statsTransient = false;
    Serial.println("[console] stats ok");
  } else if (statsResult.status == ApiStatus::Auth) {
    roundAuth = true;
    roundAuthCode = statsResult.code;
    Serial.printf("[console] stats auth error (%d)\n", statsResult.code);
  } else {
    app.statsTransient = true;
    roundTransient = true;
    Serial.println("[console] stats transient failure");
  }

  if (!roundAuth) {
    std::vector<gobuddy::ApiKeyUsage> freshKeys;
    const ApiResult keysResult = fetchApiKeyUsage(app.cfg, app.workspaceId, from, to, freshKeys);
    if (keysResult.status == ApiStatus::Ok) {
      app.apiKeys.swap(freshKeys);
      app.haveKeys = true;
      app.keysTransient = false;
      const size_t pages = gobuddy::apiKeyPageCount(app.apiKeys);
      if (app.keyPage >= pages) {
        app.keyPage = pages - 1;
      }
      Serial.printf("[console] keys ok (%u keys)\n",
                    static_cast<unsigned>(app.apiKeys.size()));
    } else if (keysResult.status == ApiStatus::Auth) {
      roundAuth = true;
      roundAuthCode = keysResult.code;
      Serial.printf("[console] keys auth error (%d)\n", keysResult.code);
    } else {
      app.keysTransient = true;
      roundTransient = true;
      Serial.println("[console] keys transient failure");
    }
  }

  finishConsoleRound(ms, roundAuth, roundAuthCode, roundTransient);
}

}  // namespace

void setup() {
  Serial.begin(115200);
  uiBegin();
  touchBegin();
  app = AppState();
  app.cfg = config_store::load();

  if (!app.cfg.complete()) {
    Serial.println("[boot] incomplete configuration; opening setup portal");
    uiShowSetup();
    runSetupPortal(app.cfg);
    ESP.restart();
  }

  const uint32_t start = millis();
  app.goMessage = "CONNECTING WIFI...";
  renderCurrentPage();

  if (!connectWifiBlocking()) {
    app.wifiWasConnected = false;
    app.goMessage = "WIFI FAILED\nHOLD 10S TO SET UP\nRETRYING...";
    app.nextWifiAt = start + kWifiRetryMs;
    app.dirty = true;
    Serial.println("[net] wifi connect failed");
    return;
  }

  app.wifiWasConnected = true;
  Serial.println("[net] wifi connected");
  app.goMessage = "SYNCING TIME...";
  renderCurrentPage();

  if (!syncTimeBlocking()) {
    app.timeWasOk = false;
    app.nextNtpAt = millis() + kNtpRetryMs;
    app.dirty = true;
    Serial.println("[time] NTP not ready yet");
    return;
  }

  const time_t now = std::time(nullptr);
  app.timeWasOk = true;
  app.lastNtpSyncAt = now;
  app.lastDay = gobuddy::utcDayNumber(static_cast<int64_t>(now));
  app.goMessage = "FETCHING DATA...";
  app.nextGoAt = millis();
  app.nextConsoleAt = millis();
  app.dirty = true;
  Serial.println("[time] synchronized");
}

void loop() {
  const uint32_t ms = millis();
  const time_t now = std::time(nullptr);
  const bool timeOk = now >= kMinValidTime;

  // Touch: OpenSetup starts the portal immediately; a quick tap flips the page.
  const gobuddy::TouchLogic::Event touchEvent = touchPoll(ms);
  if (touchEvent == gobuddy::TouchLogic::Event::OpenSetup) {
    startSetupPortal();
  } else if (touchEvent == gobuddy::TouchLogic::Event::Tap) {
    if (app.page == Page::Go) {
      app.page = Page::Billing;
    } else if (app.page == Page::Billing) {
      app.page = Page::ApiKeys;
      app.keyPage = 0;
    } else {
      const size_t pages = gobuddy::apiKeyPageCount(app.apiKeys);
      if (app.keyPage + 1 < pages) {
        ++app.keyPage;
      } else {
        app.keyPage = 0;
        app.page = Page::Go;
      }
    }
    app.dirty = true;
  }

  const bool wifiUp = WiFi.status() == WL_CONNECTED;
  if (wifiUp != app.wifiWasConnected) {
    app.wifiWasConnected = wifiUp;
    app.dirty = true;
    if (wifiUp) {
      app.nextWifiAt = ms;
      app.nextNtpAt = ms;
      app.nextGoAt = ms;
      app.nextConsoleAt = ms;
      if (!app.haveGo && !app.goAuth) {
        app.goMessage = timeOk ? "FETCHING DATA..." : "SYNCING TIME...";
      }
      Serial.println("[net] wifi connected");
    } else {
      app.timeWasOk = false;
      app.goStale = true;
      app.statsTransient = true;
      app.keysTransient = true;
      app.nextWifiAt = ms + kWifiRetryMs;
      if (!app.haveGo && !app.goAuth) {
        app.goMessage = "WIFI LOST\nHOLD 10S TO SET UP\nRETRYING...";
      }
      Serial.println("[net] wifi lost");
    }
  }

  if (!wifiUp) {
    if (isDue(ms, app.nextWifiAt)) {
      WiFi.begin(app.cfg.ssid.c_str(), app.cfg.wifiPass.c_str());
      app.nextWifiAt = ms + kWifiRetryMs;
    }
  }

  if (wifiUp && !timeOk) {
    if (isDue(ms, app.nextNtpAt)) {
      configTime(0, 0, "pool.ntp.org", "time.google.com");
      app.nextNtpAt = ms + kNtpRetryMs;
    }
    if (!app.haveGo && !app.goAuth) {
      app.goMessage = "SYNCING TIME...";
    }
    app.timeWasOk = false;
  }

  if (wifiUp && timeOk && !app.timeWasOk) {
    app.timeWasOk = true;
    app.lastNtpSyncAt = now;
    app.lastDay = gobuddy::utcDayNumber(static_cast<int64_t>(now));
    if (!app.haveGo && !app.goAuth) {
      app.goMessage = "FETCHING DATA...";
    }
    app.nextGoAt = ms;
    app.nextConsoleAt = ms;
    app.dirty = true;
    Serial.println("[time] synchronized");
  }

  if (wifiUp && timeOk && app.timeWasOk && app.lastNtpSyncAt > 0 &&
      (now - app.lastNtpSyncAt) >= kNtpResyncSec) {
    configTime(0, 0, "pool.ntp.org", "time.google.com");
    app.lastNtpSyncAt = now;
  }

  if (timeOk) {
    const int64_t day = gobuddy::utcDayNumber(static_cast<int64_t>(now));
    if (app.lastDay < 0) {
      app.lastDay = day;
    } else if (day != app.lastDay) {
      app.lastDay = day;
      app.nextGoAt = ms;
      app.nextConsoleAt = ms;
      app.dirty = true;
      Serial.println("[time] UTC day changed; refreshing");
    }
  }

  // ponytail: HTTPS calls block for up to ~15 s, so a tap during a fetch can be
  // missed; move touch capture to an ISR if that becomes noticeable.
  if (wifiUp && timeOk) {
    if (isDue(ms, app.nextGoAt)) {
      pollGo(ms);
    }
    if (isDue(ms, app.nextConsoleAt)) {
      pollConsole(ms, std::time(nullptr));
    }
  }

  const time_t renderNow = std::time(nullptr);
  const bool renderTimeOk = renderNow >= kMinValidTime;
  const time_t minuteKey = renderTimeOk ? renderNow / 60 : -1;
  if (app.dirty || minuteKey != app.lastMinuteKey) {
    renderCurrentPage();
    app.lastMinuteKey = minuteKey;
    app.dirty = false;
  }
}
