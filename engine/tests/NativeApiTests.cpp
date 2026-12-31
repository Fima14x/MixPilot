#include "MixPilotNative.h"

#include <array>
#include <cstddef>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

static_assert(offsetof(MP_AudioHostStatus, loopback_active_mask) == 28,
    "C ABI: loopback mask must immediately follow the drift correction field");
static_assert(offsetof(MP_AudioHostStatus, mix_bus_fifo_frames) == 32,
    "C ABI: MIX FIFO count must follow the loopback mask");
static_assert(offsetof(MP_AudioHostStatus, mix_bus_dropped_frames) == 40,
    "C ABI: 64-bit MIX drop counter must be naturally aligned");
static_assert(offsetof(MP_AudioHostStatus, captured_frames) == 48,
    "C ABI: 64-bit audio counters must begin at offset 48");
static_assert(offsetof(MP_AudioHostStatus, loopback_error_game) == 88,
    "C ABI: per-route HRESULTs are appended after the existing status fields");
static_assert(offsetof(MP_AudioHostStatus, loopback_error_chat) == 92,
    "C ABI: CHAT HRESULT offset");
static_assert(offsetof(MP_AudioHostStatus, loopback_error_media) == 96,
    "C ABI: MEDIA HRESULT offset");
static_assert(offsetof(MP_AudioHostStatus, loopback_error_aux1) == 100,
    "C ABI: AUX 1 HRESULT offset");
static_assert(offsetof(MP_AudioHostStatus, loopback_error_aux2) == 104,
    "C ABI: AUX 2 HRESULT offset");
static_assert(offsetof(MP_AudioHostStatus, render_underruns) == 80,
    "C ABI: existing audio counter offset must remain unchanged");
static_assert(sizeof(MP_AudioHostStatus) == 112,
    "C ABI: native and managed audio status structures must have identical size");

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
    MP_AudioHostStatus noHostStatus{};
    mp_audio_host_get_status(nullptr, &noHostStatus);
    require(noHostStatus.state == 3, "missing WASAPI host reports unavailable state");
    require(noHostStatus.loopback_error_game == 0 &&
            noHostStatus.loopback_error_chat == 0 &&
            noHostStatus.loopback_error_media == 0 &&
            noHostStatus.loopback_error_aux1 == 0 &&
            noHostStatus.loopback_error_aux2 == 0,
            "missing WASAPI host zero-initializes all per-route diagnostics");
    require(mp_audio_host_start(nullptr, nullptr, nullptr) == nullptr,
            "WASAPI host rejects a null engine");
    require(mp_audio_host_start_full(nullptr, nullptr, nullptr, nullptr, nullptr,
                nullptr, nullptr, nullptr) == nullptr,
            "multi-source WASAPI host rejects a null engine");
    std::array<float, 8> emptyMixLeft{}, emptyMixRight{};
    require(mp_audio_host_read_mix(nullptr, emptyMixLeft.data(), emptyMixRight.data(), 8) == 0,
            "MIX bus read is safe when no audio host exists");
#if defined(_WIN32)
    MP_AudioDeviceList* renderDevices = mp_audio_device_list_create(0);
    require(renderDevices != nullptr, "Windows render endpoint catalog is created");
    require(mp_audio_device_list_error(renderDevices) == 0, "render endpoint enumeration succeeds");
    const uint32_t renderCount = mp_audio_device_list_count(renderDevices);
    for (uint32_t i = 0; i < renderCount; ++i) {
        MP_AudioDeviceInfo device{};
        require(mp_audio_device_list_get(renderDevices, i, &device) == 1, "render endpoint can be read");
        require(device.flow == 0, "render endpoint has render flow");
        require(device.id[0] != L'\\0', "render endpoint has a stable device ID");
        require(device.name[0] != L'\\0', "render endpoint has a friendly name");
    }
    require(mp_audio_device_list_get(renderDevices, renderCount, nullptr) == 0,
            "endpoint catalog rejects an invalid read");
    mp_audio_device_list_destroy(renderDevices);

    MP_AudioDeviceList* captureDevices = mp_audio_device_list_create(1);
    require(captureDevices != nullptr, "Windows capture endpoint catalog is created");
    require(mp_audio_device_list_error(captureDevices) == 0, "capture endpoint enumeration succeeds");
    mp_audio_device_list_destroy(captureDevices);
    require(mp_audio_device_list_create(2) == nullptr, "invalid endpoint flow is rejected");
#endif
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

    // The engine intentionally smooths fader changes over 5 ms. Use a block
    // long enough for the send to reach its steady-state value before checking it.
    constexpr std::size_t frames = 4096;
    std::array<float, frames> inputL{}, inputR{}, mixL{}, mixR{}, hpL{}, hpR{};
    inputL.fill(0.25F);
    inputR.fill(-0.25F);
    const float* left[]{ inputL.data() };
    const float* right[]{ inputR.data() };
    require(mp_engine_process(engine, left, right, 1, mixL.data(), mixR.data(), hpL.data(), hpR.data(), frames) == 1,
            "native process accepts planar buffers");
    near(mixL.back(), 0.125F, "native MIX send is applied after smoothing settles");
    near(hpR.back(), -0.25F, "native headphone send is independent");

    // The first block includes the initial fader transition. The master peak
    // meter reports the maximum of each block, so read another settled block
    // before comparing its value with the steady-state send.
    require(mp_engine_process(engine, left, right, 1, mixL.data(), mixR.data(), hpL.data(), hpR.data(), frames) == 1,
            "native process continues after the first block");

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
