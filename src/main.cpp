#include <Arduino.h>
#include <PubSubClient.h>
#include <WiFi.h>

#include <cstdio>
#include <ctime>
#include <string>
#include <vector>

#include <gobuddy/format.h>
#include <gobuddy/json_parse.h>

#include "app_config.h"
#include "setup_portal.h"
#include "touch.h"
#include "ui.h"

namespace {

constexpr uint32_t kWifiRetryMs = 30000;
constexpr uint32_t kNtpRetryMs = 15000;
constexpr uint32_t kWifiConnectTimeoutMs = 20000;
constexpr uint32_t kNtpWaitMs = 15000;
constexpr uint32_t kMqttRetryMinMs = 2000;
constexpr uint32_t kMqttRetryMaxMs = 30000;
constexpr uint32_t kInactivityScreenSaverMs = 10UL * 60UL * 1000UL;
constexpr uint16_t kMqttBufferSize = 8192;
constexpr time_t kMinValidTime = 1700000000;
constexpr time_t kNtpResyncSec = 6 * 3600;

enum class Page { Go, Billing, ApiKeys, ApiKeyTokens };

struct AppState {
  AppConfig cfg;
  Page page = Page::Go;

  std::string stateTopic;
  std::string statusTopic;
  std::string availabilityTopic;
  std::string mqttClientId;

  gobuddy::GoUsage goUsage;
  bool haveGo = false;
  gobuddy::BillingPeriod period;
  gobuddy::UsageStats stats;
  bool haveStats = false;
  std::vector<gobuddy::ApiKeyUsage> apiKeys;
  bool haveKeys = false;
  size_t keyPage = 0;
  size_t tokenPage = 0;

  gobuddy::StatusUpdate status;
  bool haveStatus = false;
  bool haveAvailability = false;
  bool backendOnline = false;

  bool mqttConnected = false;
  uint32_t nextMqttAt = 0;
  uint32_t mqttBackoffMs = kMqttRetryMinMs;

