#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace mixpilot {

inline constexpr std::size_t kMaxChannels = 16;

struct ChannelControl final {
    std::atomic<float> mixSend{1.0F};
    std::atomic<float> headphonesSend{1.0F};
    std::atomic<float> inputGainDb{0.0F};
    std::atomic<float> pan{0.0F}; // -1 = left, +1 = right
    std::atomic<bool> enabled{true};
    std::atomic<bool> muted{false};
    std::atomic<bool> solo{false};

    // Built-in effects. Parameters are read once per processing block.
    std::atomic<bool> gateEnabled{false};
    std::atomic<float> gateThresholdDb{-55.0F};
    std::atomic<bool> eqEnabled{false};
    std::atomic<float> eqLowDb{0.0F};
    std::atomic<float> eqMidDb{0.0F};
    std::atomic<float> eqHighDb{0.0F};
    std::atomic<bool> compressorEnabled{false};
    std::atomic<float> compressorThresholdDb{-18.0F};
    std::atomic<float> compressorRatio{3.0F};
    std::atomic<bool> limiterEnabled{false};
    std::atomic<float> limiterCeilingDb{-1.0F};

    // Lock-free meters written by the audio thread and read by the UI.
    std::atomic<float> inputPeak{0.0F};
    std::atomic<float> outputPeak{0.0F};
};

struct MasterControl final {
    std::atomic<float> mix{1.0F};
    std::atomic<float> headphones{1.0F};
    std::atomic<bool> mixMuted{false};
    std::atomic<bool> headphonesMuted{false};
    std::atomic<float> mixPeak{0.0F};
    std::atomic<float> headphonesPeak{0.0F};
};

// Real-time-safe summing core. Input/output buffers are planar float32.
// A WASAPI/virtual-driver adapter supplies buffers; this class does not open devices.
class MixerEngine final {
public:
    MixerEngine() = default;

    ChannelControl& channel(std::size_t index) noexcept;
    const ChannelControl& channel(std::size_t index) const noexcept;
    MasterControl& masters() noexcept { return masters_; }
    const MasterControl& masters() const noexcept { return masters_; }
    void setSampleRate(float sampleRate) noexcept;

    // No heap allocations, file access, logging, or mutexes occur in process().
    void process(
        const float* const* inLeft,
        const float* const* inRight,
        std::size_t inputChannelCount,
        float* mixLeft,
        float* mixRight,
        float* headphonesLeft,
        float* headphonesRight,
        std::size_t frameCount) noexcept;

private:
    struct BiquadState final {
        float z1{0.0F};
        float z2{0.0F};
        float process(float input, float b0, float b1, float b2, float a1, float a2) noexcept;
    };

    struct ChannelDspState final {
        BiquadState lowLeft{}, lowRight{};
        BiquadState midLeft{}, midRight{};
        BiquadState highLeft{}, highRight{};
        // Audio-thread-owned parameter ramps prevent clicks when controls change.
        float smoothedInputGain{1.0F};
        float smoothedMixSend{1.0F};
        float smoothedHeadphonesSend{1.0F};
        float smoothedPan{0.0F};
        float smoothedActive{1.0F};
        float gateEnvelope{0.0F};
        float gateGain{1.0F};
        float compressorEnvelope{0.0F};
        float compressorGain{1.0F};
    };

    std::array<ChannelControl, kMaxChannels> channels_{};
    std::array<ChannelDspState, kMaxChannels> dsp_{};
    MasterControl masters_{};
    // These are touched only by the audio processing thread.
    float smoothedMixMaster_{1.0F};
    float smoothedHeadphonesMaster_{1.0F};
    // Independent audio-thread-owned bus safety gains. These protect the
    // summed buses from overload even when several channel strips peak together.
    float mixSafetyGain_{1.0F};
    float headphonesSafetyGain_{1.0F};
    std::atomic<float> sampleRate_{48000.0F};
};

} // namespace mixpilot
