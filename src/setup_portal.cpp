#include "setup_portal.h"

#include <Arduino.h>
#include <DNSServer.h>
#include <WebServer.h>
#include <WiFi.h>

#include <gobuddy/setup_form.h>

#include "app_config.h"
#include "touch.h"

namespace {

constexpr uint32_t kPortalTimeoutMs = 180000;  // 3 minutes

DNSServer dnsServer;
WebServer server(80);

String escapeHtml(const std::string& text) {
  return String(gobuddy::htmlEscape(text).c_str());
}

String errorMessage(gobuddy::SetupFormError error) {
  switch (error) {
    case gobuddy::SetupFormError::SsidRequired:
      return "Wi-Fi SSID is required.";
    case gobuddy::SetupFormError::SsidTooLong:
      return "Wi-Fi SSID must be 32 characters or fewer.";
    case gobuddy::SetupFormError::PasswordTooLong:
      return "Wi-Fi password must be 64 characters or fewer.";
    case gobuddy::SetupFormError::KeyTooLong:
      return "API keys must be 256 characters or fewer.";
    case gobuddy::SetupFormError::ControlChar:
      return "Fields cannot contain control characters.";
    case gobuddy::SetupFormError::MissingGoKey:
      return "Go API key is required on first setup.";
    case gobuddy::SetupFormError::MissingConsoleKey:
      return "Console personal API key is required on first setup.";
    case gobuddy::SetupFormError::None:
      break;
  }
  return "";
}

String formPage(const AppConfig& current, const String& message) {
  String html;
  html.reserve(2048);
  html += "<!doctype html><html><head><meta charset=\"utf-8\">";
  html += "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">";
  html += "<title>GoBuddy Setup</title><style>";
  html += "body{font-family:sans-serif;max-width:420px;margin:24px auto;padding:0 16px}";
  html += "label{display:block;margin:14px 0 4px}input{width:100%;box-sizing:border-box;padding:10px;font-size:16px}";
  html += "button{margin-top:18px;padding:12px 18px;font-size:16px}.err{color:#b00020}.hint{color:#555;font-size:13px}";
  html += "</style></head><body>";
  html += "<h1>OpenCode Go Buddy</h1>";
  html += "<p>Join a <strong>2.4 GHz</strong> Wi-Fi network, then save to reboot.</p>";
  if (!message.isEmpty()) {
    html += "<p class=\"err\">" + escapeHtml(std::string(message.c_str())) + "</p>";
  }
  html += "<form method=\"POST\" action=\"/save\">";
  html += "<label>Wi-Fi SSID<input name=\"ssid\" maxlength=\"32\" required value=\"" +
          escapeHtml(current.ssid) + "\"></label>";
  html += "<label>Wi-Fi password<input name=\"wpass\" type=\"password\" maxlength=\"64\" autocomplete=\"off\" placeholder=\"";
  html += current.wifiPass.empty() ? "Blank for an open network" : "Leave blank to keep current password";
  html += "\"></label>";
  html += "<label>Go API key<input name=\"gokey\" type=\"password\" maxlength=\"256\" autocomplete=\"off\" placeholder=\"";
  html += current.goKey.empty() ? "Required" : "Leave blank to keep current key";
  html += "\"></label>";
  html += "<label>Console personal API key<input name=\"ckey\" type=\"password\" maxlength=\"256\" autocomplete=\"off\" placeholder=\"";
  html += current.consoleKey.empty() ? "Required" : "Leave blank to keep current key";
  html += "\"></label>";
  html += "<button type=\"submit\">Save and reboot</button></form>";
  html += "<p class=\"hint\">Console key permissions: Custom, Usage: Read, Spend limits: Read. Never paste keys anywhere else.</p>";
  html += "</body></html>";
  return html;
}

String savedPage() {
  return String("<!doctype html><html><head><meta charset=\"utf-8\">"
                "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
                "<title>GoBuddy Setup</title></head><body>"
                "<h1>Saved</h1><p>Rebooting... You can close this page.</p></body></html>");
}

}  // namespace

void runSetupPortal(const AppConfig& current) {
  WiFi.disconnect(true);
  delay(100);
  WiFi.mode(WIFI_AP);
  WiFi.softAP(kSetupApSsid, kSetupApPassword);
  const IPAddress ip = WiFi.softAPIP();
  dnsServer.start(53, "*", ip);

  bool saved = false;

  server.on("/", HTTP_GET, [&current]() {
    server.send(200, "text/html", formPage(current, ""));
  });

  server.on("/save", HTTP_POST, [&current, &saved]() {
    if (saved) {
      server.send(409, "text/html", savedPage());
      return;
    }
    if (!server.hasArg("ssid") || !server.hasArg("wpass") ||
        !server.hasArg("gokey") || !server.hasArg("ckey")) {
      server.send(400, "text/html", formPage(current, "Missing form fields."));
      return;
    }

    const gobuddy::SetupFormValues cur(current.ssid, current.wifiPass, current.goKey, current.consoleKey);
    const gobuddy::SetupFormValues submitted(server.arg("ssid").c_str(), server.arg("wpass").c_str(),
                                             server.arg("gokey").c_str(), server.arg("ckey").c_str());
    gobuddy::SetupFormValues merged;
    const gobuddy::SetupFormError error = gobuddy::mergeSetupForm(cur, submitted, merged);
    if (error != gobuddy::SetupFormError::None) {
      server.send(400, "text/html", formPage(current, errorMessage(error)));
      return;
    }

    AppConfig next;
    next.ssid = merged.ssid;
    next.wifiPass = merged.wifiPass;
    next.goKey = merged.goKey;
    next.consoleKey = merged.consoleKey;
    if (!config_store::save(next)) {
      server.send(500, "text/html", formPage(current, "Could not save configuration."));
      return;
    }
    saved = true;
    server.send(200, "text/html", savedPage());
  });

  server.onNotFound([ip]() {
    server.sendHeader("Location", String("http://") + ip.toString() + "/", true);
    server.send(302, "text/plain", "");
  });

  server.begin();
  const uint32_t start = millis();
  while (!saved && static_cast<uint32_t>(millis() - start) < kPortalTimeoutMs) {
    dnsServer.processNextRequest();
    server.handleClient();
    // A fresh 10 s hold on the setup screen reboots immediately. A hold that
    // is still continuing from opening the portal does not retrigger.
    if (touchPoll(millis()) == gobuddy::TouchLogic::Event::OpenSetup) {
      break;
    }
    delay(2);
  }
  server.stop();
  dnsServer.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  delay(100);
}
