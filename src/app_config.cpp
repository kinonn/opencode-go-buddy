#include "app_config.h"

#include <Preferences.h>

namespace {
const char* const kNamespace = "gobuddy";
}

namespace config_store {

AppConfig load() {
  AppConfig cfg;
  Preferences prefs;
  if (!prefs.begin(kNamespace, true)) {
    return cfg;
  }
  cfg.ssid = prefs.getString("ssid", "").c_str();
  cfg.wifiPass = prefs.getString("wpass", "").c_str();
  cfg.goKey = prefs.getString("gokey", "").c_str();
  cfg.consoleKey = prefs.getString("ckey", "").c_str();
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
      prefs.putString("gokey", cfg.goKey.c_str()) == cfg.goKey.size() &&
      prefs.putString("ckey", cfg.consoleKey.c_str()) == cfg.consoleKey.size();
  prefs.end();
  return ok;
}

}  // namespace config_store
