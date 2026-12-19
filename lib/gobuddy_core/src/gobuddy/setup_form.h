#pragma once

#include <string>

namespace gobuddy {

struct SetupFormValues {
  std::string ssid;
  std::string wifiPass;
  std::string goKey;
  std::string consoleKey;

  SetupFormValues() {}
  SetupFormValues(const std::string& s, const std::string& p, const std::string& g, const std::string& c)
      : ssid(s), wifiPass(p), goKey(g), consoleKey(c) {}
};

enum class SetupFormError {
  None,
  SsidRequired,
  SsidTooLong,
  PasswordTooLong,
  KeyTooLong,
  ControlChar,
  MissingGoKey,
  MissingConsoleKey
};

// Merges submitted portal fields into the current config. Whitespace around
// SSID/keys is trimmed; Wi-Fi passwords are kept verbatim. Blank key fields
// keep the existing key. A blank Wi-Fi password keeps the existing password
// only when the SSID is unchanged; a changed SSID with blank password means an
// open network. Output is only written on success.
SetupFormError mergeSetupForm(const SetupFormValues& current, const SetupFormValues& submitted,
                              SetupFormValues& out);

// Escapes &, <, >, " and ' for HTML text/attribute output.
std::string htmlEscape(const std::string& text);

}  // namespace gobuddy
