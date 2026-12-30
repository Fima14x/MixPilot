#include "MixPilotNative.h"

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
    std::atomic<bool> stop_requested{false};
#if defined(_WIN32)
    HANDLE stop_event{nullptr};
    std::thread worker;
#endif
};

#if defined(_WIN32)
namespace {
constexpr uint32_t kMixerChannels = 6;
constexpr uint32_t kCaptureFifoFrames = 48000;

class UniqueHandle final {
public:
    explicit UniqueHandle(HANDLE value = nullptr) noexcept : value_(value) {}
    ~UniqueHandle() { if (value_) CloseHandle(value_); }
    UniqueHandle(const UniqueHandle&) = delete;
    UniqueHandle& operator=(const UniqueHandle&) = delete;
    HANDLE get() const noexcept { return value_; }
    explicit operator bool() const noexcept { return value_ != nullptr; }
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
    uint32_t& bufferFrames) {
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
        AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;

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

void runAudioHost(MP_AudioHost* host, std::wstring captureId, std::wstring renderId) {
    ComApartment apartment;
    if (FAILED(apartment.result())) {
        setHostError(host, apartment.result());
        return;
    }

    // Register the worker with Windows Multimedia Class Scheduler Service.
    // Failure is non-fatal: the audio path can still run at normal thread priority.
    MmcssRegistration mmcss;

    UniqueHandle captureEvent(CreateEventW(nullptr, FALSE, FALSE, nullptr));
    UniqueHandle renderEvent(CreateEventW(nullptr, FALSE, FALSE, nullptr));
    if (!captureEvent || !renderEvent) {
        setHostError(host, HRESULT_FROM_WIN32(GetLastError()));
        return;
    }

    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<IMMDevice> captureDevice;
    ComPtr<IMMDevice> renderDevice;
    ComPtr<IAudioClient> captureAudio;
    ComPtr<IAudioClient> renderAudio;
    ComPtr<IAudioCaptureClient> captureClient;
    ComPtr<IAudioRenderClient> renderClient;
    bool captureStarted = false;
    bool renderStarted = false;
    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
        IID_PPV_ARGS(&enumerator));
    if (SUCCEEDED(hr)) hr = openEndpoint(enumerator.Get(), eCapture, captureId, captureDevice);
    if (SUCCEEDED(hr)) hr = openEndpoint(enumerator.Get(), eRender, renderId, renderDevice);

    uint32_t captureBufferFrames = 0;
    uint32_t renderBufferFrames = 0;
    if (SUCCEEDED(hr))
        hr = createAudioClient(captureDevice.Get(), captureEvent.get(), captureAudio, captureBufferFrames);
    if (SUCCEEDED(hr))
        hr = createAudioClient(renderDevice.Get(), renderEvent.get(), renderAudio, renderBufferFrames);
    if (SUCCEEDED(hr))
        hr = captureAudio->GetService(IID_PPV_ARGS(&captureClient));
    if (SUCCEEDED(hr))
        hr = renderAudio->GetService(IID_PPV_ARGS(&renderClient));

    if (SUCCEEDED(hr)) {
        hr = captureAudio->Start();
        captureStarted = SUCCEEDED(hr);
    }
    if (SUCCEEDED(hr)) {
        hr = renderAudio->Start();
        renderStarted = SUCCEEDED(hr);
    }
    if (FAILED(hr)) {
        if (renderStarted) renderAudio->Stop();
        if (captureStarted) captureAudio->Stop();
        setHostError(host, hr);
        return;
    }

    if (captureBufferFrames == 0 || captureBufferFrames > 65536 ||
        renderBufferFrames == 0 || renderBufferFrames > 65536) {
        setHostError(host, E_INVALIDARG);
        captureAudio->Stop();
        renderAudio->Stop();
        return;
    }
    host->capture_buffer_frames.store(captureBufferFrames, std::memory_order_relaxed);
    host->render_buffer_frames.store(renderBufferFrames, std::memory_order_relaxed);

    // All callback buffers and the capture FIFO are allocated before entering the
    // event loop. The event loop is the sole FIFO producer and consumer.
    std::vector<float> fifoLeft(kCaptureFifoFrames, 0.0F);
    std::vector<float> fifoRight(kCaptureFifoFrames, 0.0F);
    size_t fifoRead = 0;
    size_t fifoWrite = 0;
    size_t fifoCount = 0;
    // Keep a small, bounded target occupancy and continuously trim the
    // capture-to-render ratio so independent device clocks cannot walk apart.
    const size_t targetFifoFrames = std::clamp<size_t>(
        static_cast<size_t>(captureBufferFrames) + static_cast<size_t>(renderBufferFrames),
        960, kCaptureFifoFrames / 2);
    double fifoReadPhase = 0.0;
    double driftIntegral = 0.0;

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

    host->state.store(1, std::memory_order_release);
    HANDLE waitHandles[3]{ host->stop_event, captureEvent.get(), renderEvent.get() };
    bool running = true;
    while (running && !host->stop_requested.load(std::memory_order_acquire)) {
        const DWORD wait = WaitForMultipleObjects(3, waitHandles, FALSE, 5000);
        if (wait == WAIT_OBJECT_0) {
            break;
        }
        if (wait == WAIT_TIMEOUT) {
            // Periodic wake-up is a liveness check; the audio clients remain event driven.
            continue;
        }
        if (wait == WAIT_FAILED) {
            setHostError(host, HRESULT_FROM_WIN32(GetLastError()));
            break;
        }

        if (wait == WAIT_OBJECT_0 + 1) {
            for (;;) {
                UINT32 packetFrames = 0;
                hr = captureClient->GetNextPacketSize(&packetFrames);
                if (FAILED(hr)) {
                    setHostError(host, hr);
                    running = false;
                    break;
                }
                if (packetFrames == 0) break;

                BYTE* packet = nullptr;
                UINT32 frames = 0;
                DWORD flags = 0;
                hr = captureClient->GetBuffer(&packet, &frames, &flags, nullptr, nullptr);
                if (FAILED(hr)) {
                    setHostError(host, hr);
                    running = false;
                    break;
                }

                const float* samples = reinterpret_cast<const float*>(packet);
                for (UINT32 frame = 0; frame < frames; ++frame) {
                    float left = 0.0F;
                    float right = 0.0F;
                    if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) == 0 && samples) {
                        left = samples[frame * 2];
                        right = samples[frame * 2 + 1];
                    }
                    if (fifoCount == kCaptureFifoFrames) {
                        fifoRead = (fifoRead + 1) % kCaptureFifoFrames;
                        --fifoCount;
                        host->capture_overruns.fetch_add(1, std::memory_order_relaxed);
                    }
                    fifoLeft[fifoWrite] = left;
                    fifoRight[fifoWrite] = right;
                    fifoWrite = (fifoWrite + 1) % kCaptureFifoFrames;
                    ++fifoCount;
                }
                host->captured_frames.fetch_add(frames, std::memory_order_relaxed);
                host->capture_fifo_frames.store(static_cast<uint32_t>(fifoCount), std::memory_order_relaxed);
                hr = captureClient->ReleaseBuffer(frames);
                if (FAILED(hr)) {
                    setHostError(host, hr);
                    running = false;
                    break;
                }
            }
        }

