#include "MixPilotNative.h"
#include "AdaptiveFifoClock.h"
#include "AudioRouting.h"
#include "SpscStereoFrameRing.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cmath>
#include <new>
#include <string>
#include <thread>
#include <utility>
#include <vector>

constexpr uint32_t kHostSampleRate = 48000;
constexpr size_t kMixBusFifoFrames = 48000;
constexpr uint32_t kMixerChannels = static_cast<uint32_t>(mixpilot::kAudioInputChannelCount);
constexpr uint32_t kVirtualRenderChannels = static_cast<uint32_t>(mixpilot::kVirtualRenderChannelCount);
constexpr uint32_t kMicChannel = static_cast<uint32_t>(mixpilot::AudioInputChannel::Mic);
static_assert(kMicChannel + 1 == kMixerChannels);

#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#include <avrt.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
#endif

struct MP_AudioHost {
    MP_Engine* engine{nullptr};
    std::atomic<int32_t> state{0}; // 0 starting, 1 running, 2 stopped, 3 error
    std::atomic<int32_t> last_error{0};
    std::atomic<uint64_t> captured_frames{0};
    std::atomic<uint64_t> rendered_frames{0};
    std::atomic<uint64_t> capture_overruns{0};
    std::atomic<uint64_t> render_underruns{0};
    std::atomic<uint32_t> capture_buffer_frames{0};
    std::atomic<uint32_t> render_buffer_frames{0};
    std::atomic<uint32_t> capture_fifo_frames{0};
    std::atomic<int32_t> capture_drift_ppm{0};
    std::atomic<uint32_t> loopback_active_mask{0};
    std::array<std::atomic<int32_t>, kVirtualRenderChannels> loopback_errors{};
    mixpilot::SpscStereoFrameRing<kMixBusFifoFrames> mix_bus_fifo;
    std::atomic<bool> mix_bus_reader_attached{false};
    std::atomic<bool> stop_requested{false};
#if defined(_WIN32)
    HANDLE stop_event{nullptr};
    std::thread worker;
#endif
};

#if defined(_WIN32)
namespace {
constexpr uint32_t kCaptureFifoFrames = 48000;

class UniqueHandle final {
public:
    UniqueHandle() noexcept = default;
    explicit UniqueHandle(HANDLE value) noexcept : value_(value) {}
    ~UniqueHandle() { if (value_) CloseHandle(value_); }
    UniqueHandle(const UniqueHandle&) = delete;
    UniqueHandle& operator=(const UniqueHandle&) = delete;
    HANDLE get() const noexcept { return value_; }
    explicit operator bool() const noexcept { return value_ != nullptr; }
    void reset(HANDLE value = nullptr) noexcept {
        if (value_) CloseHandle(value_);
        value_ = value;
    }
private:
    HANDLE value_;
};

class MmcssRegistration final {
public:
    MmcssRegistration() noexcept {
        DWORD taskIndex = 0;
        handle_ = AvSetMmThreadCharacteristicsW(L"Pro Audio", &taskIndex);
        if (handle_)
            (void)AvSetMmThreadPriority(handle_, AVRT_PRIORITY_HIGH);
    }
    ~MmcssRegistration() {
        if (handle_) (void)AvRevertMmThreadCharacteristics(handle_);
    }
    MmcssRegistration(const MmcssRegistration&) = delete;
    MmcssRegistration& operator=(const MmcssRegistration&) = delete;
private:
    HANDLE handle_{nullptr};
};

class ComApartment final {
public:
    ComApartment() noexcept : hr_(CoInitializeEx(nullptr, COINIT_MULTITHREADED)),
        initialized_(SUCCEEDED(hr_)) {}
    ~ComApartment() { if (initialized_) CoUninitialize(); }
    HRESULT result() const noexcept { return hr_; }
private:
    HRESULT hr_;
    bool initialized_;
};

HRESULT openEndpoint(
    IMMDeviceEnumerator* enumerator,
    EDataFlow flow,
    const std::wstring& requestedId,
    ComPtr<IMMDevice>& device) {
    if (!requestedId.empty())
        return enumerator->GetDevice(requestedId.c_str(), &device);
    return enumerator->GetDefaultAudioEndpoint(flow, eConsole, &device);
}

HRESULT createAudioClient(
    IMMDevice* device,
    HANDLE eventHandle,
    ComPtr<IAudioClient>& audioClient,
    uint32_t& bufferFrames,
    bool loopback = false) {
    HRESULT hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
        reinterpret_cast<void**>(audioClient.GetAddressOf()));
    if (FAILED(hr)) return hr;

    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    format.nChannels = 2;
    format.nSamplesPerSec = kHostSampleRate;
    format.wBitsPerSample = 32;
    format.nBlockAlign = static_cast<WORD>(format.nChannels * sizeof(float));
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
    format.cbSize = 0;

