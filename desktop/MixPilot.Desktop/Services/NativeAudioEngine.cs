using System.Runtime.InteropServices;
using MixPilot.Desktop.Models;

namespace MixPilot.Desktop.Services;

public sealed class NativeAudioEngine : IDisposable
{
    private IntPtr _handle;
    public bool IsLoaded => _handle != IntPtr.Zero;
    public string Status => IsLoaded ? "DSP core loaded · WASAPI adapter not connected" : "DSP library not built yet";

    public NativeAudioEngine(MixerState state)
    {
        try
        {
            _handle = Native.mp_engine_create(checked((uint)state.Channels.Count), 48000);
            if (_handle != IntPtr.Zero) Sync(state);
        }
        catch (DllNotFoundException) { }
        catch (BadImageFormatException) { }
        catch (EntryPointNotFoundException) { }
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

    public void Dispose()
    {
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
    }
}
