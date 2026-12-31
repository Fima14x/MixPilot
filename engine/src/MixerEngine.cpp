#include "MixerEngine.h"

#include <algorithm>
#include <cmath>

namespace mixpilot {
namespace {
constexpr float kPi = 3.14159265358979323846F;
constexpr float kMinDb = -90.0F;

float clamp01(float value) noexcept { return std::clamp(value, 0.0F, 1.0F); }
float clampDb(float value, float low = -60.0F, float high = 24.0F) noexcept {
    return std::clamp(value, low, high);
}
float dbToLinear(float db) noexcept { return std::pow(10.0F, db / 20.0F); }
float amplitudeToDb(float value) noexcept {
    return 20.0F * std::log10(std::max(value, 1.0e-8F));
}
float smoothingCoefficient(float milliseconds, float sampleRate) noexcept {
    const float samples = std::max(1.0F, milliseconds * 0.001F * sampleRate);
    return std::exp(-1.0F / samples);
}

struct Coefficients final { float b0, b1, b2, a1, a2; };

Coefficients peakingEq(float sampleRate, float frequency, float gainDb, float q) noexcept {
    const float a = std::pow(10.0F, gainDb / 40.0F);
    const float omega = 2.0F * kPi * std::min(frequency, sampleRate * 0.45F) / sampleRate;
    const float sn = std::sin(omega);
    const float cs = std::cos(omega);
    const float alpha = sn / (2.0F * q);
    const float a0 = 1.0F + alpha / a;
    return {
        (1.0F + alpha * a) / a0,
        (-2.0F * cs) / a0,
        (1.0F - alpha * a) / a0,
        (-2.0F * cs) / a0,
        (1.0F - alpha / a) / a0
    };
}

Coefficients shelfEq(float sampleRate, float frequency, float gainDb, bool highShelf) noexcept {
    const float a = std::pow(10.0F, gainDb / 40.0F);
    const float omega = 2.0F * kPi * std::min(frequency, sampleRate * 0.40F) / sampleRate;
    const float sn = std::sin(omega);
    const float cs = std::cos(omega);
    const float alpha = sn * 0.5F * std::sqrt(2.0F);
    const float beta = 2.0F * std::sqrt(a) * alpha;
    float b0{}, b1{}, b2{}, a0{}, a1{}, a2{};
    if (!highShelf) {
        b0 = a * ((a + 1.0F) - (a - 1.0F) * cs + beta);
        b1 = 2.0F * a * ((a - 1.0F) - (a + 1.0F) * cs);
        b2 = a * ((a + 1.0F) - (a - 1.0F) * cs - beta);
        a0 = (a + 1.0F) + (a - 1.0F) * cs + beta;
        a1 = -2.0F * ((a - 1.0F) + (a + 1.0F) * cs);
        a2 = (a + 1.0F) + (a - 1.0F) * cs - beta;
    } else {
        b0 = a * ((a + 1.0F) + (a - 1.0F) * cs + beta);
        b1 = -2.0F * a * ((a - 1.0F) + (a + 1.0F) * cs);
        b2 = a * ((a + 1.0F) + (a - 1.0F) * cs - beta);
        a0 = (a + 1.0F) - (a - 1.0F) * cs + beta;
        a1 = 2.0F * ((a - 1.0F) - (a + 1.0F) * cs);
        a2 = (a + 1.0F) - (a - 1.0F) * cs - beta;
    }
    return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
}
} // namespace

float MixerEngine::BiquadState::process(float input, float b0, float b1, float b2, float a1, float a2) noexcept {
    const float output = b0 * input + z1;
    z1 = b1 * input - a1 * output + z2;
    z2 = b2 * input - a2 * output;
    return output;
}

ChannelControl& MixerEngine::channel(std::size_t index) noexcept {
    return channels_[std::min(index, kMaxChannels - 1)];
}
const ChannelControl& MixerEngine::channel(std::size_t index) const noexcept {
    return channels_[std::min(index, kMaxChannels - 1)];
}
void MixerEngine::setSampleRate(float sampleRate) noexcept {
    if (std::isfinite(sampleRate) && sampleRate >= 8000.0F && sampleRate <= 384000.0F)
        sampleRate_.store(sampleRate, std::memory_order_relaxed);
}

void MixerEngine::process(
    const float* const* inLeft,
    const float* const* inRight,
    std::size_t inputChannelCount,
    float* mixLeft,
    float* mixRight,
    float* headphonesLeft,
    float* headphonesRight,
    std::size_t frameCount) noexcept {

    if (!mixLeft || !mixRight || !headphonesLeft || !headphonesRight) return;
    std::fill_n(mixLeft, frameCount, 0.0F);
    std::fill_n(mixRight, frameCount, 0.0F);
    std::fill_n(headphonesLeft, frameCount, 0.0F);
    std::fill_n(headphonesRight, frameCount, 0.0F);

    const std::size_t count = std::min(inputChannelCount, kMaxChannels);
    const float sampleRate = sampleRate_.load(std::memory_order_relaxed);
    // A 5 ms one-pole ramp keeps normal fader/send/pan changes and mute transitions
    // click-free without allocating or locking in the real-time processing path.
    const float controlSmoothing = smoothingCoefficient(5.0F, sampleRate);
    const float controlStep = 1.0F - controlSmoothing;
    bool anySolo = false;
    for (std::size_t i = 0; i < count; ++i)
        anySolo = anySolo || channels_[i].solo.load(std::memory_order_relaxed);

    float mixPeak = 0.0F;
    float hpPeak = 0.0F;

    for (std::size_t channelIndex = 0; channelIndex < count; ++channelIndex) {
        auto& control = channels_[channelIndex];
        auto& state = dsp_[channelIndex];
        const bool hasInput = inLeft && inRight && inLeft[channelIndex] && inRight[channelIndex];
        const bool channelActive =
            control.enabled.load(std::memory_order_relaxed) &&
            !control.muted.load(std::memory_order_relaxed) &&
            (!anySolo || control.solo.load(std::memory_order_relaxed)) &&
            hasInput;

        const float targetActive = channelActive ? 1.0F : 0.0F;
        const float targetInputGain = dbToLinear(clampDb(control.inputGainDb.load(std::memory_order_relaxed)));
        const float targetMixSend = clamp01(control.mixSend.load(std::memory_order_relaxed));
        const float targetHeadphonesSend = clamp01(control.headphonesSend.load(std::memory_order_relaxed));
        const float targetPan = std::clamp(control.pan.load(std::memory_order_relaxed), -1.0F, 1.0F);

        const bool gateEnabled = control.gateEnabled.load(std::memory_order_relaxed);
        const float gateThreshold = dbToLinear(clampDb(control.gateThresholdDb.load(std::memory_order_relaxed), -90.0F, -5.0F));
        const bool eqEnabled = control.eqEnabled.load(std::memory_order_relaxed);
        const bool compressorEnabled = control.compressorEnabled.load(std::memory_order_relaxed);
        const float compThresholdDb = clampDb(control.compressorThresholdDb.load(std::memory_order_relaxed), -60.0F, 0.0F);
        const float compRatio = std::clamp(control.compressorRatio.load(std::memory_order_relaxed), 1.0F, 20.0F);
        const bool limiterEnabled = control.limiterEnabled.load(std::memory_order_relaxed);
        const float limiterCeiling = dbToLinear(clampDb(control.limiterCeilingDb.load(std::memory_order_relaxed), -12.0F, 0.0F));

        Coefficients low{}, mid{}, high{};
        if (eqEnabled) {
            low = shelfEq(sampleRate, 120.0F, clampDb(control.eqLowDb.load(std::memory_order_relaxed), -18.0F, 18.0F), false);
            mid = peakingEq(sampleRate, 1000.0F, clampDb(control.eqMidDb.load(std::memory_order_relaxed), -18.0F, 18.0F), 0.8F);
            high = shelfEq(sampleRate, 9000.0F, clampDb(control.eqHighDb.load(std::memory_order_relaxed), -18.0F, 18.0F), true);
        }

        const float gateAttack = smoothingCoefficient(3.0F, sampleRate);
        const float gateRelease = smoothingCoefficient(120.0F, sampleRate);
        const float compAttack = smoothingCoefficient(8.0F, sampleRate);
        const float compRelease = smoothingCoefficient(100.0F, sampleRate);
        const float gainAttack = smoothingCoefficient(5.0F, sampleRate);
        const float gainRelease = smoothingCoefficient(80.0F, sampleRate);
        float inputPeak = 0.0F;
        float outputPeak = 0.0F;

        for (std::size_t frame = 0; frame < frameCount; ++frame) {
            state.smoothedInputGain += (targetInputGain - state.smoothedInputGain) * controlStep;
            state.smoothedMixSend += (targetMixSend - state.smoothedMixSend) * controlStep;
            state.smoothedHeadphonesSend += (targetHeadphonesSend - state.smoothedHeadphonesSend) * controlStep;
            state.smoothedPan += (targetPan - state.smoothedPan) * controlStep;
            state.smoothedActive += (targetActive - state.smoothedActive) * controlStep;

            float inputLeft = hasInput ? inLeft[channelIndex][frame] : 0.0F;
            float inputRight = hasInput ? inRight[channelIndex][frame] : 0.0F;
            // Invalid float samples must never poison the state filters or bus sums.
            if (!std::isfinite(inputLeft)) inputLeft = 0.0F;
            if (!std::isfinite(inputRight)) inputRight = 0.0F;
            float left = inputLeft * state.smoothedInputGain;
            float right = inputRight * state.smoothedInputGain;
            inputPeak = std::max(inputPeak, std::max(std::fabs(left), std::fabs(right)));

            if (gateEnabled) {
                const float detector = std::max(std::fabs(left), std::fabs(right));
                const float coeff = detector > state.gateEnvelope ? gateAttack : gateRelease;
                state.gateEnvelope = coeff * state.gateEnvelope + (1.0F - coeff) * detector;
                const float target = state.gateEnvelope >= gateThreshold ? 1.0F : 0.0F;
                const float gainCoeff = target > state.gateGain ? gateAttack : gateRelease;
                state.gateGain = gainCoeff * state.gateGain + (1.0F - gainCoeff) * target;
                left *= state.gateGain;
                right *= state.gateGain;
            } else {
                state.gateGain = 1.0F;
            }

            if (eqEnabled) {
                left = state.lowLeft.process(left, low.b0, low.b1, low.b2, low.a1, low.a2);
                right = state.lowRight.process(right, low.b0, low.b1, low.b2, low.a1, low.a2);
                left = state.midLeft.process(left, mid.b0, mid.b1, mid.b2, mid.a1, mid.a2);
                right = state.midRight.process(right, mid.b0, mid.b1, mid.b2, mid.a1, mid.a2);
                left = state.highLeft.process(left, high.b0, high.b1, high.b2, high.a1, high.a2);
                right = state.highRight.process(right, high.b0, high.b1, high.b2, high.a1, high.a2);
            }

            if (compressorEnabled) {
                const float detector = std::max(std::fabs(left), std::fabs(right));
                const float coeff = detector > state.compressorEnvelope ? compAttack : compRelease;
                state.compressorEnvelope = coeff * state.compressorEnvelope + (1.0F - coeff) * detector;
                const float levelDb = amplitudeToDb(state.compressorEnvelope);
                const float reductionDb = levelDb > compThresholdDb
                    ? (compThresholdDb + (levelDb - compThresholdDb) / compRatio - levelDb)
                    : 0.0F;
                const float targetGain = dbToLinear(reductionDb);
                const float gainCoeff = targetGain < state.compressorGain ? gainAttack : gainRelease;
                state.compressorGain = gainCoeff * state.compressorGain + (1.0F - gainCoeff) * targetGain;
                left *= state.compressorGain;
                right *= state.compressorGain;
            } else {
                state.compressorGain = 1.0F;
            }

            if (limiterEnabled) {
                left = std::clamp(left, -limiterCeiling, limiterCeiling);
                right = std::clamp(right, -limiterCeiling, limiterCeiling);
            }

            // Mute/disable/solo transitions fade to silence over the same short ramp.
            left *= state.smoothedActive;
            right *= state.smoothedActive;
            outputPeak = std::max(outputPeak, std::max(std::fabs(left), std::fabs(right)));
            const float leftPan = state.smoothedPan > 0.0F ? (1.0F - state.smoothedPan) : 1.0F;
            const float rightPan = state.smoothedPan < 0.0F ? (1.0F + state.smoothedPan) : 1.0F;
            const float mixLeftGain = state.smoothedMixSend * leftPan;
            const float mixRightGain = state.smoothedMixSend * rightPan;
            const float hpLeftGain = state.smoothedHeadphonesSend * leftPan;
            const float hpRightGain = state.smoothedHeadphonesSend * rightPan;
            mixLeft[frame] += left * mixLeftGain;
            mixRight[frame] += right * mixRightGain;
            headphonesLeft[frame] += left * hpLeftGain;
            headphonesRight[frame] += right * hpRightGain;
        }
        control.inputPeak.store(inputPeak, std::memory_order_relaxed);
        control.outputPeak.store(outputPeak, std::memory_order_relaxed);
    }

    const float targetMixMaster = masters_.mixMuted.load(std::memory_order_relaxed)
        ? 0.0F : clamp01(masters_.mix.load(std::memory_order_relaxed));
    const float targetHeadphonesMaster = masters_.headphonesMuted.load(std::memory_order_relaxed)
        ? 0.0F : clamp01(masters_.headphones.load(std::memory_order_relaxed));

    // The per-channel limiter cannot protect a bus from the sum of several
    // individually valid channels. Add independent sample-peak safety limiters
    // after the master faders. Attack is immediate; release is smoothed over
    // 80 ms to avoid pumping and to recover naturally after a transient.
    constexpr float kBusSafetyCeiling = 0.89125094F; // -1 dBFS
    const float busReleaseCoefficient = smoothingCoefficient(80.0F, sampleRate);
    const float busReleaseStep = 1.0F - busReleaseCoefficient;

    for (std::size_t frame = 0; frame < frameCount; ++frame) {
        smoothedMixMaster_ += (targetMixMaster - smoothedMixMaster_) * controlStep;
        smoothedHeadphonesMaster_ += (targetHeadphonesMaster - smoothedHeadphonesMaster_) * controlStep;

        float mixL = mixLeft[frame] * smoothedMixMaster_;
        float mixR = mixRight[frame] * smoothedMixMaster_;
        float headphonesL = headphonesLeft[frame] * smoothedHeadphonesMaster_;
        float headphonesR = headphonesRight[frame] * smoothedHeadphonesMaster_;

        // A non-finite intermediate must not poison a bus or the safety-gain
        // state. This is a final guard in addition to input/control sanitation.
        if (!std::isfinite(mixL)) mixL = 0.0F;
        if (!std::isfinite(mixR)) mixR = 0.0F;
        if (!std::isfinite(headphonesL)) headphonesL = 0.0F;
        if (!std::isfinite(headphonesR)) headphonesR = 0.0F;

        const float mixMagnitude = std::max(std::fabs(mixL), std::fabs(mixR));
        const float headphonesMagnitude = std::max(std::fabs(headphonesL), std::fabs(headphonesR));
        const float targetMixSafetyGain = mixMagnitude > kBusSafetyCeiling
            ? kBusSafetyCeiling / mixMagnitude : 1.0F;
        const float targetHeadphonesSafetyGain = headphonesMagnitude > kBusSafetyCeiling
            ? kBusSafetyCeiling / headphonesMagnitude : 1.0F;

        if (targetMixSafetyGain < mixSafetyGain_)
            mixSafetyGain_ = targetMixSafetyGain;
        else
            mixSafetyGain_ += (targetMixSafetyGain - mixSafetyGain_) * busReleaseStep;

        if (targetHeadphonesSafetyGain < headphonesSafetyGain_)
            headphonesSafetyGain_ = targetHeadphonesSafetyGain;
        else
            headphonesSafetyGain_ += (targetHeadphonesSafetyGain - headphonesSafetyGain_) * busReleaseStep;

        mixLeft[frame] = mixL * mixSafetyGain_;
        mixRight[frame] = mixR * mixSafetyGain_;
        headphonesLeft[frame] = headphonesL * headphonesSafetyGain_;
        headphonesRight[frame] = headphonesR * headphonesSafetyGain_;

        mixPeak = std::max(mixPeak, std::max(std::fabs(mixLeft[frame]), std::fabs(mixRight[frame])));
        hpPeak = std::max(hpPeak, std::max(std::fabs(headphonesLeft[frame]), std::fabs(headphonesRight[frame])));
    }
    masters_.mixPeak.store(mixPeak, std::memory_order_relaxed);
    masters_.headphonesPeak.store(hpPeak, std::memory_order_relaxed);
}

} // namespace mixpilot
