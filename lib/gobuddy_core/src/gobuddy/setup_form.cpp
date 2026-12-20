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

std::string trimTopic(const std::string& text) {
  std::string trimmed = trim(text);
  size_t begin = 0;
  while (begin < trimmed.size() && trimmed[begin] == '/') {
    ++begin;
  }
  size_t end = trimmed.size();
  while (end > begin && trimmed[end - 1] == '/') {
    --end;
  }
  return trimmed.substr(begin, end - begin);
}

bool validHost(const std::string& text) {
  for (size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                    (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_';
    if (!ok) {
      return false;
    }
  }
  return true;
}

bool validPort(const std::string& text, unsigned& port) {
  if (text.empty() || text.size() > 5) {
    return false;
  }
  unsigned value = 0;
  for (size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    if (c < '0' || c > '9') {
      return false;
    }
    value = value * 10u + static_cast<unsigned>(c - '0');
  }
  if (value < 1u || value > 65535u) {
    return false;
  }
  port = value;
  return true;
}

bool validTopic(const std::string& text) {
  for (size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                    (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.' || c == '/';
    if (!ok) {
      return false;
    }
  }
  return true;
}

}  // namespace

SetupFormError mergeSetupForm(const SetupFormValues& current, const SetupFormValues& submitted,
                              SetupFormValues& out) {
  if (hasControl(submitted.ssid) || hasControl(submitted.wifiPass) ||
      hasControl(submitted.mqttHost) || hasControl(submitted.mqttPort) ||
      hasControl(submitted.mqttBaseTopic)) {
    return SetupFormError::ControlChar;
  }

  const std::string ssid = trim(submitted.ssid);
  if (ssid.empty()) {
    return SetupFormError::SsidRequired;
  }
  if (ssid.size() > 32) {
    return SetupFormError::SsidTooLong;
  }

  if (submitted.wifiPass.size() > 64) {
    return SetupFormError::PasswordTooLong;
  }
  std::string wifiPass;
  if (!submitted.wifiPass.empty()) {
    wifiPass = submitted.wifiPass;
  } else if (ssid == current.ssid) {
    wifiPass = current.wifiPass;
  }

  const std::string mqttHost = trim(submitted.mqttHost);
  if (mqttHost.empty()) {
    return SetupFormError::MqttHostRequired;
  }
  if (mqttHost.size() > 253) {
    return SetupFormError::MqttHostTooLong;
  }
  if (!validHost(mqttHost)) {
    return SetupFormError::MqttHostInvalid;
  }

  unsigned port = 0;
  if (!validPort(trim(submitted.mqttPort), port)) {
    return SetupFormError::MqttPortInvalid;
  }

  const std::string topic = trimTopic(submitted.mqttBaseTopic);
  if (topic.empty()) {
    return SetupFormError::TopicRequired;
  }
  if (topic.size() > 128) {
    return SetupFormError::TopicTooLong;
  }
  if (!validTopic(topic)) {
    return SetupFormError::TopicInvalid;
  }

  out.ssid = ssid;
  out.wifiPass = wifiPass;
  out.mqttHost = mqttHost;
  out.mqttPort = std::to_string(port);
  out.mqttBaseTopic = topic;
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
