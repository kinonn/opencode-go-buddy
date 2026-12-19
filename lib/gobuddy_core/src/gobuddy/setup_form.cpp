#include <gobuddy/setup_form.h>

namespace gobuddy {
namespace {

bool isAsciiSpace(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

std::string trim(const std::string& text) {
  size_t begin = 0;
  while (begin < text.size() && isAsciiSpace(text[begin])) {
    ++begin;
  }
  size_t end = text.size();
  while (end > begin && isAsciiSpace(text[end - 1])) {
    --end;
  }
  return text.substr(begin, end - begin);
}

bool hasControl(const std::string& text) {
  for (size_t i = 0; i < text.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    if (c < 0x20 || c == 0x7f) {
      return true;
    }
  }
  return false;
}

}  // namespace

SetupFormError mergeSetupForm(const SetupFormValues& current, const SetupFormValues& submitted,
                              SetupFormValues& out) {
  const std::string ssid = trim(submitted.ssid);
  if (ssid.empty()) {
    return SetupFormError::SsidRequired;
  }
  if (ssid.size() > 32) {
    return SetupFormError::SsidTooLong;
  }
  if (hasControl(ssid)) {
    return SetupFormError::ControlChar;
  }

  if (submitted.wifiPass.size() > 64) {
    return SetupFormError::PasswordTooLong;
  }
  if (hasControl(submitted.wifiPass)) {
    return SetupFormError::ControlChar;
  }
  std::string wifiPass;
  if (!submitted.wifiPass.empty()) {
    wifiPass = submitted.wifiPass;
  } else if (ssid == current.ssid) {
    wifiPass = current.wifiPass;
  }

  std::string goKey = trim(submitted.goKey);
  std::string consoleKey = trim(submitted.consoleKey);
  if (goKey.size() > 256 || consoleKey.size() > 256) {
    return SetupFormError::KeyTooLong;
  }
  if (hasControl(goKey) || hasControl(consoleKey)) {
    return SetupFormError::ControlChar;
  }
  if (goKey.empty()) {
    goKey = current.goKey;
  }
  if (consoleKey.empty()) {
    consoleKey = current.consoleKey;
  }
  if (goKey.empty()) {
    return SetupFormError::MissingGoKey;
  }
  if (consoleKey.empty()) {
    return SetupFormError::MissingConsoleKey;
  }

  out.ssid = ssid;
  out.wifiPass = wifiPass;
  out.goKey = goKey;
  out.consoleKey = consoleKey;
  return SetupFormError::None;
}

std::string htmlEscape(const std::string& text) {
  std::string out;
  out.reserve(text.size() + 8);
  for (size_t i = 0; i < text.size(); ++i) {
    switch (text[i]) {
      case '&':
        out += "&amp;";
        break;
      case '<':
        out += "&lt;";
        break;
      case '>':
        out += "&gt;";
        break;
      case '"':
        out += "&quot;";
        break;
      case '\'':
        out += "&#39;";
        break;
      default:
        out.push_back(text[i]);
        break;
    }
  }
  return out;
}

}  // namespace gobuddy
