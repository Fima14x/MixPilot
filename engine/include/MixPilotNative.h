#pragma once

#include <stdint.h>
#include <stddef.h>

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
typedef struct MP_AudioDeviceList MP_AudioDeviceList;
typedef struct MP_AudioHost MP_AudioHost;

typedef struct MP_AudioHostStatus {
    int32_t state;          /* 0 = starting, 1 = running, 2 = stopped, 3 = error, 4 = reconnecting */
    int32_t last_error;     /* HRESULT on Windows */
    uint32_t sample_rate;
    uint32_t capture_buffer_frames;
    uint32_t render_buffer_frames;
    uint32_t capture_fifo_frames;
    int32_t capture_drift_ppm; /* Adaptive capture-to-render clock correction. */
    uint32_t loopback_active_mask; /* Bits 0..4: GAME, CHAT, MEDIA, AUX 1, AUX 2. */
    uint32_t mix_bus_fifo_frames;
    uint64_t mix_bus_dropped_frames;
    uint64_t captured_frames;
    uint64_t rendered_frames;
    uint64_t capture_overruns;
    uint64_t render_underruns;
    /* Per-route HRESULTs; appended to preserve existing C ABI field offsets. */
    int32_t loopback_error_game;
    int32_t loopback_error_chat;
    int32_t loopback_error_media;
    int32_t loopback_error_aux1;
    int32_t loopback_error_aux2;
} MP_AudioHostStatus;

typedef struct MP_AudioDeviceInfo {
    uint32_t flow;       /* 0 = render/playback, 1 = capture/recording */
    uint32_t state;      /* DEVICE_STATE_* bit flags from Windows Core Audio */
    int32_t is_default;  /* nonzero when this is the current console default */
    wchar_t id[512];     /* stable Windows endpoint ID, UTF-16 */
    wchar_t name[256];   /* friendly display name, UTF-16 */
} MP_AudioDeviceInfo;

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

/* Enumerate Windows Core Audio endpoints. The returned list is an immutable
   snapshot and must be released with mp_audio_device_list_destroy(). */
MP_API MP_AudioDeviceList* MP_CALL mp_audio_device_list_create(uint32_t flow);
MP_API uint32_t MP_CALL mp_audio_device_list_count(const MP_AudioDeviceList* list);
MP_API int32_t MP_CALL mp_audio_device_list_get(
    const MP_AudioDeviceList* list, uint32_t index, MP_AudioDeviceInfo* device);
MP_API int32_t MP_CALL mp_audio_device_list_error(const MP_AudioDeviceList* list);
MP_API void MP_CALL mp_audio_device_list_destroy(MP_AudioDeviceList* list);

/* WASAPI host: captures physical MIC and optional loopback streams from the
   five MixPilot playback endpoints (GAME, CHAT, MEDIA, AUX 1, AUX 2). The
   selected physical render endpoint receives HEADPHONES BUS. Null/empty IDs
   select Windows defaults where applicable. Virtual endpoints still require
   the separate kernel audio driver. */
MP_API MP_AudioHost* MP_CALL mp_audio_host_start_full(
    MP_Engine* engine,
    const wchar_t* capture_device_id,
    const wchar_t* render_device_id,
    const wchar_t* game_device_id,
    const wchar_t* chat_device_id,
    const wchar_t* media_device_id,
    const wchar_t* aux1_device_id,
    const wchar_t* aux2_device_id);
/* Compatibility entry point: starts physical MIC -> HEADPHONES only. */
MP_API MP_AudioHost* MP_CALL mp_audio_host_start(
    MP_Engine* engine, const wchar_t* capture_device_id, const wchar_t* render_device_id);
MP_API void MP_CALL mp_audio_host_stop(MP_AudioHost* host);
/* Attach the single MIX BUS consumer and read up to max_frames of planar float
   audio. Returns the number of frames copied; intended for a background
   transport thread, never the WASAPI render callback. */
MP_API uint32_t MP_CALL mp_audio_host_read_mix(
    MP_AudioHost* host, float* left, float* right, uint32_t max_frames);
MP_API void MP_CALL mp_audio_host_get_status(const MP_AudioHost* host, MP_AudioHostStatus* status);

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
