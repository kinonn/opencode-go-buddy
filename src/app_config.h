#pragma once

#include <string>

struct AppConfig {
  std::string ssid;
  std::string wifiPass;
  std::string goKey;
  std::string consoleKey;

  bool complete() const {
    return !ssid.empty() && !goKey.empty() && !consoleKey.empty();
  }
};