  bool wifiWasConnected = false;
  bool timeWasOk = false;
  uint32_t nextWifiAt = 0;
  uint32_t nextNtpAt = 0;
  time_t lastNtpSyncAt = 0;
  time_t lastMinuteKey = -1;
  bool screenSaver = false;
  uint32_t lastActivityMs = 0;
  const char* goMessage = "CONNECTING WIFI...";
  bool dirty = true;
};

AppState app;
WiFiClient wifiClient;
PubSubClient mqttClient(wifiClient);

bool isDue(uint32_t now, uint32_t at) {
  return static_cast<int32_t>(now - at) >= 0;
}

uint32_t nextBackoff(uint32_t current, uint32_t cap) {
  return current >= cap / 2 ? cap : current * 2;
}

bool linkStale() {
  return !app.mqttConnected;
}

bool backendDown() {
  return app.haveAvailability && !app.backendOnline;
}

bool forcedStale() {
  return linkStale() || backendDown();
}

GoView makeGoView(time_t now) {
  GoView view;
  view.nowEpoch = static_cast<int64_t>(now);
  if (app.haveStatus && app.status.go.state == gobuddy::SourceState::Auth) {
    view.kind = PageViewKind::AuthError;
    view.authCode = app.status.go.code;
    return view;
  }
  if (app.haveGo) {
    view.kind = PageViewKind::Data;
    view.usage = app.goUsage;
    view.stale = forcedStale() || (app.haveStatus && app.status.go.state == gobuddy::SourceState::Stale);
    return view;
  }
  view.kind = PageViewKind::Message;
  if (!app.mqttConnected) {
    view.message = app.goMessage;
  } else if (backendDown()) {
    view.message = "BACKEND OFFLINE\nHOLD 10S TO SET UP\nRETRYING...";
  } else if (app.haveStatus && app.status.go.state == gobuddy::SourceState::Stale) {
    view.message = "NO GO DATA YET\nRETRYING...";
  } else {
    view.message = app.goMessage;
  }
  return view;
}

BillingView makeBillingView() {
  BillingView view;
  if (app.haveStatus && app.status.stats.state == gobuddy::SourceState::Auth) {
    view.kind = PageViewKind::AuthError;
    view.authCode = app.status.stats.code;
    return view;
  }
  if (!app.haveStats) {
    view.kind = PageViewKind::Message;
    const bool stale = forcedStale() ||
                       (app.haveStatus && app.status.stats.state == gobuddy::SourceState::Stale);
    view.message = stale ? "CONSOLE DATA\nUNAVAILABLE" : "FETCHING DATA...";
    return view;
  }
  view.kind = PageViewKind::Data;
  view.period = app.period;
  view.stats = app.stats;
  view.stale = forcedStale() || (app.haveStatus && app.status.stats.state == gobuddy::SourceState::Stale);
  return view;
}

KeysView makeKeysView(bool tokens) {
  KeysView view;
  if (app.haveStatus && app.status.keys.state == gobuddy::SourceState::Auth) {
    view.kind = PageViewKind::AuthError;
    view.authCode = app.status.keys.code;
    return view;
  }
  if (!app.haveKeys) {
    view.kind = PageViewKind::Message;
    const bool stale = forcedStale() ||
                       (app.haveStatus && app.status.keys.state == gobuddy::SourceState::Stale);
    view.message = stale ? "CONSOLE DATA\nUNAVAILABLE" : "FETCHING DATA...";
    return view;
  }
  view.kind = PageViewKind::Data;
  view.keys = app.apiKeys;
  view.page = tokens ? app.tokenPage : app.keyPage;
  view.tokens = tokens;
  view.stale = forcedStale() || (app.haveStatus && app.status.keys.state == gobuddy::SourceState::Stale);
  return view;
}

void renderCurrentPage() {
  const time_t now = std::time(nullptr);
  if (app.page == Page::Go) {
    uiRenderGo(makeGoView(now));
  } else if (app.page == Page::Billing) {
    uiRenderBilling(makeBillingView());
  } else if (app.page == Page::ApiKeys) {
    uiRenderKeys(makeKeysView(false));
  } else {
    uiRenderKeys(makeKeysView(true));
  }
}

void exitScreenSaver(const char* reason) {
  if (!app.screenSaver) {
    return;
  }
  app.screenSaver = false;
  app.dirty = true;
  Serial.printf("[screensaver] exit (%s)\n", reason);
}

void enterScreenSaver(uint32_t ms, const char* reason) {
  if (app.screenSaver) {
    return;
  }
  if (!uiEnterEyes(ms)) {
    Serial.println("[screensaver] enter failed");
    return;
  }
  app.screenSaver = true;
  app.dirty = false;
  Serial.printf("[screensaver] enter (%s)\n", reason);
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

const char* sourceStateName(gobuddy::SourceState state) {
  switch (state) {
    case gobuddy::SourceState::Ok:
      return "ok";
    case gobuddy::SourceState::Stale:
      return "stale";
    case gobuddy::SourceState::Auth:
      return "auth";
  }
  return "?";
}

void applyStatePayload(const uint8_t* payload, unsigned int length) {
  const std::string text(reinterpret_cast<const char*>(payload), length);
  gobuddy::StateUpdate update;
  if (!gobuddy::parseStateJson(text.c_str(), update)) {
    Serial.println("[mqtt] state parse failed");
    return;
  }
  if (update.hasGo) {
    app.goUsage = update.go;
    app.haveGo = true;
  }
  if (update.hasBilling) {
    app.period = update.period;
    app.stats = update.stats;
    app.haveStats = true;
  }
  if (update.hasKeys) {
    app.apiKeys = update.keys;
    app.haveKeys = true;
    const size_t pages = gobuddy::apiKeyPageCount(app.apiKeys);
    if (app.keyPage >= pages) {
      app.keyPage = pages - 1;
    }
    const size_t tokenPages = gobuddy::apiKeyTokenPageCount(app.apiKeys);
    if (app.tokenPage >= tokenPages) {
      app.tokenPage = tokenPages - 1;
    }
  }
  app.dirty = true;
  Serial.printf("[mqtt] state updated (go=%d stats=%d keys=%d/%u)\n",
                update.hasGo ? 1 : 0, update.hasBilling ? 1 : 0,
                update.hasKeys ? 1 : 0,
                static_cast<unsigned>(update.keys.size()));
}

void applyStatusPayload(const uint8_t* payload, unsigned int length) {
  const std::string text(reinterpret_cast<const char*>(payload), length);
  gobuddy::StatusUpdate update;
  if (!gobuddy::parseStatusJson(text.c_str(), update)) {
    Serial.println("[mqtt] status parse failed");
    return;
  }
  app.status = update;
  app.haveStatus = true;
  app.dirty = true;
  Serial.printf("[mqtt] status updated go=%s/%d stats=%s/%d keys=%s/%d\n",
                sourceStateName(update.go.state), update.go.code,
                sourceStateName(update.stats.state), update.stats.code,
                sourceStateName(update.keys.state), update.keys.code);
}

void applyAvailabilityPayload(const uint8_t* payload, unsigned int length) {
  const std::string text(reinterpret_cast<const char*>(payload), length);
  if (text == "online") {
    app.haveAvailability = true;
    app.backendOnline = true;
  } else if (text == "offline") {
    app.haveAvailability = true;
    app.backendOnline = false;
  } else {
    return;
  }
  app.dirty = true;
  Serial.printf("[mqtt] backend %s\n", text.c_str());
}

void onMqttMessage(char* topic, uint8_t* payload, unsigned int length) {
  app.lastActivityMs = millis();
  exitScreenSaver("mqtt");
  if (app.stateTopic == topic) {
    applyStatePayload(payload, length);
  } else if (app.statusTopic == topic) {
    applyStatusPayload(payload, length);
  } else if (app.availabilityTopic == topic) {
    applyAvailabilityPayload(payload, length);
  }
}

bool connectMqtt(uint32_t ms) {
  if (!mqttClient.connect(app.mqttClientId.c_str())) {
    return false;
  }
  if (!mqttClient.subscribe(app.stateTopic.c_str(), 1) ||
      !mqttClient.subscribe(app.statusTopic.c_str(), 1) ||
      !mqttClient.subscribe(app.availabilityTopic.c_str(), 1)) {
    mqttClient.disconnect();
    return false;
  }
  app.mqttConnected = true;
  app.mqttBackoffMs = kMqttRetryMinMs;
  app.nextMqttAt = ms + kMqttRetryMinMs;
  if (!app.haveGo && !(app.haveStatus && app.status.go.state == gobuddy::SourceState::Auth)) {
    app.goMessage = "FETCHING DATA...";
  }
  app.dirty = true;
  Serial.printf("[mqtt] connected (%s:%u)\n", app.cfg.mqttHost.c_str(),
                static_cast<unsigned>(app.cfg.mqttPort));
  return true;
}

}  // namespace

void setup() {
  Serial.begin(115200);
  uiBegin();
  touchBegin();
  app = AppState();
  app.cfg = config_store::load();
  app.lastActivityMs = millis();

  if (!app.cfg.complete()) {
    Serial.println("[boot] incomplete configuration; opening setup portal");
    uiShowSetup();
    runSetupPortal(app.cfg);
    ESP.restart();
  }

  app.stateTopic = app.cfg.mqttBaseTopic + "/state";
  app.statusTopic = app.cfg.mqttBaseTopic + "/status";
  app.availabilityTopic = app.cfg.mqttBaseTopic + "/availability";
  char idBuf[32];
  std::snprintf(idBuf, sizeof idBuf, "gobuddy-%06llx",
                static_cast<unsigned long long>(ESP.getEfuseMac() & 0xFFFFFFULL));
  app.mqttClientId = idBuf;
  WiFi.setHostname(app.mqttClientId.c_str());

  mqttClient.setBufferSize(kMqttBufferSize);
  mqttClient.setKeepAlive(15);
  mqttClient.setServer(app.cfg.mqttHost.c_str(), app.cfg.mqttPort);
  mqttClient.setCallback(onMqttMessage);

  renderCurrentPage();
  Serial.println("[net] connecting wifi");
  if (!connectWifiBlocking()) {
    app.wifiWasConnected = false;
    app.goMessage = "WIFI FAILED\nHOLD 10S TO SET UP\nRETRYING...";
    app.nextWifiAt = millis() + kWifiRetryMs;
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
  app.goMessage = "FETCHING DATA...";
  app.nextMqttAt = millis();
  app.dirty = true;
  Serial.println("[time] synchronized");
}

void loop() {
  const uint32_t ms = millis();
  const time_t now = std::time(nullptr);
  const bool timeOk = now >= kMinValidTime;

  // Touch: OpenSetup starts the portal immediately; a 2 s hold enters the
  // screen saver; a quick tap exits it or flips the page.
  const gobuddy::TouchLogic::Event touchEvent = touchPoll(ms);
  if (touchEvent == gobuddy::TouchLogic::Event::OpenSetup) {
    startSetupPortal();
  } else if (touchEvent == gobuddy::TouchLogic::Event::ScreenSaver) {
    enterScreenSaver(ms, "hold");
  } else if (touchEvent == gobuddy::TouchLogic::Event::Tap) {
    app.lastActivityMs = ms;
    if (app.screenSaver) {
      exitScreenSaver("tap");
    } else {
      if (app.page == Page::Go) {
        app.page = Page::Billing;
      } else if (app.page == Page::Billing) {
        app.page = Page::ApiKeys;
        app.keyPage = 0;
      } else if (app.page == Page::ApiKeys) {
        const size_t pages = gobuddy::apiKeyPageCount(app.apiKeys);
        if (app.keyPage + 1 < pages) {
          ++app.keyPage;
        } else {
          app.keyPage = 0;
          app.tokenPage = 0;
          app.page = Page::ApiKeyTokens;
        }
      } else {
        const size_t pages = gobuddy::apiKeyTokenPageCount(app.apiKeys);
        if (app.tokenPage + 1 < pages) {
          ++app.tokenPage;
        } else {
          app.tokenPage = 0;
          app.page = Page::Go;
        }
      }
      app.dirty = true;
    }
  }

  const bool wifiUp = WiFi.status() == WL_CONNECTED;
  if (wifiUp != app.wifiWasConnected) {
    app.wifiWasConnected = wifiUp;
    app.dirty = true;
    if (wifiUp) {
      app.nextWifiAt = ms;
      app.nextNtpAt = ms;
      app.nextMqttAt = ms;
      if (!app.haveGo && !(app.haveStatus && app.status.go.state == gobuddy::SourceState::Auth)) {
        app.goMessage = timeOk ? "FETCHING DATA..." : "SYNCING TIME...";
      }
      Serial.println("[net] wifi connected");
    } else {
      app.timeWasOk = false;
      app.mqttConnected = false;
      mqttClient.disconnect();
      app.mqttBackoffMs = kMqttRetryMinMs;
      app.nextWifiAt = ms + kWifiRetryMs;
      app.goMessage = "WIFI LOST\nHOLD 10S TO SET UP\nRETRYING...";
      Serial.println("[net] wifi lost");
    }
  }

  if (!wifiUp) {
    if (isDue(ms, app.nextWifiAt)) {
      WiFi.begin(app.cfg.ssid.c_str(), app.cfg.wifiPass.c_str());
      app.nextWifiAt = ms + kWifiRetryMs;
    }
  } else {
    if (!timeOk) {
      if (isDue(ms, app.nextNtpAt)) {
        configTime(0, 0, "pool.ntp.org", "time.google.com");
        app.nextNtpAt = ms + kNtpRetryMs;
      }
      if (!app.mqttConnected) {
        app.goMessage = "SYNCING TIME...";
      }
      app.timeWasOk = false;
    } else {
      if (!app.timeWasOk) {
        app.timeWasOk = true;
        app.lastNtpSyncAt = now;
        app.nextMqttAt = ms;
        if (!app.haveGo && !(app.haveStatus && app.status.go.state == gobuddy::SourceState::Auth)) {
          app.goMessage = "FETCHING DATA...";
        }
        app.dirty = true;
        Serial.println("[time] synchronized");
      }
      if (app.lastNtpSyncAt > 0 && (now - app.lastNtpSyncAt) >= kNtpResyncSec) {
        configTime(0, 0, "pool.ntp.org", "time.google.com");
        app.lastNtpSyncAt = now;
      }

      if (!app.mqttConnected) {
        if (isDue(ms, app.nextMqttAt)) {
          // ponytail: PubSubClient::connect can block for a few seconds on an
          // unreachable broker; a tap entirely inside it can be missed.
          if (!connectMqtt(ms)) {
            app.nextMqttAt = ms + app.mqttBackoffMs;
            app.mqttBackoffMs = nextBackoff(app.mqttBackoffMs, kMqttRetryMaxMs);
            app.goMessage = "MQTT OFFLINE\nHOLD 10S TO SET UP\nRETRYING...";
            app.dirty = true;
            Serial.println("[mqtt] connect failed");
          }
        }
      } else {
        mqttClient.loop();
        if (!mqttClient.connected()) {
          app.mqttConnected = false;
          mqttClient.disconnect();
          app.nextMqttAt = ms + kMqttRetryMinMs;
          app.goMessage = "MQTT OFFLINE\nHOLD 10S TO SET UP\nRETRYING...";
          app.dirty = true;
          Serial.println("[mqtt] disconnected");
        }
      }
    }
  }

  // Re-read millis() after MQTT callbacks, which stamp lastActivityMs with
  // their own current time and would otherwise appear in the future vs `ms`.
  const uint32_t activityMs = millis();
  if (!app.screenSaver &&
      static_cast<uint32_t>(activityMs - app.lastActivityMs) >= kInactivityScreenSaverMs) {
    enterScreenSaver(activityMs, "idle");
  }

  if (app.screenSaver) {
    uiRenderEyes(ms);
  } else {
    const time_t renderNow = std::time(nullptr);
    const bool renderTimeOk = renderNow >= kMinValidTime;
    const time_t minuteKey = renderTimeOk ? renderNow / 60 : -1;
    if (app.dirty || minuteKey != app.lastMinuteKey) {
      renderCurrentPage();
      app.lastMinuteKey = minuteKey;
      app.dirty = false;
    }
  }
}
