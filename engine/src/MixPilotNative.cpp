#include "MixPilotNative.h"
#include "MixerEngine.h"

#include <algorithm>
#include <cmath>
#include <new>

struct MP_Engine {
    mixpilot::MixerEngine core;
    uint32_t channelCount{6};
};

namespace {
float finiteClamp(float value, float low, float high, float fallback = 0.0F) noexcept {
    return std::isfinite(value) ? std::clamp(value, low, high) : fallback;
}
}

extern "C" {
MP_Engine* MP_CALL mp_engine_create(uint32_t channel_count, uint32_t sample_rate) {
    if (channel_count == 0 || channel_count > mixpilot::kMaxChannels || sample_rate < 8000 || sample_rate > 384000)
        return nullptr;
    auto* engine = new (std::nothrow) MP_Engine{};
    if (!engine) return nullptr;
    engine->channelCount = channel_count;
    engine->core.setSampleRate(static_cast<float>(sample_rate));
    return engine;
}

void MP_CALL mp_engine_destroy(MP_Engine* engine) { delete engine; }

int32_t MP_CALL mp_engine_set_sample_rate(MP_Engine* engine, uint32_t sample_rate) {
    if (!engine || sample_rate < 8000 || sample_rate > 384000) return 0;
    engine->core.setSampleRate(static_cast<float>(sample_rate));
    return 1;
}

int32_t MP_CALL mp_engine_set_channel(MP_Engine* engine, uint32_t index, const MP_ChannelParams* p) {
    if (!engine || !p || index >= engine->channelCount) return 0;
    auto& c = engine->core.channel(index);
    c.mixSend.store(finiteClamp(p->mix_send, 0.0F, 1.0F), std::memory_order_relaxed);
    c.headphonesSend.store(finiteClamp(p->headphones_send, 0.0F, 1.0F), std::memory_order_relaxed);
    c.inputGainDb.store(finiteClamp(p->input_gain_db, -60.0F, 24.0F), std::memory_order_relaxed);
    c.pan.store(finiteClamp(p->pan, -1.0F, 1.0F), std::memory_order_relaxed);
    c.enabled.store(p->enabled != 0, std::memory_order_relaxed);
    c.muted.store(p->muted != 0, std::memory_order_relaxed);
    c.solo.store(p->solo != 0, std::memory_order_relaxed);
    c.gateEnabled.store(p->gate_enabled != 0, std::memory_order_relaxed);
    c.gateThresholdDb.store(finiteClamp(p->gate_threshold_db, -90.0F, -5.0F, -55.0F), std::memory_order_relaxed);
    c.eqEnabled.store(p->eq_enabled != 0, std::memory_order_relaxed);
    c.eqLowDb.store(finiteClamp(p->eq_low_db, -18.0F, 18.0F), std::memory_order_relaxed);
    c.eqMidDb.store(finiteClamp(p->eq_mid_db, -18.0F, 18.0F), std::memory_order_relaxed);
    c.eqHighDb.store(finiteClamp(p->eq_high_db, -18.0F, 18.0F), std::memory_order_relaxed);
    c.compressorEnabled.store(p->compressor_enabled != 0, std::memory_order_relaxed);
    c.compressorThresholdDb.store(finiteClamp(p->compressor_threshold_db, -60.0F, 0.0F, -18.0F), std::memory_order_relaxed);
    c.compressorRatio.store(finiteClamp(p->compressor_ratio, 1.0F, 20.0F, 3.0F), std::memory_order_relaxed);
    c.limiterEnabled.store(p->limiter_enabled != 0, std::memory_order_relaxed);
    c.limiterCeilingDb.store(finiteClamp(p->limiter_ceiling_db, -12.0F, 0.0F, -1.0F), std::memory_order_relaxed);
    return 1;
}

int32_t MP_CALL mp_engine_get_channel(MP_Engine* engine, uint32_t index, MP_ChannelParams* p) {
    if (!engine || !p || index >= engine->channelCount) return 0;
    const auto& c = engine->core.channel(index);
    p->mix_send = c.mixSend.load(std::memory_order_relaxed);
    p->headphones_send = c.headphonesSend.load(std::memory_order_relaxed);
    p->input_gain_db = c.inputGainDb.load(std::memory_order_relaxed);
    p->pan = c.pan.load(std::memory_order_relaxed);
    p->enabled = c.enabled.load(std::memory_order_relaxed) ? 1 : 0;
    p->muted = c.muted.load(std::memory_order_relaxed) ? 1 : 0;
    p->solo = c.solo.load(std::memory_order_relaxed) ? 1 : 0;
    p->gate_enabled = c.gateEnabled.load(std::memory_order_relaxed) ? 1 : 0;
    p->gate_threshold_db = c.gateThresholdDb.load(std::memory_order_relaxed);
    p->eq_enabled = c.eqEnabled.load(std::memory_order_relaxed) ? 1 : 0;
    p->eq_low_db = c.eqLowDb.load(std::memory_order_relaxed);
    p->eq_mid_db = c.eqMidDb.load(std::memory_order_relaxed);
    p->eq_high_db = c.eqHighDb.load(std::memory_order_relaxed);
    p->compressor_enabled = c.compressorEnabled.load(std::memory_order_relaxed) ? 1 : 0;
    p->compressor_threshold_db = c.compressorThresholdDb.load(std::memory_order_relaxed);
    p->compressor_ratio = c.compressorRatio.load(std::memory_order_relaxed);
    p->limiter_enabled = c.limiterEnabled.load(std::memory_order_relaxed) ? 1 : 0;
    p->limiter_ceiling_db = c.limiterCeilingDb.load(std::memory_order_relaxed);
    return 1;
}

void MP_CALL mp_engine_set_masters(MP_Engine* engine, const MP_MasterParams* p) {
    if (!engine || !p) return;
    auto& m = engine->core.masters();
    m.mix.store(finiteClamp(p->mix, 0.0F, 1.0F, 1.0F), std::memory_order_relaxed);
    m.headphones.store(finiteClamp(p->headphones, 0.0F, 1.0F, 1.0F), std::memory_order_relaxed);
    m.mixMuted.store(p->mix_muted != 0, std::memory_order_relaxed);
    m.headphonesMuted.store(p->headphones_muted != 0, std::memory_order_relaxed);
}

void MP_CALL mp_engine_get_meters(MP_Engine* engine, uint32_t index, MP_MeterValues* meters) {
    if (!engine || !meters || index >= engine->channelCount) return;
    const auto& c = engine->core.channel(index);
    meters->input_peak = c.inputPeak.load(std::memory_order_relaxed);
    meters->output_peak = c.outputPeak.load(std::memory_order_relaxed);
    meters->mix_peak = engine->core.masters().mixPeak.load(std::memory_order_relaxed);
    meters->headphones_peak = engine->core.masters().headphonesPeak.load(std::memory_order_relaxed);
}

int32_t MP_CALL mp_engine_process(
    MP_Engine* engine,
    const float* const* input_left,
    const float* const* input_right,
    uint32_t input_channel_count,
    float* mix_left,
    float* mix_right,
    float* headphones_left,
    float* headphones_right,
    uint32_t frame_count) {
    if (!engine || !mix_left || !mix_right || !headphones_left || !headphones_right || input_channel_count > engine->channelCount)
        return 0;
    engine->core.process(input_left, input_right, input_channel_count,
        mix_left, mix_right, headphones_left, headphones_right, frame_count);
    return 1;
}
}
