#pragma once

#include <array>
#include <cstddef>
#include <string_view>

namespace mixpilot {

// Keep this index contract aligned with MixerState.DefaultChannels() and the
// order of virtual render device IDs passed to mp_audio_host_start_full().
enum class AudioInputChannel : std::size_t {
    Game = 0,
    Chat = 1,
    Media = 2,
    Aux1 = 3,
    Aux2 = 4,
    Mic = 5
};

inline constexpr std::size_t kVirtualRenderChannelCount = 5;
inline constexpr std::size_t kAudioInputChannelCount = 6;

inline constexpr std::array<std::wstring_view, kVirtualRenderChannelCount>
    kVirtualRenderEndpointNames{
        L"MixPilot GAME",
        L"MixPilot CHAT",
        L"MixPilot MEDIA",
        L"MixPilot AUX 1",
        L"MixPilot AUX 2"
    };

static_assert(static_cast<std::size_t>(AudioInputChannel::Game) == 0);
static_assert(static_cast<std::size_t>(AudioInputChannel::Chat) == 1);
static_assert(static_cast<std::size_t>(AudioInputChannel::Media) == 2);
static_assert(static_cast<std::size_t>(AudioInputChannel::Aux1) == 3);
static_assert(static_cast<std::size_t>(AudioInputChannel::Aux2) == 4);
static_assert(static_cast<std::size_t>(AudioInputChannel::Mic) == 5);
static_assert(static_cast<std::size_t>(AudioInputChannel::Mic) + 1 == kAudioInputChannelCount);

} // namespace mixpilot
