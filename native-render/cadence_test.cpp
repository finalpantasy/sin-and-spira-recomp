#include "fractional_cadence.h"

#include <array>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using ffx::native_render::deadline_ns;
using ffx::native_render::elapsed_ticks;

constexpr std::uint64_t kNanosecondsPerSecond = 1'000'000'000;
constexpr std::uint64_t kSixHoursNs = 6ULL * 60 * 60 * kNanosecondsPerSecond;
constexpr std::uint64_t kSixHourTicksMode1 = 1'294'705;
constexpr std::uint64_t kSixHourTicksMode2 = 647'352;

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void check_deadline_edges() {
    std::uint64_t deadline = 0;
    require(deadline_ns(100, 0, 1, deadline) && deadline == 100,
            "tick zero must be the origin");
    require(deadline_ns(100, 1, 1, deadline) && deadline == 16'683'434,
            "mode 1 first deadline must use the exact stock fraction");

    std::uint64_t ticks = 99;
    require(elapsed_ticks(100, deadline - 1, 1, ticks) && ticks == 0,
            "the instant before a deadline must not count it");
    require(elapsed_ticks(100, deadline, 1, ticks) && ticks == 1,
            "the deadline instant must count the tick");

    require(deadline_ns(100, 2, 1, deadline) && deadline == 33'366'767,
            "mode 1 second deadline must be derived from the origin");
    require(deadline_ns(0, 1, 2, deadline) && deadline == 33'366'667,
            "mode 2 first deadline must be twice the stock interval");

    const auto sentinel = std::uint64_t{123};
    ticks = sentinel;
    require(!elapsed_ticks(2, 1, 1, ticks) && ticks == sentinel,
            "a backwards timeline must fail without changing output");
    require(!elapsed_ticks(0, 0, 0, ticks) && ticks == sentinel,
            "an unsupported mode must fail without changing output");

    const auto max_ns = std::numeric_limits<std::uint64_t>::max();
    deadline = sentinel;
    require(!deadline_ns(max_ns, 1, 1, deadline) && deadline == sentinel,
            "an unrepresentable deadline must fail without changing output");
    require(deadline_ns(max_ns, 0, 1, deadline) && deadline == max_ns,
            "the origin deadline remains representable at the timeline limit");
}

std::uint64_t simulate_render_samples(std::uint8_t mode,
                                      std::uint64_t fps,
                                      std::uint64_t expected_ticks) {
    const std::uint64_t total_samples = fps * 6 * 60 * 60;
    std::uint64_t previous_ticks = 0;
    std::uint64_t observed_ticks = 0;
    for (std::uint64_t sample = 0; sample <= total_samples; ++sample) {
        const std::uint64_t now_ns = sample * kNanosecondsPerSecond / fps;
        std::uint64_t due_ticks = 0;
        require(elapsed_ticks(0, now_ns, mode, due_ticks),
                "render sample time must produce a cadence count");
        require(due_ticks >= previous_ticks,
                "cadence count must not move backwards");
        observed_ticks += due_ticks - previous_ticks;
        previous_ticks = due_ticks;
    }
    require(previous_ticks == expected_ticks && observed_ticks == expected_ticks,
            "render sampling frequency must preserve the six-hour tick count");
    return observed_ticks;
}

void check_long_run_and_render_rates() {
    constexpr std::array<std::uint64_t, 5> kRenderRates{60, 90, 120, 144, 240};
    for (const auto [mode, expected] :
         {std::array<std::uint64_t, 2>{1, kSixHourTicksMode1},
          std::array<std::uint64_t, 2>{2, kSixHourTicksMode2}}) {
        std::uint64_t ticks = 0;
        require(elapsed_ticks(0, kSixHoursNs, static_cast<std::uint8_t>(mode), ticks) &&
                    ticks == expected,
                "six-hour cadence count must match the exact rational rate");

        std::uint64_t last_due_deadline = 0;
        std::uint64_t next_deadline = 0;
        require(deadline_ns(0, expected, static_cast<std::uint8_t>(mode),
                            last_due_deadline) &&
                    deadline_ns(0, expected + 1, static_cast<std::uint8_t>(mode),
                                next_deadline) &&
                    last_due_deadline <= kSixHoursNs && next_deadline > kSixHoursNs,
                "deadlines must bracket the exact six-hour tick count");

        for (const std::uint64_t fps : kRenderRates) {
            require(simulate_render_samples(static_cast<std::uint8_t>(mode), fps, expected) ==
                        expected,
                    "all target render rates must observe the same tick count");
        }
    }
}
}  // namespace

int main() {
    try {
        check_deadline_edges();
        check_long_run_and_render_rates();
        std::cout << "Fractional cadence regression passed: edge boundaries, six-hour exact counts, "
                     "and 60/90/120/144/240 Hz sampling.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Fractional cadence regression failed: " << error.what() << '\n';
        return 1;
    }
}
