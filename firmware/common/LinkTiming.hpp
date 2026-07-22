#pragma once

#include <cstdint>

namespace lit {

inline constexpr std::uint32_t kMaxWrapSafeDurationMs = 0x7fffffffUL;

constexpr std::uint64_t dutyCycleOffTimeUs(std::uint64_t airtimeUs,
                                           std::uint16_t permille) noexcept {
  return permille == 0U || permille >= 1000U ? 0U : (airtimeUs * (1000U - permille)) / permille;
}

constexpr std::uint32_t deriveReplyTimeoutMs(std::uint32_t replyAirtimeUs,
                                             std::uint16_t receiverDutyCyclePermille,
                                             std::uint32_t turnaroundMs, std::uint32_t marginMs,
                                             std::uint32_t configuredMinimumMs) noexcept {
  const std::uint64_t derivedUs = static_cast<std::uint64_t>(turnaroundMs) * 1000U +
                                  dutyCycleOffTimeUs(replyAirtimeUs, receiverDutyCyclePermille) +
                                  replyAirtimeUs + static_cast<std::uint64_t>(marginMs) * 1000U;
  const std::uint64_t derivedMs = (derivedUs + 999U) / 1000U;
  const std::uint32_t boundedDerived = static_cast<std::uint32_t>(
      derivedMs > kMaxWrapSafeDurationMs ? kMaxWrapSafeDurationMs : derivedMs);
  const std::uint32_t boundedMinimum =
      configuredMinimumMs > kMaxWrapSafeDurationMs ? kMaxWrapSafeDurationMs : configuredMinimumMs;
  return boundedDerived > boundedMinimum ? boundedDerived : boundedMinimum;
}

}  // namespace lit
