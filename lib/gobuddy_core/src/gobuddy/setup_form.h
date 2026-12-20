#pragma once

#include <string>

namespace gobuddy {

struct SetupFormValues {
  std::string ssid;
  std::string wifiPass;
  std::string mqttHost;
  std::string mqttPort;
  std::string mqttBaseTopic;

  SetupFormValues() {}
  SetupFormValues(const std::string& s, const std::string& p, const std::string& h,
                  const std::string& port, const std::string& topic)
      : ssid(s), wifiPass(p), mqttHost(h), mqttPort(port), mqttBaseTopic(topic) {}
};

enum class SetupFormError {
  None,
  SsidRequired,
  SsidTooLong,
  PasswordTooLong,
  ControlChar,
  MqttHostRequired,
  MqttHostTooLong,
  MqttHostInvalid,
  MqttPortInvalid,
  TopicRequired,
  TopicTooLong,
  TopicInvalid
};

// Merges submitted portal fields into the current config. SSID, broker host,
// port and topic prefix are trimmed (the topic also loses outer slashes).
// Blank Wi-Fi password keeps the existing password only when the SSID is
// unchanged; a changed SSID with blank password means an open network. Output
// is only written on success.
SetupFormError mergeSetupForm(const SetupFormValues& current, const SetupFormValues& submitted,
                              SetupFormValues& out);

// Escapes &, <, >, " and ' for HTML text/attribute output.
std::string htmlEscape(const std::string& text);

}  // namespace gobuddy
