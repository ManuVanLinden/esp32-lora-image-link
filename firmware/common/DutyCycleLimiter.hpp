#pragma once

#include <Arduino.h>
#include <esp_timer.h>

#include <cstdint>

#include "LinkTiming.hpp"

namespace lit {

// Simple per-device transmit pacing. This does not model every regional rule;
// it only enforces off-time after each transmission for a configured duty rate.
class DutyCycleLimiter {
 public:
  explicit DutyCycleLimiter(uint16_t permille) : permille_(permille) {}

  void waitForPermit() const {
    while (true) {
      const uint64_t now = static_cast<uint64_t>(esp_timer_get_time());
      if (now >= nextTransmitUs_) {
        return;
      }

      const uint64_t remainingMs = (nextTransmitUs_ - now + 999U) / 1000U;
      delay(static_cast<uint32_t>(remainingMs > 50U ? 50U : remainingMs));
      yield();
    }
  }

  void recordTransmit(uint32_t airtimeUs) {
    if (permille_ == 0U || permille_ >= 1000U) {
      nextTransmitUs_ = 0U;
      return;
    }

    const uint64_t offTimeUs = dutyCycleOffTimeUs(airtimeUs, permille_);
    nextTransmitUs_ = static_cast<uint64_t>(esp_timer_get_time()) + offTimeUs;
  }

  uint64_t remainingMs() const {
    const uint64_t now = static_cast<uint64_t>(esp_timer_get_time());
    return now >= nextTransmitUs_ ? 0U : (nextTransmitUs_ - now + 999U) / 1000U;
  }

 private:
  uint16_t permille_;
  uint64_t nextTransmitUs_ = 0U;
};

}  // namespace lit