        if (running && wait == WAIT_OBJECT_0 + 2) {
            UINT32 padding = 0;
            hr = renderAudio->GetCurrentPadding(&padding);
            if (FAILED(hr) || padding > renderBufferFrames) {
                setHostError(host, FAILED(hr) ? hr : E_UNEXPECTED);
                break;
            }

            const UINT32 frames = renderBufferFrames - padding;
            if (frames == 0) continue;

            BYTE* outputBytes = nullptr;
            hr = renderClient->GetBuffer(frames, &outputBytes);
            if (FAILED(hr)) {
                setHostError(host, hr);
                break;
            }

            for (uint32_t channel = 0; channel < kMixerChannels - 1; ++channel) {
                std::fill_n(inputLeft[channel].data(), frames, 0.0F);
                std::fill_n(inputRight[channel].data(), frames, 0.0F);
            }

            // Positive error means capture is arriving faster than render is
            // consuming. The PI controller adjusts the fractional read step by
            // at most +/-1000 ppm; linear interpolation performs the correction.
            const double fifoError = static_cast<double>(fifoCount) -
                static_cast<double>(targetFifoFrames);
            driftIntegral = std::clamp(driftIntegral + fifoError * 1.0e-9, -0.0005, 0.0005);
            const double driftCorrection = std::clamp(
                fifoError * 1.0e-6 + driftIntegral, -0.001, 0.001);
            const double readStep = 1.0 + driftCorrection;
            host->capture_drift_ppm.store(
                static_cast<int32_t>(std::lround(driftCorrection * 1000000.0)),
                std::memory_order_relaxed);

            uint64_t missingFrames = 0;
            for (UINT32 frame = 0; frame < frames; ++frame) {
                if (fifoCount == 0) {
                    inputLeft[kMixerChannels - 1][frame] = 0.0F;
                    inputRight[kMixerChannels - 1][frame] = 0.0F;
                    fifoReadPhase = 0.0;
                    ++missingFrames;
                    continue;
                }

                const size_t nextIndex = (fifoRead + 1) % kCaptureFifoFrames;
                const float sample0Left = fifoLeft[fifoRead];
                const float sample0Right = fifoRight[fifoRead];
                const float sample1Left = fifoCount > 1 ? fifoLeft[nextIndex] : sample0Left;
                const float sample1Right = fifoCount > 1 ? fifoRight[nextIndex] : sample0Right;
                const float fraction = static_cast<float>(fifoReadPhase);
                inputLeft[kMixerChannels - 1][frame] =
                    sample0Left + (sample1Left - sample0Left) * fraction;
                inputRight[kMixerChannels - 1][frame] =
                    sample0Right + (sample1Right - sample0Right) * fraction;

                fifoReadPhase += readStep;
                const size_t framesToConsume = static_cast<size_t>(fifoReadPhase);
                if (framesToConsume != 0) {
                    const size_t consumed = std::min(framesToConsume, fifoCount);
                    fifoRead = (fifoRead + consumed) % kCaptureFifoFrames;
                    fifoCount -= consumed;
                    fifoReadPhase -= static_cast<double>(consumed);
                }
            }
            host->capture_fifo_frames.store(static_cast<uint32_t>(fifoCount), std::memory_order_relaxed);
            if (missingFrames != 0)
                host->render_underruns.fetch_add(missingFrames, std::memory_order_relaxed);

            const int32_t processed = mp_engine_process(host->engine,
                inputLeftPointers.data(), inputRightPointers.data(), kMixerChannels,
                mixLeft.data(), mixRight.data(), headphonesLeft.data(), headphonesRight.data(),
                frames);
            if (processed != 1) {
                std::fill_n(headphonesLeft.data(), frames, 0.0F);
                std::fill_n(headphonesRight.data(), frames, 0.0F);
            }

            // The requested WASAPI client format is interleaved stereo float32.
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
        }
    }

    if (renderStarted) renderAudio->Stop();
    if (captureStarted) captureAudio->Stop();

    if (host->state.load(std::memory_order_acquire) != 3)
        host->state.store(2, std::memory_order_release);
}
} // namespace
#endif

extern "C" {

MP_AudioHost* MP_CALL mp_audio_host_start(
    MP_Engine* engine,
    const wchar_t* capture_device_id,
    const wchar_t* render_device_id) {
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
        host->worker = std::thread([host, captureId, renderId]() mutable {
            try {
                runAudioHost(host, std::move(captureId), std::move(renderId));
            } catch (const std::bad_alloc&) {
                setHostError(host, E_OUTOFMEMORY);
            } catch (...) {
                setHostError(host, E_FAIL);
            }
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
    return nullptr;
#endif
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
    status->captured_frames = host->captured_frames.load(std::memory_order_relaxed);
    status->rendered_frames = host->rendered_frames.load(std::memory_order_relaxed);
    status->capture_overruns = host->capture_overruns.load(std::memory_order_relaxed);
    status->render_underruns = host->render_underruns.load(std::memory_order_relaxed);
}

} // extern "C"