    const DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK |
        AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
        AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY |
        (loopback ? AUDCLNT_STREAMFLAGS_LOOPBACK : 0);

    // In shared-mode event-driven operation both duration arguments must be zero.
    hr = audioClient->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 0, 0, &format, nullptr);
    if (FAILED(hr)) return hr;

    hr = audioClient->SetEventHandle(eventHandle);
    if (FAILED(hr)) return hr;

    return audioClient->GetBufferSize(&bufferFrames);
}

void setHostError(MP_AudioHost* host, HRESULT error) noexcept {
    host->last_error.store(static_cast<int32_t>(error), std::memory_order_relaxed);
    host->state.store(3, std::memory_order_release);
}

void runAudioHost(
    MP_AudioHost* host,
    std::wstring captureId,
    std::wstring renderId,
    std::array<std::wstring, kVirtualRenderChannels> loopbackIds) {
    ComApartment apartment;
    if (FAILED(apartment.result())) {
        setHostError(host, apartment.result());
        return;
    }

    // Register the worker with Windows Multimedia Class Scheduler Service.
    // Failure is non-fatal: the audio path can still run at normal thread priority.
    MmcssRegistration mmcss;

    UniqueHandle renderEvent(CreateEventW(nullptr, FALSE, FALSE, nullptr));
    if (!renderEvent) {
        setHostError(host, HRESULT_FROM_WIN32(GetLastError()));
        return;
    }

    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<IMMDevice> micDevice;
    ComPtr<IMMDevice> renderDevice;
    ComPtr<IAudioClient> renderAudio;
    ComPtr<IAudioRenderClient> renderClient;
    std::array<ComPtr<IAudioClient>, kMixerChannels> sourceAudio{};
    std::array<ComPtr<IAudioCaptureClient>, kMixerChannels> sourceClients{};
    std::array<UniqueHandle, kMixerChannels> sourceEvents{};
    std::array<uint32_t, kMixerChannels> sourceBufferFrames{};
    std::array<bool, kMixerChannels> sourceStarted{};
    std::array<bool, kMixerChannels> sourceActive{};

    constexpr uint32_t micChannel = kMicChannel;
    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
        IID_PPV_ARGS(&enumerator));
    if (SUCCEEDED(hr))
        hr = openEndpoint(enumerator.Get(), eCapture, captureId, micDevice);
    if (SUCCEEDED(hr))
        hr = openEndpoint(enumerator.Get(), eRender, renderId, renderDevice);

    // The physical microphone is required. Each MixPilot playback endpoint is
    // optional until the virtual driver is installed; an unavailable strip
    // stays silent without preventing the other sources from running.
    if (SUCCEEDED(hr)) {
        sourceEvents[micChannel].reset(CreateEventW(nullptr, FALSE, FALSE, nullptr));
        if (!sourceEvents[micChannel])
            hr = HRESULT_FROM_WIN32(GetLastError());
    }
    if (SUCCEEDED(hr))
        hr = createAudioClient(micDevice.Get(), sourceEvents[micChannel].get(),
            sourceAudio[micChannel], sourceBufferFrames[micChannel]);
    if (SUCCEEDED(hr))
        hr = sourceAudio[micChannel]->GetService(IID_PPV_ARGS(&sourceClients[micChannel]));

    uint32_t renderBufferFrames = 0;
    if (SUCCEEDED(hr))
        hr = createAudioClient(renderDevice.Get(), renderEvent.get(),
            renderAudio, renderBufferFrames);
    if (SUCCEEDED(hr))
        hr = renderAudio->GetService(IID_PPV_ARGS(&renderClient));

    if (FAILED(hr)) {
        setHostError(host, hr);
        return;
    }

    host->capture_buffer_frames.store(sourceBufferFrames[micChannel], std::memory_order_relaxed);
    host->render_buffer_frames.store(renderBufferFrames, std::memory_order_relaxed);

    // Open loopback capture clients on the five MixPilot render endpoints.
    // WASAPI captures the audio each application sends to its selected endpoint.
    for (uint32_t channel = 0; channel < micChannel; ++channel) {
        host->loopback_errors[channel].store(0, std::memory_order_relaxed);
        if (loopbackIds[channel].empty())
            continue;

        HRESULT loopbackHr = S_OK;
        ComPtr<IMMDevice> loopbackDevice;
        sourceEvents[channel].reset(CreateEventW(nullptr, FALSE, FALSE, nullptr));
        if (!sourceEvents[channel]) {
            loopbackHr = HRESULT_FROM_WIN32(GetLastError());
            host->loopback_errors[channel].store(
                static_cast<int32_t>(loopbackHr), std::memory_order_relaxed);
            continue;
        }

        loopbackHr = openEndpoint(enumerator.Get(), eRender, loopbackIds[channel], loopbackDevice);
        if (SUCCEEDED(loopbackHr)) {
            loopbackHr = createAudioClient(loopbackDevice.Get(), sourceEvents[channel].get(),
                sourceAudio[channel], sourceBufferFrames[channel], true);
        }
        if (SUCCEEDED(loopbackHr)) {
            loopbackHr = sourceAudio[channel]->GetService(IID_PPV_ARGS(&sourceClients[channel]));
        }

        if (FAILED(loopbackHr)) {
            host->loopback_errors[channel].store(
                static_cast<int32_t>(loopbackHr), std::memory_order_relaxed);
            sourceClients[channel].Reset();
            sourceAudio[channel].Reset();
            sourceEvents[channel].reset();
        }
    }

    // Start the microphone capture first; if it fails, the selected physical
    // input is unavailable and there is no useful host to keep alive.
    hr = sourceAudio[micChannel]->Start();
    if (FAILED(hr)) {
        setHostError(host, hr);
        return;
    }
    sourceStarted[micChannel] = true;
    sourceActive[micChannel] = true;

    uint32_t loopbackMask = 0;
    for (uint32_t channel = 0; channel < micChannel; ++channel) {
        if (!sourceAudio[channel])
            continue;

        const HRESULT loopbackHr = sourceAudio[channel]->Start();
        if (SUCCEEDED(loopbackHr)) {
            host->loopback_errors[channel].store(0, std::memory_order_relaxed);
            sourceStarted[channel] = true;
            sourceActive[channel] = true;
            loopbackMask |= (1u << channel);
        } else {
            host->loopback_errors[channel].store(
                static_cast<int32_t>(loopbackHr), std::memory_order_relaxed);
            sourceClients[channel].Reset();
            sourceAudio[channel].Reset();
            sourceEvents[channel].reset();
        }
    }
    host->loopback_active_mask.store(loopbackMask, std::memory_order_relaxed);

    if (renderBufferFrames == 0 || renderBufferFrames > 65536) {
        setHostError(host, E_INVALIDARG);
        for (uint32_t channel = 0; channel < kMixerChannels; ++channel)
            if (sourceStarted[channel]) sourceAudio[channel]->Stop();
        return;
    }
    for (uint32_t channel = 0; channel < kMixerChannels; ++channel) {
        if (sourceActive[channel] &&
            (sourceBufferFrames[channel] == 0 || sourceBufferFrames[channel] > 65536)) {
            setHostError(host, E_INVALIDARG);
            for (uint32_t stopChannel = 0; stopChannel < kMixerChannels; ++stopChannel)
                if (sourceStarted[stopChannel]) sourceAudio[stopChannel]->Stop();
            return;
        }
    }

    hr = renderAudio->Start();
    if (FAILED(hr)) {
        for (uint32_t channel = 0; channel < kMixerChannels; ++channel)
            if (sourceStarted[channel]) sourceAudio[channel]->Stop();
        setHostError(host, hr);
        return;
    }

    // Allocate all FIFO and processing buffers before the event loop.
    std::array<std::vector<float>, kMixerChannels> fifoLeft;
    std::array<std::vector<float>, kMixerChannels> fifoRight;
    std::array<size_t, kMixerChannels> fifoRead{};
    std::array<size_t, kMixerChannels> fifoWrite{};
    std::array<size_t, kMixerChannels> fifoCount{};
    std::array<double, kMixerChannels> fifoReadPhase{};
    std::array<mixpilot::AdaptiveFifoClock, kMixerChannels> fifoClock;
    std::array<size_t, kMixerChannels> targetFifoFrames{};
    for (uint32_t channel = 0; channel < kMixerChannels; ++channel) {
        fifoLeft[channel].resize(kCaptureFifoFrames, 0.0F);
        fifoRight[channel].resize(kCaptureFifoFrames, 0.0F);
        if (sourceActive[channel]) {
            targetFifoFrames[channel] = std::clamp<size_t>(
                static_cast<size_t>(sourceBufferFrames[channel]) + static_cast<size_t>(renderBufferFrames),
                960, kCaptureFifoFrames / 2);
        }
    }

    std::array<std::vector<float>, kMixerChannels> inputLeft;
    std::array<std::vector<float>, kMixerChannels> inputRight;
    std::array<const float*, kMixerChannels> inputLeftPointers{};
    std::array<const float*, kMixerChannels> inputRightPointers{};
    for (uint32_t channel = 0; channel < kMixerChannels; ++channel) {
        inputLeft[channel].resize(renderBufferFrames);
        inputRight[channel].resize(renderBufferFrames);
        inputLeftPointers[channel] = inputLeft[channel].data();
        inputRightPointers[channel] = inputRight[channel].data();
    }

    std::vector<float> mixLeft(renderBufferFrames);
    std::vector<float> mixRight(renderBufferFrames);
    std::vector<float> headphonesLeft(renderBufferFrames);
    std::vector<float> headphonesRight(renderBufferFrames);

    // Construct the wait set once. It contains only streams that successfully
    // started, followed by the physical render event.
    std::array<HANDLE, kMixerChannels + 2> waitHandles{};
    std::array<uint32_t, kMixerChannels> waitSourceChannels{};
    DWORD waitHandleCount = 1;
    waitHandles[0] = host->stop_event;
    for (uint32_t channel = 0; channel < kMixerChannels; ++channel) {
        if (!sourceActive[channel])
            continue;
        waitHandles[waitHandleCount] = sourceEvents[channel].get();
        waitSourceChannels[waitHandleCount - 1] = channel;
        ++waitHandleCount;
    }
    const DWORD renderWaitIndex = waitHandleCount;
    waitHandles[waitHandleCount++] = renderEvent.get();

    // A previous host attempt may have failed because a selected device was
    // unplugged or invalidated. Clear the last HRESULT only after the new
    // endpoint clients have all started successfully.
    host->last_error.store(0, std::memory_order_relaxed);
    host->state.store(1, std::memory_order_release);
    bool running = true;

    auto drainCapture = [&](uint32_t channel) -> bool {
        auto restartHostAfterOptionalFailure = [&](HRESULT error) {
            sourceActive[channel] = false;
            loopbackMask &= ~(1u << channel);
            host->loopback_active_mask.store(loopbackMask, std::memory_order_relaxed);
            if (sourceStarted[channel]) sourceAudio[channel]->Stop();
            sourceStarted[channel] = false;
            sourceClients[channel].Reset();
            sourceAudio[channel].Reset();
            host->loopback_errors[channel].store(
                static_cast<int32_t>(error), std::memory_order_relaxed);
            // Keep the event handle alive while it remains in the immutable wait set.
            // A virtual endpoint invalidated mid-stream must be reopened; leaving this
            // route permanently inactive makes a channel silently disappear until the
            // user manually stops and restarts the entire audio host.
            setHostError(host, error);
        };

        for (;;) {
            UINT32 packetFrames = 0;
            HRESULT captureHr = sourceClients[channel]->GetNextPacketSize(&packetFrames);
            if (FAILED(captureHr)) {
                if (channel == micChannel) {
                    setHostError(host, captureHr);
                    return false;
                }
                restartHostAfterOptionalFailure(captureHr);
                return false;
            }
            if (packetFrames == 0)
                return true;

            BYTE* packet = nullptr;
            UINT32 frames = 0;
            DWORD flags = 0;
            captureHr = sourceClients[channel]->GetBuffer(&packet, &frames, &flags, nullptr, nullptr);
            if (FAILED(captureHr)) {
                if (channel == micChannel) {
                    setHostError(host, captureHr);
                    return false;
                }
                restartHostAfterOptionalFailure(captureHr);
                return false;
            }

            const float* samples = reinterpret_cast<const float*>(packet);
            for (UINT32 frame = 0; frame < frames; ++frame) {
                float left = 0.0F;
                float right = 0.0F;
                if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) == 0 && samples) {
                    left = samples[frame * 2];
                    right = samples[frame * 2 + 1];
                }
                if (fifoCount[channel] == kCaptureFifoFrames) {
                    fifoRead[channel] = (fifoRead[channel] + 1) % kCaptureFifoFrames;
                    --fifoCount[channel];
                    host->capture_overruns.fetch_add(1, std::memory_order_relaxed);
                }
                fifoLeft[channel][fifoWrite[channel]] = left;
                fifoRight[channel][fifoWrite[channel]] = right;
                fifoWrite[channel] = (fifoWrite[channel] + 1) % kCaptureFifoFrames;
                ++fifoCount[channel];
            }
            host->captured_frames.fetch_add(frames, std::memory_order_relaxed);
            captureHr = sourceClients[channel]->ReleaseBuffer(frames);
            if (FAILED(captureHr)) {
                if (channel == micChannel) {
                    setHostError(host, captureHr);
                    return false;
                }
                restartHostAfterOptionalFailure(captureHr);
                return false;
            }
        }
    };

    while (running && !host->stop_requested.load(std::memory_order_acquire)) {
        const DWORD wait = WaitForMultipleObjects(waitHandleCount, waitHandles.data(), FALSE, 5000);
        if (wait == WAIT_OBJECT_0)
            break;
        if (wait == WAIT_TIMEOUT)
            continue;
        if (wait == WAIT_FAILED) {
            setHostError(host, HRESULT_FROM_WIN32(GetLastError()));
            break;
        }

        const DWORD signaledIndex = wait - WAIT_OBJECT_0;
        bool renderSignaled = signaledIndex == renderWaitIndex;

        // Drain the first event returned by WaitForMultipleObjects.
        if (signaledIndex > 0 && signaledIndex < renderWaitIndex) {
            const uint32_t channel = waitSourceChannels[signaledIndex - 1];
            if (sourceActive[channel])
                running = drainCapture(channel);
        }

        // WaitForMultipleObjects returns only one signaled handle. Poll the
        // remaining capture events so a busy mic/loopback cannot starve the
        // physical render clock when several devices signal together.
        for (uint32_t channel = 0; channel < kMixerChannels && running; ++channel) {
            if (!sourceActive[channel])
                continue;
            const DWORD sourceWait = WaitForSingleObject(sourceEvents[channel].get(), 0);
            if (sourceWait == WAIT_OBJECT_0) {
                running = drainCapture(channel);
            } else if (sourceWait == WAIT_FAILED) {
                setHostError(host, HRESULT_FROM_WIN32(GetLastError()));
                running = false;
            }
        }

        const DWORD renderWait = WaitForSingleObject(renderEvent.get(), 0);
        if (renderWait == WAIT_OBJECT_0) {
            renderSignaled = true;
        } else if (renderWait == WAIT_FAILED) {
            setHostError(host, HRESULT_FROM_WIN32(GetLastError()));
            running = false;
        }

        if (!running)
            break;

        if (renderSignaled) {
            UINT32 padding = 0;
            hr = renderAudio->GetCurrentPadding(&padding);
            if (FAILED(hr) || padding > renderBufferFrames) {
                setHostError(host, FAILED(hr) ? hr : E_UNEXPECTED);
                break;
            }

            const UINT32 frames = renderBufferFrames - padding;
            if (frames == 0)
                continue;

            BYTE* outputBytes = nullptr;
            hr = renderClient->GetBuffer(frames, &outputBytes);
            if (FAILED(hr)) {
                setHostError(host, hr);
                break;
            }

            uint64_t missingFrames = 0;
            uint32_t maxFifoFill = 0;
            int32_t worstDriftPpm = 0;
            for (uint32_t channel = 0; channel < kMixerChannels; ++channel) {
                if (!sourceActive[channel]) {
                    std::fill_n(inputLeft[channel].data(), frames, 0.0F);
                    std::fill_n(inputRight[channel].data(), frames, 0.0F);
                    continue;
                }

                const double readStep = fifoClock[channel].update(
                    fifoCount[channel], targetFifoFrames[channel]);
                const int32_t driftPpm = fifoClock[channel].correctionPpm();
                if (std::abs(driftPpm) > std::abs(worstDriftPpm))
                    worstDriftPpm = driftPpm;

                for (UINT32 frame = 0; frame < frames; ++frame) {
                    if (fifoCount[channel] == 0) {
                        inputLeft[channel][frame] = 0.0F;
                        inputRight[channel][frame] = 0.0F;
                        fifoReadPhase[channel] = 0.0;
                        ++missingFrames;
                        continue;
                    }

                    const size_t nextIndex = (fifoRead[channel] + 1) % kCaptureFifoFrames;
                    const float sample0Left = fifoLeft[channel][fifoRead[channel]];
                    const float sample0Right = fifoRight[channel][fifoRead[channel]];
                    const float sample1Left = fifoCount[channel] > 1 ? fifoLeft[channel][nextIndex] : sample0Left;
                    const float sample1Right = fifoCount[channel] > 1 ? fifoRight[channel][nextIndex] : sample0Right;
                    const float fraction = static_cast<float>(fifoReadPhase[channel]);
                    inputLeft[channel][frame] = sample0Left + (sample1Left - sample0Left) * fraction;
                    inputRight[channel][frame] = sample0Right + (sample1Right - sample0Right) * fraction;

                    fifoReadPhase[channel] += readStep;
                    const size_t toConsume = static_cast<size_t>(fifoReadPhase[channel]);
                    if (toConsume != 0) {
                        const size_t consumed = std::min(toConsume, fifoCount[channel]);
                        fifoRead[channel] = (fifoRead[channel] + consumed) % kCaptureFifoFrames;
                        fifoCount[channel] -= consumed;
                        fifoReadPhase[channel] -= static_cast<double>(consumed);
                    }
                }

                maxFifoFill = std::max(maxFifoFill, static_cast<uint32_t>(fifoCount[channel]));
            }

            host->capture_fifo_frames.store(maxFifoFill, std::memory_order_relaxed);
            host->capture_drift_ppm.store(worstDriftPpm, std::memory_order_relaxed);
            if (missingFrames != 0)
                host->render_underruns.fetch_add(missingFrames, std::memory_order_relaxed);

            const int32_t processed = mp_engine_process(host->engine,
                inputLeftPointers.data(), inputRightPointers.data(), kMixerChannels,
                mixLeft.data(), mixRight.data(), headphonesLeft.data(), headphonesRight.data(),
                frames);
            if (processed != 1) {
                // Both buses must be silent if the DSP rejects a block. Never
                // forward stale/uninitialized MIX samples to the driver.
                std::fill_n(mixLeft.data(), frames, 0.0F);
                std::fill_n(mixRight.data(), frames, 0.0F);
                std::fill_n(headphonesLeft.data(), frames, 0.0F);
                std::fill_n(headphonesRight.data(), frames, 0.0F);
            }

            float* output = reinterpret_cast<float*>(outputBytes);
            for (UINT32 frame = 0; frame < frames; ++frame) {
                output[frame * 2] = headphonesLeft[frame];
                output[frame * 2 + 1] = headphonesRight[frame];
            }

            hr = renderClient->ReleaseBuffer(frames, 0);
            if (FAILED(hr)) {
                setHostError(host, hr);
                break;
            }
            host->rendered_frames.fetch_add(frames, std::memory_order_relaxed);

            // Never make the audio callback wait for the user-mode driver
            // transport. When a consumer is attached, append complete stereo
            // frames to a bounded SPSC ring and drop newest frames on overflow.
            if (host->mix_bus_reader_attached.load(std::memory_order_acquire)) {
                (void)host->mix_bus_fifo.write(mixLeft.data(), mixRight.data(), frames);
            }
        }
    }

    if (renderAudio)
        renderAudio->Stop();
    for (uint32_t channel = 0; channel < kMixerChannels; ++channel) {
        if (sourceStarted[channel] && sourceAudio[channel])
            sourceAudio[channel]->Stop();
    }

    // The host no longer owns live loopback streams after leaving this worker
    // loop. Do not let the UI report stale ACTIVE routes during automatic reopen.
    // Keep per-route HRESULTs intact so the actual failure remains diagnosable.
    host->loopback_active_mask.store(0, std::memory_order_release);
    host->capture_fifo_frames.store(0, std::memory_order_relaxed);
    host->capture_drift_ppm.store(0, std::memory_order_relaxed);

    if (host->state.load(std::memory_order_acquire) != 3)
        host->state.store(2, std::memory_order_release);
}
} // namespace
#endif

