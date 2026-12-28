#include "MixPilotNative.h"

#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {
void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}
void near(float actual, float expected, const char* message) {
    require(std::fabs(actual - expected) < 0.0001F, message);
}
}

int main() {
    MP_Engine* engine = mp_engine_create(2, 48000);
    require(engine != nullptr, "native engine is created");

    require(mp_engine_set_sample_rate(engine, 96000) == 1, "valid sample rate accepted");
    require(mp_engine_set_sample_rate(engine, 1000) == 0, "invalid sample rate rejected");

    MP_ChannelParams channel{};
    channel.mix_send = 0.5F;
    channel.headphones_send = 1.0F;
    channel.input_gain_db = 0.0F;
    channel.pan = 0.0F;
    channel.enabled = 1;
    channel.limiter_ceiling_db = -1.0F;
    require(mp_engine_set_channel(engine, 0, &channel) == 1, "channel parameters accepted");

    MP_ChannelParams readback{};
    require(mp_engine_get_channel(engine, 0, &readback) == 1, "channel parameters returned");
    near(readback.mix_send, 0.5F, "native parameter round-trip");

    MP_MasterParams master{ 1.0F, 1.0F, 0, 0 };
    mp_engine_set_masters(engine, &master);

    constexpr std::size_t frames = 16;
    std::array<float, frames> inputL{}, inputR{}, mixL{}, mixR{}, hpL{}, hpR{};
    inputL.fill(0.25F);
    inputR.fill(-0.25F);
    const float* left[]{ inputL.data() };
    const float* right[]{ inputR.data() };
    require(mp_engine_process(engine, left, right, 1, mixL.data(), mixR.data(), hpL.data(), hpR.data(), frames) == 1,
            "native process accepts planar buffers");
    near(mixL[0], 0.125F, "native MIX send is applied");
    near(hpR[0], -0.25F, "native headphone send is independent");

    MP_MeterValues meters{};
    mp_engine_get_meters(engine, 0, &meters);
    near(meters.input_peak, 0.25F, "input meter updated");
    near(meters.mix_peak, 0.125F, "mix meter updated");

    // Non-finite controls are sanitized instead of contaminating the engine.
    channel.mix_send = std::numeric_limits<float>::quiet_NaN();
    require(mp_engine_set_channel(engine, 0, &channel) == 1, "non-finite input is safely accepted and sanitized");
    require(mp_engine_get_channel(engine, 0, &readback) == 1, "sanitized channel parameters returned");
    near(readback.mix_send, 0.0F, "NaN send falls back to silence");

    inputL[0] = std::numeric_limits<float>::quiet_NaN();
    mp_engine_set_channel(engine, 0, &channel);
    require(mp_engine_process(engine, left, right, 1, mixL.data(), mixR.data(), hpL.data(), hpR.data(), frames) == 1,
            "native process handles invalid float samples");
    require(std::isfinite(mixL[0]) && std::isfinite(hpL[0]), "invalid input sample does not propagate NaN");

    mp_engine_destroy(engine);
    std::cout << "MixPilot native API tests passed.\n";
    return 0;
}
