#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace mixpilot {

// Single-producer/single-consumer bounded stereo FIFO.
// The producer never waits for the consumer: overflow drops newest frames.
// All storage is inline; read/write perform no allocation and take no locks.
template <std::size_t CapacityFrames>
class SpscStereoFrameRing final {
    static_assert(CapacityFrames > 0, "SPSC ring capacity must be positive");

public:
    std::size_t write(const float* left, const float* right, std::size_t frames) noexcept {
        if (!left || !right || frames == 0)
            return 0;

        const std::uint64_t writeFrame = writeFrame_.load(std::memory_order_relaxed);
        const std::uint64_t readFrame = readFrame_.load(std::memory_order_acquire);
        const std::uint64_t queued = writeFrame - readFrame;
        const std::size_t freeFrames = queued >= CapacityFrames
            ? 0
            : CapacityFrames - static_cast<std::size_t>(queued);
        const std::size_t accepted = std::min(frames, freeFrames);

        for (std::size_t frame = 0; frame < accepted; ++frame) {
            const std::size_t index =
                static_cast<std::size_t>((writeFrame + frame) % CapacityFrames) * 2;
            samples_[index] = left[frame];
            samples_[index + 1] = right[frame];
        }

        writeFrame_.store(writeFrame + accepted, std::memory_order_release);
        if (accepted < frames)
            droppedFrames_.fetch_add(frames - accepted, std::memory_order_relaxed);
        return accepted;
    }

    std::size_t read(float* left, float* right, std::size_t maxFrames) noexcept {
        if (!left || !right || maxFrames == 0)
            return 0;

        const std::uint64_t readFrame = readFrame_.load(std::memory_order_relaxed);
        const std::uint64_t writeFrame = writeFrame_.load(std::memory_order_acquire);
        const std::uint64_t available = writeFrame - readFrame;
        const std::size_t count = static_cast<std::size_t>(
            std::min<std::uint64_t>(available, maxFrames));

        for (std::size_t frame = 0; frame < count; ++frame) {
            const std::size_t index =
                static_cast<std::size_t>((readFrame + frame) % CapacityFrames) * 2;
            left[frame] = samples_[index];
            right[frame] = samples_[index + 1];
        }

        readFrame_.store(readFrame + count, std::memory_order_release);
        return count;
    }

    std::size_t availableFrames() const noexcept {
        // Read the consumer cursor first, then the producer cursor. The reverse
        // order can observe an old write value followed by a newer read value
        // while the consumer advances, making unsigned subtraction underflow
        // and reporting a falsely full FIFO to the diagnostics UI.
        const std::uint64_t readFrame = readFrame_.load(std::memory_order_acquire);
        const std::uint64_t writeFrame = writeFrame_.load(std::memory_order_acquire);
        if (writeFrame <= readFrame)
            return 0;
        return static_cast<std::size_t>(
            std::min<std::uint64_t>(writeFrame - readFrame, CapacityFrames));
    }

    std::uint64_t droppedFrames() const noexcept {
        return droppedFrames_.load(std::memory_order_relaxed);
    }

private:
    // Separate cache lines reduce false sharing between the WASAPI producer
    // and the background transport consumer.
    alignas(64) std::array<float, CapacityFrames * 2> samples_{};
    alignas(64) std::atomic<std::uint64_t> writeFrame_{0};
    alignas(64) std::atomic<std::uint64_t> readFrame_{0};
    alignas(64) std::atomic<std::uint64_t> droppedFrames_{0};
};

} // namespace mixpilot
