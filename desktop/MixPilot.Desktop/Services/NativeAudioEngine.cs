using System.Runtime.InteropServices;
using MixPilot.Desktop.Models;

namespace MixPilot.Desktop.Services;

public readonly record struct AudioHostSnapshot(
    int State,
    int LastError,
    uint SampleRate,
    uint CaptureBufferFrames,
    uint RenderBufferFrames,
    uint CaptureFifoFrames,
    int DriftCorrectionPpm,
    uint LoopbackActiveMask,
    uint MixBusFifoFrames,
    ulong MixBusDroppedFrames,
    ulong CapturedFrames,
    ulong RenderedFrames,
    ulong CaptureOverruns,
    ulong RenderUnderruns,
    int LoopbackErrorGame,
    int LoopbackErrorChat,
    int LoopbackErrorMedia,
    int LoopbackErrorAux1,
    int LoopbackErrorAux2)
{
    public bool IsRunning => State == 1;
    public string StateText => State switch
    {
        0 => "Starting",
        1 => "Running",
        2 => "Stopped",
        3 => $"Error (0x{unchecked((uint)LastError):X8})",
        4 => $"Reconnecting after device loss (0x{unchecked((uint)LastError):X8})",
        _ => "Unavailable"
    };
}

public readonly record struct AudioMeterSnapshot(double Input, double Output, double Mix, double Headphones);

public sealed class NativeAudioEngine : IDisposable
{
    private IntPtr _handle;
    private IntPtr _audioHost;

    public bool IsLoaded => _handle != IntPtr.Zero;
    public bool IsAudioHostActive => GetAudioHostStatus().IsRunning;
    public string Status => !IsLoaded ? "DSP library unavailable" :
        _audioHost == IntPtr.Zero ? "DSP ready · physical WASAPI host stopped" :
        GetAudioHostStatus().StateText + " · physical MIC → HEADPHONES";

    public NativeAudioEngine(MixerState state)
    {
        try
        {
            ValidateNativeAudioStatusLayout();
            _handle = Native.mp_engine_create(checked((uint)state.Channels.Count), 48000);
            if (_handle != IntPtr.Zero) Sync(state);
        }
        catch (TypeLoadException ex) { AppLog.Error("Native audio ABI mismatch", ex); }
        catch (DllNotFoundException ex) { AppLog.Error("Native DSP DLL not found", ex); }
        catch (BadImageFormatException ex) { AppLog.Error("Native DSP DLL architecture mismatch", ex); }
        catch (EntryPointNotFoundException ex) { AppLog.Error("Native DSP API mismatch", ex); }
    }

    private static void ValidateNativeAudioStatusLayout()
    {
        var size = Marshal.SizeOf<Native.AudioHostStatusNative>();
        if (size != 104 ||
            Marshal.OffsetOf<Native.AudioHostStatusNative>(nameof(Native.AudioHostStatusNative.LoopbackErrorGame)).ToInt32() != 80 ||
            Marshal.OffsetOf<Native.AudioHostStatusNative>(nameof(Native.AudioHostStatusNative.LoopbackErrorChat)).ToInt32() != 84 ||
            Marshal.OffsetOf<Native.AudioHostStatusNative>(nameof(Native.AudioHostStatusNative.LoopbackErrorMedia)).ToInt32() != 88 ||
            Marshal.OffsetOf<Native.AudioHostStatusNative>(nameof(Native.AudioHostStatusNative.LoopbackErrorAux1)).ToInt32() != 92 ||
            Marshal.OffsetOf<Native.AudioHostStatusNative>(nameof(Native.AudioHostStatusNative.LoopbackErrorAux2)).ToInt32() != 96)
        {
            throw new TypeLoadException(
                $"MixPilot native audio status ABI mismatch (managed size {size}, expected 104 bytes).");
        }
    }