extern "C" {

MP_AudioHost* MP_CALL mp_audio_host_start_full(
    MP_Engine* engine,
    const wchar_t* capture_device_id,
    const wchar_t* render_device_id,
    const wchar_t* game_device_id,
    const wchar_t* chat_device_id,
    const wchar_t* media_device_id,
    const wchar_t* aux1_device_id,
    const wchar_t* aux2_device_id) {
    if (!engine) return nullptr;

#if defined(_WIN32)
    auto* host = new (std::nothrow) MP_AudioHost{};
    if (!host) return nullptr;
    host->engine = engine;
    host->stop_event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!host->stop_event) {
        delete host;
        return nullptr;
    }

    try {
        const std::wstring captureId = capture_device_id ? capture_device_id : L"";
        const std::wstring renderId = render_device_id ? render_device_id : L"";
        const std::array<const wchar_t*, kVirtualRenderChannels> requestedIds{
            game_device_id, chat_device_id, media_device_id, aux1_device_id, aux2_device_id
        };
        std::array<std::wstring, kVirtualRenderChannels> loopbackIds{};
        for (size_t i = 0; i < loopbackIds.size(); ++i)
            loopbackIds[i] = requestedIds[i] ? requestedIds[i] : L"";

        host->worker = std::thread([host, captureId, renderId, loopbackIds]() mutable {
            // Recover from transient endpoint invalidation (device unplug,
            // USB power transition, driver restart). Reopen the exact saved
            // endpoint IDs; do not silently switch a user's routing to another
            // default device. Backoff is interruptible by the host stop event.
            DWORD retryDelayMs = 250;
            while (!host->stop_requested.load(std::memory_order_acquire)) {
                host->state.store(0, std::memory_order_release);
                try {
                    runAudioHost(host, captureId, renderId, loopbackIds);
                } catch (const std::bad_alloc&) {
                    setHostError(host, E_OUTOFMEMORY);
                } catch (...) {
                    setHostError(host, E_FAIL);
                }

                if (host->stop_requested.load(std::memory_order_acquire))
                    break;

                if (host->state.load(std::memory_order_acquire) != 3)
                    break;

                host->state.store(4, std::memory_order_release);
                if (WaitForSingleObject(host->stop_event, retryDelayMs) == WAIT_OBJECT_0)
                    break;
                retryDelayMs = std::min<DWORD>(retryDelayMs * 2, 5000);
            }

            if (host->stop_requested.load(std::memory_order_acquire))
                host->state.store(2, std::memory_order_release);
        });
    } catch (...) {
        CloseHandle(host->stop_event);
        delete host;
        return nullptr;
    }
    return host;
#else
    (void)capture_device_id;
    (void)render_device_id;
    (void)game_device_id;
    (void)chat_device_id;
    (void)media_device_id;
    (void)aux1_device_id;
    (void)aux2_device_id;
    return nullptr;
#endif
}

