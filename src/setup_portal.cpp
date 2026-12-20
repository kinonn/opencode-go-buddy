#include "setup_portal.h"

#include <Arduino.h>
#include <DNSServer.h>
#include <WebServer.h>
#include <WiFi.h>

#include <string>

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
    case gobuddy::SetupFormError::ControlChar:
      return "Fields cannot contain control characters.";
    case gobuddy::SetupFormError::MqttHostRequired:
      return "MQTT broker host is required.";
    case gobuddy::SetupFormError::MqttHostTooLong:
      return "MQTT broker host must be 253 characters or fewer.";
    case gobuddy::SetupFormError::MqttHostInvalid:
      return "MQTT broker host can contain only letters, numbers, dots, hyphens and underscores.";
    case gobuddy::SetupFormError::MqttPortInvalid:
      return "MQTT broker port must be a number from 1 to 65535.";
    case gobuddy::SetupFormError::TopicRequired:
      return "MQTT topic prefix is required.";
    case gobuddy::SetupFormError::TopicTooLong:
      return "MQTT topic prefix must be 128 characters or fewer.";
    case gobuddy::SetupFormError::TopicInvalid:
      return "MQTT topic prefix can contain only letters, numbers, dots, underscores, hyphens and slashes.";
    case gobuddy::SetupFormError::None:
      break;
  }
  return "";
}

String formPage(const AppConfig& current, const String& message) {
  String html;
  html.reserve(2600);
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
  html += "<label>MQTT broker host<input name=\"mhost\" maxlength=\"253\" required placeholder=\"mqtt.local\" value=\"" +
          escapeHtml(current.mqttHost) + "\"></label>";
  html += "<label>MQTT broker port<input name=\"mport\" type=\"number\" min=\"1\" max=\"65535\" required value=\"" +
          String(static_cast<unsigned int>(current.mqttPort)) + "\"></label>";
  html += "<label>MQTT topic prefix<input name=\"mtopic\" maxlength=\"128\" required placeholder=\"opencode-go-buddy\" value=\"" +
          escapeHtml(current.mqttBaseTopic) + "\"></label>";
  html += "<button type=\"submit\">Save and reboot</button></form>";
  html += "<p class=\"hint\">Plain MQTT on port 1883, no username or password. The topic prefix must match the backend's MQTT_BASE_TOPIC. OpenCode API keys are configured in the backend container, not on this device.</p>";
  html += "</body></html>";
  return html;
}

String savedPage() {
  return String("<!doctype html><html><head><meta charset=\"utf-8\">"
                "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
                "<title>GoBuddy Setup</title></head><body>"
                "<h1>Saved</h1><p>Rebooting... You can close this page.</p></body></html>");
}

uint16_t parsePort(const std::string& text) {
  unsigned long value = 0;
  for (size_t i = 0; i < text.size(); ++i) {
    value = value * 10UL + static_cast<unsigned long>(text[i] - '0');
  }
  return static_cast<uint16_t>(value);
}

}  // namespace

void runSetupPortal(const AppConfig& current) {
  WiFi.disconnect(true);
  delay(100);
  WiFi.mode(WIFI_AP);
  Serial.println("[setup] starting AP");
  const bool apStarted = WiFi.softAP(kSetupApSsid, kSetupApPassword);
  const IPAddress ip = WiFi.softAPIP();
  Serial.printf("[setup] AP %s ip=%s\n", apStarted ? "started" : "FAILED",
                ip.toString().c_str());
  dnsServer.start(53, "*", ip);

  bool saved = false;

  server.on("/", HTTP_GET, [&current]() {
    Serial.println("[setup] serving form");
    server.send(200, "text/html", formPage(current, ""));
  });

  server.on("/save", HTTP_POST, [&current, &saved]() {
    if (saved) {
      server.send(409, "text/html", savedPage());
      return;
    }
    if (!server.hasArg("ssid") || !server.hasArg("wpass") || !server.hasArg("mhost") ||
        !server.hasArg("mport") || !server.hasArg("mtopic")) {
      Serial.println("[setup] save rejected: missing fields");
      server.send(400, "text/html", formPage(current, "Missing form fields."));
      return;
    }

    const gobuddy::SetupFormValues cur(current.ssid, current.wifiPass, current.mqttHost,
                                       std::to_string(current.mqttPort), current.mqttBaseTopic);
    const gobuddy::SetupFormValues submitted(server.arg("ssid").c_str(), server.arg("wpass").c_str(),
                                             server.arg("mhost").c_str(), server.arg("mport").c_str(),
                                             server.arg("mtopic").c_str());
    gobuddy::SetupFormValues merged;
    const gobuddy::SetupFormError error = gobuddy::mergeSetupForm(cur, submitted, merged);
    if (error != gobuddy::SetupFormError::None) {
      Serial.printf("[setup] save rejected: form error %d\n", static_cast<int>(error));
      server.send(400, "text/html", formPage(current, errorMessage(error)));
      return;
    }

    AppConfig next;
    next.ssid = merged.ssid;
    next.wifiPass = merged.wifiPass;
    next.mqttHost = merged.mqttHost;
    next.mqttPort = parsePort(merged.mqttPort);
    next.mqttBaseTopic = merged.mqttBaseTopic;
    if (!config_store::save(next)) {
      Serial.println("[setup] save failed: NVS write error");
      server.send(500, "text/html", formPage(current, "Could not save configuration."));
      return;
    }
    saved = true;
    Serial.println("[setup] saved; rebooting");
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
  if (!saved) {
    Serial.println("[setup] portal closed without saving");
  }
  server.stop();
  dnsServer.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  delay(100);
}
