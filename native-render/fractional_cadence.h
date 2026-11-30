#pragma once

#include <cstdint>
#include <limits>

namespace ffx::native_render {

// The stock game interval is 1001/60000 seconds, scaled by mode 1 or 2.
// Deadlines are rounded up to integer nanoseconds only after multiplying the
// original tick index, so rounding never accumulates from one period to the
// next. Tick index 0 is the origin; index 1 is the first deadline.
//
// The timeline is [0, UINT64_MAX] nanoseconds. deadline_ns succeeds exactly
// when mode is 1 or 2 and origin_ns + ceil(tick_index * mode * 1001e9 / 60000)
// is representable in that timeline. elapsed_ticks succeeds when mode is 1
// or 2 and origin_ns <= now_ns; its result is always representable and counts
// deadlines at or before now_ns.
inline constexpr bool deadline_ns(std::uint64_t origin_ns,
                                  std::uint64_t tick_index,
                                  std::uint8_t mode,
                                  std::uint64_t& result_ns) noexcept {
    if (mode != 1 && mode != 2) {
        return false;
    }

    constexpr std::uint64_t kDenominator = 60'000;
    constexpr std::uint64_t kBaseNumerator = 1'001'000'000'000;
    const std::uint64_t numerator = kBaseNumerator * mode;
    const std::uint64_t whole_periods = tick_index / kDenominator;
    const std::uint64_t partial_periods = tick_index % kDenominator;
    const std::uint64_t available_ns = std::numeric_limits<std::uint64_t>::max() - origin_ns;

    // Check before multiplying. The remainder product is bounded by
    // 59,999 * 2,002,000,000,000, which fits in uint64_t.
    if (whole_periods > available_ns / numerator) {
        return false;
    }
    const std::uint64_t whole_ns = whole_periods * numerator;
    const std::uint64_t partial_numerator = partial_periods * numerator;
    const std::uint64_t partial_floor = partial_numerator / kDenominator;
    const std::uint64_t partial_ns = partial_floor +
        (partial_numerator % kDenominator == 0 ? 0 : 1);
    if (partial_ns > available_ns - whole_ns) {
        return false;
    }

    result_ns = origin_ns + whole_ns + partial_ns;
    return true;
}

// Returns the number of rational cadence deadlines due by now_ns. This is
// floor((now_ns - origin_ns) * 60000 / (mode * 1001e9)); quotient/remainder
// decomposition keeps all intermediate products inside uint64_t.
inline constexpr bool elapsed_ticks(std::uint64_t origin_ns,
                                    std::uint64_t now_ns,
                                    std::uint8_t mode,
                                    std::uint64_t& result_ticks) noexcept {
    if ((mode != 1 && mode != 2) || now_ns < origin_ns) {
        return false;
    }

    constexpr std::uint64_t kDenominator = 60'000;
    constexpr std::uint64_t kBaseNumerator = 1'001'000'000'000;
    const std::uint64_t numerator = kBaseNumerator * mode;
    const std::uint64_t elapsed_ns = now_ns - origin_ns;
    const std::uint64_t whole_numerators = elapsed_ns / numerator;
    const std::uint64_t partial_numerator = elapsed_ns % numerator;
    result_ticks = whole_numerators * kDenominator +
                   (partial_numerator * kDenominator) / numerator;
    return true;
}

}  // namespace ffx::native_render
