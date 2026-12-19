#pragma once

#include "app_config.h"

constexpr char kSetupApSsid[] = "GoBuddy-Setup";
constexpr char kSetupApPassword[] = "gobuddy-setup";

// Starts the WPA2 setup AP, captive portal and configuration form. Blocks
// until the form is saved or the timeout expires; the caller restarts.
void runSetupPortal(const AppConfig& current);
