#include "app_config.h"

#include <Preferences.h>

namespace {
const char* const kNamespace = "gobuddy";
}

namespace config_store {

AppConfig load() {
  AppConfig cfg;
  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) {
    return cfg;
  }
  if (prefs.isKey("ssid")) {
    cfg.ssid = prefs.getString("ssid", "").c_str();
  }
  if (prefs.isKey("wpass")) {
    cfg.wifiPass = prefs.getString("wpass", "").c_str();
  }
  if (prefs.isKey("mhost")) {
    cfg.mqttHost = prefs.getString("mhost", "").c_str();
  }
  if (prefs.isKey("mport")) {
    cfg.mqttPort = prefs.getUShort("mport", 1883);
  }
  if (prefs.isKey("mtopic")) {
    cfg.mqttBaseTopic = prefs.getString("mtopic", "opencode-go-buddy").c_str();
  }
  // Earlier firmware stored OpenCode API keys in NVS. Remove them now that
  // the backend owns the keys.
  if (prefs.isKey("gokey")) {
    prefs.remove("gokey");
  }
  if (prefs.isKey("ckey")) {
    prefs.remove("ckey");
  }
  prefs.end();
  return cfg;
}

bool save(const AppConfig& cfg) {
  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) {
    return false;
  }
  const bool ok =
      prefs.putString("ssid", cfg.ssid.c_str()) == cfg.ssid.size() &&
      prefs.putString("wpass", cfg.wifiPass.c_str()) == cfg.wifiPass.size() &&
      prefs.putString("mhost", cfg.mqttHost.c_str()) == cfg.mqttHost.size() &&
      prefs.putUShort("mport", cfg.mqttPort) == sizeof(uint16_t) &&
      prefs.putString("mtopic", cfg.mqttBaseTopic.c_str()) == cfg.mqttBaseTopic.size();
  prefs.end();
  return ok;
}

}  // namespace config_store