MP_AudioHost* MP_CALL mp_audio_host_start(
    MP_Engine* engine,
    const wchar_t* capture_device_id,
    const wchar_t* render_device_id) {
    return mp_audio_host_start_full(engine, capture_device_id, render_device_id,
        nullptr, nullptr, nullptr, nullptr, nullptr);
}

void MP_CALL mp_audio_host_stop(MP_AudioHost* host) {
    if (!host) return;
#if defined(_WIN32)
    host->stop_requested.store(true, std::memory_order_release);
    if (host->stop_event) SetEvent(host->stop_event);
    if (host->worker.joinable()) host->worker.join();
    if (host->stop_event) CloseHandle(host->stop_event);
#endif
    delete host;
}

uint32_t MP_CALL mp_audio_host_read_mix(
    MP_AudioHost* host, float* left, float* right, uint32_t max_frames) {
    if (!host || !left || !right || max_frames == 0)
        return 0;

    // First read attaches the single consumer. The producer does not buffer MIX
    // audio before that point, avoiding pointless filling/drops during setup.
    host->mix_bus_reader_attached.store(true, std::memory_order_release);

    return static_cast<uint32_t>(host->mix_bus_fifo.read(left, right, max_frames));
}

void MP_CALL mp_audio_host_get_status(const MP_AudioHost* host, MP_AudioHostStatus* status) {
    if (!status) return;
    *status = MP_AudioHostStatus{};
    if (!host) {
        status->state = 3;
        status->last_error = -1;
        return;
    }
    status->state = host->state.load(std::memory_order_acquire);
    status->last_error = host->last_error.load(std::memory_order_relaxed);
    status->sample_rate = kHostSampleRate;
    status->capture_buffer_frames = host->capture_buffer_frames.load(std::memory_order_relaxed);
    status->render_buffer_frames = host->render_buffer_frames.load(std::memory_order_relaxed);
    status->capture_fifo_frames = host->capture_fifo_frames.load(std::memory_order_relaxed);
    status->capture_drift_ppm = host->capture_drift_ppm.load(std::memory_order_relaxed);
    status->loopback_active_mask = host->loopback_active_mask.load(std::memory_order_relaxed);
    status->mix_bus_fifo_frames = static_cast<uint32_t>(host->mix_bus_fifo.availableFrames());
    status->mix_bus_dropped_frames = host->mix_bus_fifo.droppedFrames();
    status->captured_frames = host->captured_frames.load(std::memory_order_relaxed);
    status->rendered_frames = host->rendered_frames.load(std::memory_order_relaxed);
    status->capture_overruns = host->capture_overruns.load(std::memory_order_relaxed);
    status->render_underruns = host->render_underruns.load(std::memory_order_relaxed);
    status->loopback_error_game = host->loopback_errors[0].load(std::memory_order_relaxed);
    status->loopback_error_chat = host->loopback_errors[1].load(std::memory_order_relaxed);
    status->loopback_error_media = host->loopback_errors[2].load(std::memory_order_relaxed);
    status->loopback_error_aux1 = host->loopback_errors[3].load(std::memory_order_relaxed);
    status->loopback_error_aux2 = host->loopback_errors[4].load(std::memory_order_relaxed);
}

} // extern "C"
