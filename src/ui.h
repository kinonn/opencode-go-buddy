#pragma once

#include <cstdint>
#include <vector>

#include <gobuddy/model.h>

enum class PageViewKind { Data, AuthError, Message };

struct GoView {
  PageViewKind kind = PageViewKind::Message;
  gobuddy::GoUsage usage{};
  int64_t nowEpoch = 0;
  bool stale = false;
  int authCode = 0;
  const char* message = "";
};

struct BillingView {
  PageViewKind kind = PageViewKind::Message;
  gobuddy::BillingPeriod period{};
  gobuddy::UsageStats stats{};
  bool stale = false;
  int authCode = 0;
  const char* message = "";
};

struct KeysView {
  PageViewKind kind = PageViewKind::Message;
  std::vector<gobuddy::ApiKeyUsage> keys;
  size_t page = 0;
  bool tokens = false;
  bool stale = false;
  int authCode = 0;
  const char* message = "";
};

bool uiBegin();
void uiRenderGo(const GoView& view);
void uiRenderBilling(const BillingView& view);
void uiRenderKeys(const KeysView& view);
void uiShowSetup();
bool uiEnterEyes(uint32_t nowMs);
void uiRenderEyes(uint32_t nowMs);
