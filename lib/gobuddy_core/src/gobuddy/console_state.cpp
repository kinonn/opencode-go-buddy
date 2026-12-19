#include <gobuddy/console_state.h>

namespace gobuddy {

ConsoleRoundState nextConsoleRoundState(const ConsoleRoundState& previous, ConsoleRoundKind kind,
                                        int authCode, uint32_t baseMs, uint32_t authRetryMs,
                                        uint32_t maxBackoffMs) {
  if (kind == ConsoleRoundKind::Auth) {
    return ConsoleRoundState(true, authCode, authRetryMs);
  }
  if (kind == ConsoleRoundKind::Clean) {
    return ConsoleRoundState(false, 0, baseMs);
  }
  if (previous.auth) {
    return ConsoleRoundState(true, previous.authCode, authRetryMs);
  }
  const uint32_t current = previous.intervalMs < baseMs ? baseMs : previous.intervalMs;
  const uint32_t doubled = current >= maxBackoffMs / 2 ? maxBackoffMs : current * 2;
  return ConsoleRoundState(false, 0, doubled);
}

}  // namespace gobuddy
