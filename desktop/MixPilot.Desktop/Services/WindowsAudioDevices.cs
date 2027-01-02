using System.ComponentModel;
using System.Runtime.InteropServices;

namespace MixPilot.Desktop.Services;

public enum AudioDeviceFlow : uint
{
    Render = 0,
    Capture = 1
}

public sealed record AudioEndpoint(
    string Id,
    string Name,
    AudioDeviceFlow Flow,
    uint State,
    bool IsDefault)
{
    public bool IsActive => (State & 0x1u) != 0;
    public string StateLabel => IsActive ? "Active" :
        (State & 0x2u) != 0 ? "Disabled" :
        (State & 0x8u) != 0 ? "Unplugged" :
        (State & 0x4u) != 0 ? "Not present" : "Unavailable";
}

/// <summary>
/// Reads the current Windows Core Audio endpoint catalog through MixPilotNative.
/// This class only enumerates devices; it does not open streams or route audio.
/// </summary>
public static class WindowsAudioDevices
{
    public static IReadOnlyList<AudioEndpoint> Enumerate(AudioDeviceFlow flow)
    {
        if (!OperatingSystem.IsWindows())
            throw new PlatformNotSupportedException("Windows Core Audio is only available on Windows.");

        var list = Native.mp_audio_device_list_create((uint)flow);
        if (list == IntPtr.Zero)
            throw new InvalidOperationException("MixPilotNative could not create an audio device snapshot.");

        try
        {
            var error = Native.mp_audio_device_list_error(list);
            if (error < 0)
                Marshal.ThrowExceptionForHR(error);

            var count = Native.mp_audio_device_list_count(list);
            var devices = new List<AudioEndpoint>(checked((int)count));
            for (uint i = 0; i < count; i++)
            {
                if (Native.mp_audio_device_list_get(list, i, out var item) == 0)
                    continue;

                devices.Add(new AudioEndpoint(
                    item.Id ?? string.Empty,
                    item.Name ?? string.Empty,
                    (AudioDeviceFlow)item.Flow,
                    item.State,
                    item.IsDefault != 0));
            }
            return devices;
        }
        finally
        {
            Native.mp_audio_device_list_destroy(list);
        }
    }

    private static class Native
    {
        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
        internal struct AudioDeviceInfo
        {
            public uint Flow;
            public uint State;
            public int IsDefault;

            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
            public string Id;

            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
            public string Name;
        }

        [DllImport("MixPilotNative.dll", CallingConvention = CallingConvention.Cdecl)]
        internal static extern IntPtr mp_audio_device_list_create(uint flow);

        [DllImport("MixPilotNative.dll", CallingConvention = CallingConvention.Cdecl)]
        internal static extern uint mp_audio_device_list_count(IntPtr list);

        [DllImport("MixPilotNative.dll", CallingConvention = CallingConvention.Cdecl)]
        internal static extern int mp_audio_device_list_get(
            IntPtr list, uint index, out AudioDeviceInfo device);

        [DllImport("MixPilotNative.dll", CallingConvention = CallingConvention.Cdecl)]
        internal static extern int mp_audio_device_list_error(IntPtr list);

        [DllImport("MixPilotNative.dll", CallingConvention = CallingConvention.Cdecl)]
        internal static extern void mp_audio_device_list_destroy(IntPtr list);
    }
}
