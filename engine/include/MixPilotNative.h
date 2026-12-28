#pragma once

#include <stdint.h>

#if defined(_WIN32)
  #define MP_CALL __cdecl
  #if defined(MIXPILOT_NATIVE_EXPORTS)
    #define MP_API __declspec(dllexport)
  #else
    #define MP_API __declspec(dllimport)
  #endif
#else
  #define MP_CALL
  #define MP_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MP_Engine MP_Engine;

typedef struct MP_ChannelParams {
    float mix_send;
    float headphones_send;
    float input_gain_db;
    float pan;
    int32_t enabled;
    int32_t muted;
    int32_t solo;
    int32_t gate_enabled;
    float gate_threshold_db;
    int32_t eq_enabled;
    float eq_low_db;
    float eq_mid_db;
    float eq_high_db;
    int32_t compressor_enabled;
    float compressor_threshold_db;
    float compressor_ratio;
    int32_t limiter_enabled;
    float limiter_ceiling_db;
} MP_ChannelParams;

typedef struct MP_MasterParams {
    float mix;
    float headphones;
    int32_t mix_muted;
    int32_t headphones_muted;
} MP_MasterParams;

typedef struct MP_MeterValues {
    float input_peak;
    float output_peak;
    float mix_peak;
    float headphones_peak;
} MP_MeterValues;

MP_API MP_Engine* MP_CALL mp_engine_create(uint32_t channel_count, uint32_t sample_rate);
MP_API void MP_CALL mp_engine_destroy(MP_Engine* engine);
MP_API int32_t MP_CALL mp_engine_set_sample_rate(MP_Engine* engine, uint32_t sample_rate);
MP_API int32_t MP_CALL mp_engine_set_channel(MP_Engine* engine, uint32_t channel, const MP_ChannelParams* params);
MP_API int32_t MP_CALL mp_engine_get_channel(MP_Engine* engine, uint32_t channel, MP_ChannelParams* params);
MP_API void MP_CALL mp_engine_set_masters(MP_Engine* engine, const MP_MasterParams* params);
MP_API void MP_CALL mp_engine_get_meters(MP_Engine* engine, uint32_t channel, MP_MeterValues* meters);
MP_API int32_t MP_CALL mp_engine_process(
    MP_Engine* engine,
    const float* const* input_left,
    const float* const* input_right,
    uint32_t input_channel_count,
    float* mix_left,
    float* mix_right,
    float* headphones_left,
    float* headphones_right,
    uint32_t frame_count);

#ifdef __cplusplus
}
#endif
