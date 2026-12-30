#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace mixpilot {

// Bounded PI controller for matching an input FIFO clock to an output clock.
// update() returns the number of source frames consumed per output frame.
class AdaptiveFifoClock final {
public:
    double update(std::size_t fifoFrames, std::size_t targetFrames) noexcept {
        const double error = static_cast<double>(fifoFrames) -
            static_cast<double>(targetFrames);

        // Conservative gains avoid reacting aggressively to packet-sized changes.
        integral_ = std::clamp(integral_ + error * 1.0e-9, -0.0005, 0.0005);
        correction_ = std::clamp(error * 1.0e-6 + integral_, -0.001, 0.001);
        return 1.0 + correction_;
    }

    std::int32_t correctionPpm() const noexcept {
        return static_cast<std::int32_t>(correction_ * 1000000.0);
    }

private:
    double integral_{0.0};
    double correction_{0.0};
};

} // namespace mixpilot
