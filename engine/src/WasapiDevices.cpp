#include "MixPilotNative.h"

#include <algorithm>
#include <cstddef>
#include <cwchar>
#include <iterator>
#include <new>
#include <string>
#include <vector>

#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <propsys.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;
#endif

struct MP_AudioDeviceList {
    uint32_t flow{0};
    int32_t error{0};
    std::vector<MP_AudioDeviceInfo> devices;
};

namespace {
#if defined(_WIN32)
class ComApartment final {
public:
    ComApartment() noexcept : result_(CoInitializeEx(nullptr, COINIT_MULTITHREADED)),
        initialized_(SUCCEEDED(result_)) {}
    ~ComApartment() { if (initialized_) CoUninitialize(); }
    HRESULT result() const noexcept { return result_; }
private:
    HRESULT result_;
    bool initialized_;
};

void copyWide(wchar_t* destination, size_t capacity, const std::wstring& source) noexcept {
    if (!destination || capacity == 0) return;
    const size_t count = std::min(capacity - 1, source.size());
    if (count != 0) std::wmemcpy(destination, source.data(), count);
    destination[count] = L'\\0';
}

std::wstring getDeviceName(IMMDevice* device) {
    ComPtr<IPropertyStore> properties;
    if (FAILED(device->OpenPropertyStore(STGM_READ, &properties))) return {};

    PROPVARIANT value;
    PropVariantInit(&value);
    std::wstring name;
    if (SUCCEEDED(properties->GetValue(PKEY_Device_FriendlyName, &value)) &&
        value.vt == VT_LPWSTR && value.pwszVal) {
        name.assign(value.pwszVal);
    }
    PropVariantClear(&value);
    return name;
}

HRESULT getDefaultId(IMMDeviceEnumerator* enumerator, EDataFlow flow, std::wstring& id) {
    ComPtr<IMMDevice> device;
    const HRESULT hr = enumerator->GetDefaultAudioEndpoint(flow, eConsole, &device);
    if (FAILED(hr)) return hr;

    LPWSTR rawId = nullptr;
    const HRESULT idHr = device->GetId(&rawId);
    if (SUCCEEDED(idHr) && rawId) {
        id.assign(rawId);
        CoTaskMemFree(rawId);
    }
    return idHr;
}
#endif
} // namespace

extern "C" {

MP_AudioDeviceList* MP_CALL mp_audio_device_list_create(uint32_t flow) {
    // EDataFlow values are part of the Windows Core Audio ABI: render=0, capture=1.
    if (flow > 1) return nullptr;

    auto* list = new (std::nothrow) MP_AudioDeviceList{};
    if (!list) return nullptr;
    list->flow = flow;

#if defined(_WIN32)
    try {
        ComApartment apartment;
        if (FAILED(apartment.result()) && apartment.result() != RPC_E_CHANGED_MODE) {
            list->error = static_cast<int32_t>(apartment.result());
            return list;
        }

        ComPtr<IMMDeviceEnumerator> enumerator;
        HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
            IID_PPV_ARGS(&enumerator));
        if (FAILED(hr)) {
            list->error = static_cast<int32_t>(hr);
            return list;
        }

        const EDataFlow dataFlow = flow == 0 ? eRender : eCapture;
        std::wstring defaultId;
        (void)getDefaultId(enumerator.Get(), dataFlow, defaultId);

        ComPtr<IMMDeviceCollection> collection;
        hr = enumerator->EnumAudioEndpoints(dataFlow, DEVICE_STATEMASK_ALL, &collection);
        if (FAILED(hr)) {
            list->error = static_cast<int32_t>(hr);
            return list;
        }

        UINT count = 0;
        hr = collection->GetCount(&count);
        if (FAILED(hr)) {
            list->error = static_cast<int32_t>(hr);
            return list;
        }

        list->devices.reserve(count);
        for (UINT index = 0; index < count; ++index) {
            ComPtr<IMMDevice> device;
            hr = collection->Item(index, &device);
            if (FAILED(hr)) continue;

            LPWSTR rawId = nullptr;
            hr = device->GetId(&rawId);
            if (FAILED(hr) || !rawId) continue;

            const std::wstring id(rawId);
            CoTaskMemFree(rawId);

            DWORD state = 0;
            if (FAILED(device->GetState(&state))) state = 0;

            std::wstring name = getDeviceName(device.Get());
            if (name.empty()) name = id;

            MP_AudioDeviceInfo info{};
            info.flow = flow;
            info.state = state;
            info.is_default = (!defaultId.empty() && id == defaultId) ? 1 : 0;
            copyWide(info.id, std::size(info.id), id);
            copyWide(info.name, std::size(info.name), name);
            list->devices.push_back(info);
        }
    }
    catch (const std::bad_alloc&) {
        list->devices.clear();
        list->error = static_cast<int32_t>(E_OUTOFMEMORY);
    }
    catch (...) {
        list->devices.clear();
        list->error = static_cast<int32_t>(E_FAIL);
    }
#else
    list->error = -1;
#endif
    return list;
}

uint32_t MP_CALL mp_audio_device_list_count(const MP_AudioDeviceList* list) {
    if (!list) return 0;
    return static_cast<uint32_t>(list->devices.size());
}

int32_t MP_CALL mp_audio_device_list_get(
    const MP_AudioDeviceList* list,
    uint32_t index,
    MP_AudioDeviceInfo* device) {
    if (!list || !device || index >= list->devices.size()) return 0;
    *device = list->devices[index];
    return 1;
}

int32_t MP_CALL mp_audio_device_list_error(const MP_AudioDeviceList* list) {
    return list ? list->error : -1;
}

void MP_CALL mp_audio_device_list_destroy(MP_AudioDeviceList* list) {
    delete list;
}

} // extern "C"
