#pragma once

#include <cstdint>

#include <gobuddy/model.h>

enum class PageViewKind { Data, AuthError, Unavailable, Message };

struct GoView {
  PageViewKind kind = PageViewKind::Message;
  gobuddy::GoUsage usage{};
  int64_t nowEpoch = 0;
  bool stale = false;
  int authCode = 0;
  const char* message = "";
};

struct BudgetView {
  PageViewKind kind = PageViewKind::Message;
  gobuddy::Budget budget{};
  gobuddy::MonthStats stats{};
  bool stale = false;
  int authCode = 0;
  const char* message = "";
};

bool uiBegin();
void uiRenderGo(const GoView& view);
void uiRenderBudget(const BudgetView& view);
void uiShowSetup();
