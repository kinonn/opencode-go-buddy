#pragma once

#include "app_config.h"

constexpr char kSetupApSsid[] = "GoBuddy-Setup";
constexpr char kSetupApPassword[] = "gobuddy-setup";

// Starts the WPA2 setup AP, captive portal and configuration form. Blocks
// until the form is saved, the 3-minute timeout expires, or a fresh 10 s touch
// hold requests an immediate reboot; the caller restarts.
void runSetupPortal(const AppConfig& current);
