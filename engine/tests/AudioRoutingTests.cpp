#include "AudioRouting.h"

#include <array>
#include <iostream>
#include <string_view>

int main() {
    using mixpilot::AudioInputChannel;
    using mixpilot::kAudioInputChannelCount;
    using mixpilot::kVirtualRenderChannelCount;
    using mixpilot::kVirtualRenderEndpointNames;

    constexpr std::array<AudioInputChannel, 6> expectedChannels{
        AudioInputChannel::Game,
        AudioInputChannel::Chat,
        AudioInputChannel::Media,
        AudioInputChannel::Aux1,
        AudioInputChannel::Aux2,
        AudioInputChannel::Mic
    };
    constexpr std::array<std::wstring_view, 5> expectedEndpoints{
        L"MixPilot GAME",
        L"MixPilot CHAT",
        L"MixPilot MEDIA",
        L"MixPilot AUX 1",
        L"MixPilot AUX 2"
    };

    static_assert(kAudioInputChannelCount == expectedChannels.size());
    static_assert(kVirtualRenderChannelCount == expectedEndpoints.size());

    for (std::size_t index = 0; index < expectedChannels.size(); ++index) {
        if (static_cast<std::size_t>(expectedChannels[index]) != index) {
            std::cerr << "Audio input channel index contract changed unexpectedly.\n";
            return 1;
        }
    }

    for (std::size_t index = 0; index < expectedEndpoints.size(); ++index) {
        if (kVirtualRenderEndpointNames[index] != expectedEndpoints[index]) {
            std::cerr << "Virtual endpoint order does not match the mixer channel order.\n";
            return 1;
        }
    }

    std::cout << "MixPilot audio routing contract tests passed.\n";
    return 0;
}
