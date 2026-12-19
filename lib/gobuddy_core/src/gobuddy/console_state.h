#pragma once

#include <cstdint>

namespace gobuddy {

struct ConsoleRoundState {
  bool auth;
  int authCode;
  uint32_t intervalMs;

  ConsoleRoundState() : auth(false), authCode(0), intervalMs(0) {}
  ConsoleRoundState(bool a, int code, uint32_t interval) : auth(a), authCode(code), intervalMs(interval) {}
};

enum class ConsoleRoundKind { Clean, Transient, Auth };

// Advances the page-level Console auth/backoff state for one poll round:
//   Auth      -> auth=true with the new code, auth-retry interval
//   Clean     -> auth cleared, base interval
//   Transient -> an existing auth failure (and its code) is preserved and the
//                auth-retry interval is kept; otherwise the interval doubles up
//                to maxBackoffMs.
ConsoleRoundState nextConsoleRoundState(const ConsoleRoundState& previous, ConsoleRoundKind kind,
                                        int authCode, uint32_t baseMs, uint32_t authRetryMs,
                                        uint32_t maxBackoffMs);

}  // namespace gobuddy