    public void Sync(MixerState state)
    {
        if (_handle == IntPtr.Zero) return;
        for (var i = 0; i < state.Channels.Count; i++)
        {
            var c = state.Channels[i];
            var p = new Native.ChannelParams
            {
                MixSend = (float)c.Mix,
                HeadphonesSend = (float)c.Headphones,
                InputGainDb = (float)c.InputGainDb,
                Pan = (float)c.Pan,
                Enabled = c.Enabled ? 1 : 0,
                Muted = c.Mute ? 1 : 0,
                Solo = c.Solo ? 1 : 0,
                GateEnabled = c.GateEnabled ? 1 : 0,
                GateThresholdDb = (float)c.GateThresholdDb,
                EqEnabled = c.EqEnabled ? 1 : 0,
                EqLowDb = (float)c.EqLowDb,
                EqMidDb = (float)c.EqMidDb,
                EqHighDb = (float)c.EqHighDb,
                CompressorEnabled = c.CompressorEnabled ? 1 : 0,
                CompressorThresholdDb = (float)c.CompressorThresholdDb,
                CompressorRatio = (float)c.CompressorRatio,
                LimiterEnabled = c.LimiterEnabled ? 1 : 0,
                LimiterCeilingDb = (float)c.LimiterCeilingDb
            };
            Native.mp_engine_set_channel(_handle, (uint)i, ref p);
        }
        var master = new Native.MasterParams
        {
            Mix = (float)state.Masters.Mix,
            Headphones = (float)state.Masters.Headphones,
            MixMuted = state.Masters.MixMute ? 1 : 0,
            HeadphonesMuted = state.Masters.HeadphonesMute ? 1 : 0
        };
        Native.mp_engine_set_masters(_handle, ref master);
    }

    public void StartPhysicalAudio(
        string? captureDeviceId,
        string? renderDeviceId,
        IReadOnlyList<string?>? loopbackDeviceIds = null)
    {
        if (_handle == IntPtr.Zero)
            throw new InvalidOperationException("The native DSP engine is not loaded.");

        string? DeviceAt(int index) =>
            loopbackDeviceIds is not null && index < loopbackDeviceIds.Count
                ? loopbackDeviceIds[index]
                : null;

        StopPhysicalAudio();
        _audioHost = Native.mp_audio_host_start_full(
            _handle, captureDeviceId, renderDeviceId,
            DeviceAt(0), DeviceAt(1), DeviceAt(2), DeviceAt(3), DeviceAt(4));
        if (_audioHost == IntPtr.Zero)
            throw new InvalidOperationException("The WASAPI host could not be created.");
    }

    public void StopPhysicalAudio()
    {
        if (_audioHost == IntPtr.Zero) return;
        Native.mp_audio_host_stop(_audioHost);
        _audioHost = IntPtr.Zero;
    }

    public uint ReadMixBus(float[] left, float[] right)
    {
        ArgumentNullException.ThrowIfNull(left);
        ArgumentNullException.ThrowIfNull(right);
        if (left.Length != right.Length)
            throw new ArgumentException("Left and right MIX buffers must have identical lengths.");
        if (_audioHost == IntPtr.Zero || left.Length == 0)
            return 0;
        return Native.mp_audio_host_read_mix(_audioHost, left, right, checked((uint)left.Length));
    }

    public AudioHostSnapshot GetAudioHostStatus()
    {
        if (_audioHost == IntPtr.Zero)
            return new AudioHostSnapshot(2, 0, 48000, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
            0, 0, 0, 0, 0);

        Native.mp_audio_host_get_status(_audioHost, out var s);
        return new AudioHostSnapshot(s.State, s.LastError, s.SampleRate,
            s.CaptureBufferFrames, s.RenderBufferFrames, s.CaptureFifoFrames,
            s.DriftCorrectionPpm, s.LoopbackActiveMask, s.MixBusFifoFrames,
            s.MixBusDroppedFrames, s.CapturedFrames, s.RenderedFrames,
            s.CaptureOverruns, s.RenderUnderruns,
            s.LoopbackErrorGame, s.LoopbackErrorChat, s.LoopbackErrorMedia,
            s.LoopbackErrorAux1, s.LoopbackErrorAux2);
    }

    public AudioMeterSnapshot GetMeters(uint channel)
    {
        if (_handle == IntPtr.Zero)
            return default;

        Native.mp_engine_get_meters(_handle, channel, out var m);
        return new AudioMeterSnapshot(
            ToMeterScale(m.InputPeak),
            ToMeterScale(m.OutputPeak),
            ToMeterScale(m.MixPeak),
            ToMeterScale(m.HeadphonesPeak));
    }

    private static double ToMeterScale(float peak)
    {
        if (!float.IsFinite(peak) || peak <= 0)
            return 0;

        // Show a useful -60 dBFS to 0 dBFS range. Peaks above full scale
        // remain at the top of the meter so overloads are visible.
        var db = 20.0 * Math.Log10(Math.Max(peak, 1.0e-6f));
        return Math.Clamp((db + 60.0) / 60.0, 0, 1);
    }

