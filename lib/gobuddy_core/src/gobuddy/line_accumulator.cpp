#include <gobuddy/line_accumulator.h>

namespace gobuddy {

LineAccumulator::LineAccumulator(size_t maxLine) : maxLine_(maxLine), failed_(false) {
  buffer_.reserve(maxLine_ + 1);
}

void LineAccumulator::reset() {
  buffer_.clear();
  failed_ = false;
}

bool LineAccumulator::feed(const char* data, size_t len, LineCallback cb, void* ctx) {
  if (failed_) {
    return false;
  }
  if (data == nullptr && len > 0) {
    failed_ = true;
    return false;
  }
  for (size_t i = 0; i < len; ++i) {
    const char c = data[i];
    if (c == '\n') {
      if (!buffer_.empty() && buffer_.back() == '\r') {
        buffer_.erase(buffer_.size() - 1);
      }
      if (cb != nullptr) {
        cb(ctx, buffer_.c_str(), buffer_.size());
      }
      buffer_.clear();
      continue;
    }
    buffer_.push_back(c);
    const size_t contentLen = buffer_.size() - (buffer_.back() == '\r' ? 1 : 0);
    if (contentLen > maxLine_) {
      failed_ = true;
      buffer_.clear();
      return false;
    }
  }
  return true;
}

bool LineAccumulator::finish(LineCallback cb, void* ctx) {
  if (failed_) {
    return false;
  }
  if (!buffer_.empty()) {
    if (buffer_.back() == '\r') {
      buffer_.erase(buffer_.size() - 1);
    }
    if (cb != nullptr) {
      cb(ctx, buffer_.c_str(), buffer_.size());
    }
    buffer_.clear();
  }
  return true;
}

bool LineAccumulator::failed() const {
  return failed_;
}

}  // namespace gobuddy
