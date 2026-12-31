#include "MixerEngine.h"
#include "AdaptiveFifoClock.h"
#include "SpscStereoFrameRing.h"

#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace {
void expectNear(float actual, float expected, const char* message) {
    if (std::fabs(actual - expected) > 0.0001F) {
        std::cerr << "FAIL: " << message << " (actual=" << actual << ", expected=" << expected << ")\n";
        std::exit(1);
    }
}
}

int main() {
    mixpilot::MixerEngine engine;
    constexpr std::size_t frames = 4096;
    std::array<float, frames> left0{}, right0{}, left1{}, right1{};
    left0.fill(0.2F);
    right0.fill(0.1F);
    left1.fill(0.5F);
    right1.fill(0.4F);
    const float* inLeft[]{ left0.data(), left1.data() };
    const float* inRight[]{ right0.data(), right1.data() };
    std::array<float, frames> mixL{}, mixR{}, hpL{}, hpR{};

    engine.channel(0).mixSend.store(0.5F);
    engine.channel(0).headphonesSend.store(1.0F);
    engine.channel(1).mixSend.store(1.0F);
    engine.channel(1).headphonesSend.store(0.0F);
    engine.masters().mix.store(1.0F);
    engine.masters().headphones.store(1.0F);

    engine.process(inLeft, inRight, 2, mixL.data(), mixR.data(), hpL.data(), hpR.data(), frames);
    expectNear(mixL.back(), 0.6F, "independent MIX sends are summed after smoothing settles");
    expectNear(mixR.back(), 0.45F, "right MIX send after smoothing settles");
    expectNear(hpL.back(), 0.2F, "independent headphone sends remain separate");
    expectNear(hpR.back(), 0.1F, "right headphone send after smoothing settles");
    if (!(mixL.front() > mixL.back())) {
        std::cerr << "FAIL: a send change should ramp instead of stepping instantly\\n";
        return 1;
    }

    engine.channel(0).muted.store(true);
    engine.process(inLeft, inRight, 2, mixL.data(), mixR.data(), hpL.data(), hpR.data(), frames);
    expectNear(mixL.back(), 0.5F, "mute fades a channel out of MIX");
    expectNear(hpL.back(), 0.0F, "mute fades a channel out of headphones");

    engine.channel(0).muted.store(false);
    engine.channel(1).solo.store(true);
    engine.process(inLeft, inRight, 2, mixL.data(), mixR.data(), hpL.data(), hpR.data(), frames);
    expectNear(mixL.back(), 0.5F, "solo fades non-solo channels out");
    expectNear(hpL.back(), 0.0F, "solo also isolates headphone bus");

    engine.channel(1).solo.store(false);
    engine.masters().headphonesMuted.store(true);
    engine.process(inLeft, inRight, 2, mixL.data(), mixR.data(), hpL.data(), hpR.data(), frames);
    expectNear(hpL.back(), 0.0F, "headphone master mute fades to silence");


    // Built-in limiter should keep a channel below its configured ceiling.
    mixpilot::MixerEngine limiterEngine;
    limiterEngine.channel(0).limiterEnabled.store(true);
    limiterEngine.channel(0).limiterCeilingDb.store(-1.0F);
    constexpr std::size_t effectFrames = 128;
    std::array<float, effectFrames> hotL{}, hotR{}, effectMixL{}, effectMixR{}, effectHpL{}, effectHpR{};
    hotL.fill(1.5F);
    hotR.fill(-1.5F);
    const float* hotLeft[]{ hotL.data() };
    const float* hotRight[]{ hotR.data() };
    limiterEngine.process(hotLeft, hotRight, 1, effectMixL.data(), effectMixR.data(), effectHpL.data(), effectHpR.data(), effectFrames);
    expectNear(effectMixL[0], 0.8912509F, "limiter clamps to -1 dB ceiling");
    expectNear(effectMixR[0], -0.8912509F, "limiter preserves negative polarity");

    // Compressor reduces sustained signals above threshold.
    mixpilot::MixerEngine compressorEngine;
    compressorEngine.channel(0).compressorEnabled.store(true);
    compressorEngine.channel(0).compressorThresholdDb.store(-20.0F);
    compressorEngine.channel(0).compressorRatio.store(4.0F);
    std::array<float, 12000> loudL{}, loudR{}, compMixL{}, compMixR{}, compHpL{}, compHpR{};
    loudL.fill(0.5F);
    loudR.fill(0.5F);
    const float* loudLeft[]{ loudL.data() };
    const float* loudRight[]{ loudR.data() };
    compressorEngine.process(loudLeft, loudRight, 1, compMixL.data(), compMixR.data(), compHpL.data(), compHpR.data(), loudL.size());
    if (!(compMixL.back() < 0.3F)) {
        std::cerr << "FAIL: compressor should reduce signal above threshold (actual=" << compMixL.back() << ")\\n";
        return 1;
    }

    // Gate closes on a sustained signal below its threshold.
    mixpilot::MixerEngine gateEngine;
    gateEngine.channel(0).gateEnabled.store(true);
    gateEngine.channel(0).gateThresholdDb.store(-35.0F);
    // Keep the 48k-frame integration buffers on the heap: Windows test
    // executables have a much smaller default stack than typical Linux runners.
    constexpr std::size_t gateFrames = 48000;
    std::vector<float> quietL(gateFrames, 0.001F);
    std::vector<float> quietR(gateFrames, 0.001F);
    std::vector<float> gateMixL(gateFrames), gateMixR(gateFrames);
    std::vector<float> gateHpL(gateFrames), gateHpR(gateFrames);
    const float* quietLeft[]{ quietL.data() };
    const float* quietRight[]{ quietR.data() };
    gateEngine.process(quietLeft, quietRight, 1, gateMixL.data(), gateMixR.data(), gateHpL.data(), gateHpR.data(), quietL.size());
    if (!(std::fabs(gateMixL.back()) < 0.0001F)) {
        std::cerr << "FAIL: gate should close below threshold (actual=" << gateMixL.back() << ")\\n";
        return 1;
    }

    // Adaptive FIFO clock correction responds in the right direction and
    // remains bounded when occupancy is far outside its target.
    mixpilot::AdaptiveFifoClock fifoClock;
    const double highFifoStep = fifoClock.update(4096, 1024);
    if (!(highFifoStep > 1.0 && highFifoStep <= 1.001)) {
        std::cerr << "FAIL: a full FIFO must increase source consumption within the correction bound\\n";
        return 1;
    }
    if (fifoClock.correctionPpm() <= 0 || fifoClock.correctionPpm() > 1000) {
        std::cerr << "FAIL: positive FIFO error must report bounded positive ppm\\n";
        return 1;
    }
    const double lowFifoStep = fifoClock.update(0, 1024);
    if (!(lowFifoStep >= 0.999 && lowFifoStep < 1.0)) {
        std::cerr << "FAIL: an empty FIFO must reduce source consumption within the correction bound\\n";
        return 1;
    }
    for (int i = 0; i < 100000; ++i) {
        const double step = fifoClock.update(1000000, 1);
        if (step < 0.999 || step > 1.001) {
            std::cerr << "FAIL: adaptive FIFO correction exceeded its hard bound\\n";
            return 1;
        }
    }

    // The MIX BUS SPSC ring preserves stereo channel order, handles wrap-around,
    // and never blocks the producer when its fixed capacity is exhausted.
    mixpilot::SpscStereoFrameRing<4> mixRing;
    const std::array<float, 5> ringLeft{ 1, 2, 3, 4, 5 };
    const std::array<float, 5> ringRight{ -1, -2, -3, -4, -5 };
    if (mixRing.write(ringLeft.data(), ringRight.data(), ringLeft.size()) != 4 ||
        mixRing.availableFrames() != 4 || mixRing.droppedFrames() != 1) {
        std::cerr << "FAIL: MIX ring must remain bounded and account for dropped newest frames\\n";
        return 1;
    }
    std::array<float, 3> readLeft{}, readRight{};
    if (mixRing.read(readLeft.data(), readRight.data(), 3) != 3 ||
        readLeft[0] != 1 || readLeft[1] != 2 || readLeft[2] != 3 ||
        readRight[0] != -1 || readRight[1] != -2 || readRight[2] != -3) {
        std::cerr << "FAIL: MIX ring must preserve stereo channel order\\n";
        return 1;
    }
    const std::array<float, 3> wrapLeft{ 6, 7, 8 };
    const std::array<float, 3> wrapRight{ -6, -7, -8 };
    if (mixRing.write(wrapLeft.data(), wrapRight.data(), 3) != 3) {
        std::cerr << "FAIL: MIX ring must accept writes after its read cursor wraps\\n";
        return 1;
    }
    std::array<float, 4> finalLeft{}, finalRight{};
    if (mixRing.read(finalLeft.data(), finalRight.data(), 4) != 4 ||
        finalLeft[0] != 4 || finalLeft[1] != 6 || finalLeft[2] != 7 || finalLeft[3] != 8 ||
        finalRight[0] != -4 || finalRight[1] != -6 || finalRight[2] != -7 || finalRight[3] != -8 ||
        mixRing.availableFrames() != 0 || mixRing.droppedFrames() != 1) {
        std::cerr << "FAIL: MIX ring wrap-around ordering or accounting is incorrect\\n";
        return 1;
    }

    // A six-channel sum can exceed full scale even if no individual strip
    // clips. Verify that MIX and HEADPHONES have independent post-sum protection.
    mixpilot::MixerEngine busSafetyEngine;
    constexpr std::size_t busFrames = 4096;
    std::array<std::vector<float>, 6> busInputLeft;
    std::array<std::vector<float>, 6> busInputRight;
    std::array<const float*, 6> busInputLeftPointers{};
    std::array<const float*, 6> busInputRightPointers{};
    for (std::size_t channel = 0; channel < 6; ++channel) {
        busSafetyEngine.channel(channel).mixSend.store(1.0F);
        busSafetyEngine.channel(channel).headphonesSend.store(1.0F);
        busInputLeft[channel].assign(busFrames, 0.25F);
        busInputRight[channel].assign(busFrames, -0.25F);
        busInputLeftPointers[channel] = busInputLeft[channel].data();
        busInputRightPointers[channel] = busInputRight[channel].data();
    }

    std::array<float, busFrames> busMixLeft{}, busMixRight{}, busHpLeft{}, busHpRight{};
    busSafetyEngine.process(busInputLeftPointers.data(), busInputRightPointers.data(), 6,
        busMixLeft.data(), busMixRight.data(), busHpLeft.data(), busHpRight.data(), busFrames);

    constexpr float busCeiling = 0.89125094F;
    for (std::size_t frame = 0; frame < busFrames; ++frame) {
        if (std::fabs(busMixLeft[frame]) > busCeiling + 0.0001F ||
            std::fabs(busMixRight[frame]) > busCeiling + 0.0001F ||
            std::fabs(busHpLeft[frame]) > busCeiling + 0.0001F ||
            std::fabs(busHpRight[frame]) > busCeiling + 0.0001F) {
            std::cerr << "FAIL: summed MIX and HEADPHONES buses must stay below the -1 dBFS safety ceiling\\n";
            return 1;
        }
    }

    busSafetyEngine.masters().mixMuted.store(true);
    busSafetyEngine.process(busInputLeftPointers.data(), busInputRightPointers.data(), 6,
        busMixLeft.data(), busMixRight.data(), busHpLeft.data(), busHpRight.data(), busFrames);
    expectNear(busMixLeft.back(), 0.0F, "MIX master mute is isolated");
    if (std::fabs(busHpLeft.back()) < 0.8F) {
        std::cerr << "FAIL: muting MIX must not mute the independent HEADPHONES bus\\n";
        return 1;
    }

    busSafetyEngine.masters().mixMuted.store(false);
    busSafetyEngine.masters().headphonesMuted.store(true);
    busSafetyEngine.process(busInputLeftPointers.data(), busInputRightPointers.data(), 6,
        busMixLeft.data(), busMixRight.data(), busHpLeft.data(), busHpRight.data(), busFrames);
    expectNear(busHpLeft.back(), 0.0F, "HEADPHONES master mute is isolated");
    if (std::fabs(busMixLeft.back()) < 0.8F) {
        std::cerr << "FAIL: muting HEADPHONES must not mute the independent MIX bus\\n";
        return 1;
    }

    std::cout << "MixPilot engine tests passed.\n";
    return 0;
}