    public void Dispose()
    {
        StopPhysicalAudio();
        if (_handle != IntPtr.Zero)
        {
            Native.mp_engine_destroy(_handle);
            _handle = IntPtr.Zero;
        }
    }

    private static class Native
    {
        [StructLayout(LayoutKind.Sequential)]
        internal struct ChannelParams
        {
            public float MixSend, HeadphonesSend, InputGainDb, Pan;
            public int Enabled, Muted, Solo, GateEnabled;
            public float GateThresholdDb;
            public int EqEnabled;
            public float EqLowDb, EqMidDb, EqHighDb;
            public int CompressorEnabled;
            public float CompressorThresholdDb, CompressorRatio;
            public int LimiterEnabled;
            public float LimiterCeilingDb;
        }

        [StructLayout(LayoutKind.Sequential)]
        internal struct MasterParams
        {
            public float Mix, Headphones;
            public int MixMuted, HeadphonesMuted;
        }

        [StructLayout(LayoutKind.Sequential)]
        internal struct MeterValuesNative
        {
            public float InputPeak, OutputPeak, MixPeak, HeadphonesPeak;
        }

        [StructLayout(LayoutKind.Sequential)]
        internal struct AudioHostStatusNative
        {
            public int State, LastError;
            public uint SampleRate, CaptureBufferFrames, RenderBufferFrames, CaptureFifoFrames;
            public int DriftCorrectionPpm;
            public uint LoopbackActiveMask, MixBusFifoFrames;
            public ulong MixBusDroppedFrames;
            public ulong CapturedFrames, RenderedFrames, CaptureOverruns, RenderUnderruns;
            public int LoopbackErrorGame, LoopbackErrorChat, LoopbackErrorMedia,
                LoopbackErrorAux1, LoopbackErrorAux2;
        }

        [DllImport("MixPilotNative.dll", CallingConvention = CallingConvention.Cdecl)]
        internal static extern IntPtr mp_engine_create(uint channelCount, uint sampleRate);
        [DllImport("MixPilotNative.dll", CallingConvention = CallingConvention.Cdecl)]
        internal static extern void mp_engine_destroy(IntPtr engine);
        [DllImport("MixPilotNative.dll", CallingConvention = CallingConvention.Cdecl)]
        internal static extern int mp_engine_set_sample_rate(IntPtr engine, uint sampleRate);
        [DllImport("MixPilotNative.dll", CallingConvention = CallingConvention.Cdecl)]
        internal static extern int mp_engine_set_channel(IntPtr engine, uint channel, ref ChannelParams parameters);
        [DllImport("MixPilotNative.dll", CallingConvention = CallingConvention.Cdecl)]
        internal static extern void mp_engine_set_masters(IntPtr engine, ref MasterParams parameters);
        [DllImport("MixPilotNative.dll", CallingConvention = CallingConvention.Cdecl)]
        internal static extern void mp_engine_get_meters(IntPtr engine, uint channel, out MeterValuesNative meters);

        [DllImport("MixPilotNative.dll", CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Unicode)]
        internal static extern IntPtr mp_audio_host_start_full(
            IntPtr engine,
            [MarshalAs(UnmanagedType.LPWStr)] string? captureDeviceId,
            [MarshalAs(UnmanagedType.LPWStr)] string? renderDeviceId,
            [MarshalAs(UnmanagedType.LPWStr)] string? gameDeviceId,
            [MarshalAs(UnmanagedType.LPWStr)] string? chatDeviceId,
            [MarshalAs(UnmanagedType.LPWStr)] string? mediaDeviceId,
            [MarshalAs(UnmanagedType.LPWStr)] string? aux1DeviceId,
            [MarshalAs(UnmanagedType.LPWStr)] string? aux2DeviceId);
        [DllImport("MixPilotNative.dll", CallingConvention = CallingConvention.Cdecl)]
        internal static extern void mp_audio_host_stop(IntPtr audioHost);
        [DllImport("MixPilotNative.dll", CallingConvention = CallingConvention.Cdecl)]
        internal static extern uint mp_audio_host_read_mix(
            IntPtr audioHost, [Out] float[] left, [Out] float[] right, uint maxFrames);
        [DllImport("MixPilotNative.dll", CallingConvention = CallingConvention.Cdecl)]
        internal static extern void mp_audio_host_get_status(
            IntPtr audioHost, out AudioHostStatusNative status);
    }
}
