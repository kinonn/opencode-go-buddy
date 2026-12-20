#pragma once

#include <cstdint>
#include <string>

struct AppConfig {
  std::string ssid;
  std::string wifiPass;
  std::string mqttHost;
  uint16_t mqttPort = 1883;
  std::string mqttBaseTopic = "opencode-go-buddy";

  bool complete() const {
    return !ssid.empty() && !mqttHost.empty() && mqttPort > 0 && !mqttBaseTopic.empty();
  }
};

namespace config_store {

AppConfig load();
bool save(const AppConfig& cfg);

}  // namespace config_store
