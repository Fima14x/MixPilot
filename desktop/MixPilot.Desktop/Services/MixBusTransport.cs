using System.Buffers.Binary;
using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;

namespace MixPilot.Desktop.Services;

/// <summary>
/// Sends the native MIX BUS FIFO to the ACX driver's MIX capture endpoint.
/// All driver I/O runs on this worker, never on a WASAPI callback or the WPF UI.
/// </summary>
public sealed class MixBusTransport : IDisposable
{
    private const uint IoctlWriteMix = 0x22A000; // CTL_CODE(FILE_DEVICE_UNKNOWN, 0x800, METHOD_BUFFERED, FILE_WRITE_DATA)
    private const uint DigcfPresent = 0x2;
    private const uint DigcfDeviceInterface = 0x10;
    private const uint GenericWrite = 0x40000000;
    private const uint ShareReadWrite = 0x3;
    private const uint OpenExisting = 3;
    private const uint FileAttributeNormal = 0x80;
    private const int MaxPacketFrames = 512;

    private static readonly Guid InterfaceGuid =
        new("2efd91d0-b0f4-4b68-a7ea-c6f6c8f6a502");

    private readonly NativeAudioEngine _engine;
    private readonly ManualResetEvent _stopEvent = new(false);
    private readonly object _gate = new();
    private Thread? _worker;
    private string _status = "MIX transport stopped";
    private long _rejectedFrames;
    private bool _disposed;

    public MixBusTransport(NativeAudioEngine engine)
    {
        _engine = engine ?? throw new ArgumentNullException(nameof(engine));
    }

    public string Status
    {
        get { lock (_gate) return _status; }
    }

    public void Start()
    {
        lock (_gate)
        {
            ObjectDisposedException.ThrowIf(_disposed, this);
            if (_worker is { IsAlive: true })
                return;

            _stopEvent.Reset();
            _worker = new Thread(WorkerMain)
            {
                IsBackground = true,
                Name = "MixPilot MIX driver transport",
                Priority = ThreadPriority.AboveNormal
            };
            _worker.Start();
        }
    }

    public void Stop()
    {
        Thread? worker;
        lock (_gate)
        {
            worker = _worker;
            if (worker is null)
                return;
            _stopEvent.Set();
        }

        if (worker != Thread.CurrentThread)
            worker.Join();

        lock (_gate)
        {
            if (ReferenceEquals(_worker, worker))
                _worker = null;
            _status = "MIX transport stopped";
        }
    }

    private void WorkerMain()
    {
        var left = new float[MaxPacketFrames];
        var right = new float[MaxPacketFrames];
        var packet = new byte[8 + MaxPacketFrames * 4];

        var finalStatus = "MIX transport stopped";
        try
        {
            while (!_stopEvent.WaitOne(0))
            {
                using var driver = OpenTransportDevice();
                if (driver is null || driver.IsInvalid)
                {
                    SetStatus("MIX driver not detected; physical audio is unaffected");
                    if (_stopEvent.WaitOne(1000))
                        break;
                    continue;
                }

                SetStatus("MIX driver connected; waiting for audio");
                while (!_stopEvent.WaitOne(0))
                {
                    if (!_engine.GetAudioHostStatus().IsRunning)
                    {
                        if (_stopEvent.WaitOne(20))
                            break;
                        continue;
                    }

                    var frames = checked((int)_engine.ReadMixBus(left, right));
                    if (frames == 0)
                    {
                        if (_stopEvent.WaitOne(2))
                            break;
                        continue;
                    }

                    BinaryPrimitives.WriteUInt32LittleEndian(packet.AsSpan(0, 4), 1);
                    BinaryPrimitives.WriteUInt32LittleEndian(packet.AsSpan(4, 4), (uint)frames);
                    for (var frame = 0; frame < frames; frame++)
                    {
                        var offset = 8 + frame * 4;
                        BinaryPrimitives.WriteInt16LittleEndian(packet.AsSpan(offset, 2), ToPcm16(left[frame]));
                        BinaryPrimitives.WriteInt16LittleEndian(packet.AsSpan(offset + 2, 2), ToPcm16(right[frame]));
                    }

                    if (!Native.DeviceIoControl(
                        driver, IoctlWriteMix, packet, (uint)(8 + frames * 4),
                        out var accepted, sizeof(uint), out var returned, IntPtr.Zero))
                    {
                        var error = Marshal.GetLastWin32Error();
                        SetStatus($"MIX driver disconnected (Win32 {error}); reconnecting");
                        _stopEvent.WaitOne(250);
                        break;
                    }

                    if (returned < sizeof(uint) || accepted > frames)
                    {
                        SetStatus("MIX driver returned an invalid packet acknowledgement");
                        _stopEvent.WaitOne(250);
                        break;
                    }

                    if (accepted < frames)
                    {
                        var total = Interlocked.Add(ref _rejectedFrames, frames - accepted);
                        SetStatus($"MIX driver connected · {total:N0} frames rejected (capture idle or queue full)");
                    }
                    else if (Status.Contains("rejected", StringComparison.Ordinal))
                    {
                        SetStatus("MIX driver connected; capture endpoint active");
                    }
                }
            }
        }
        catch (Exception ex)
        {
            AppLog.Error("MIX transport worker", ex);
            finalStatus = $"MIX transport error: {ex.Message}";
        }
        finally
        {
            SetStatus(finalStatus);
        }
    }

    private static short ToPcm16(float sample)
    {
        if (!float.IsFinite(sample))
            sample = 0;
        if (sample >= 1.0F)
            return short.MaxValue;
        if (sample <= -1.0F)
            return short.MinValue;
        return (short)MathF.Round(sample * short.MaxValue);
    }

    private static SafeFileHandle? OpenTransportDevice()
    {
        var interfaceGuid = InterfaceGuid;
        var infoSet = Native.SetupDiGetClassDevs(
            ref interfaceGuid, IntPtr.Zero, IntPtr.Zero,
            DigcfPresent | DigcfDeviceInterface);
        if (infoSet == new IntPtr(-1))
            return null;

        try
        {
            for (uint index = 0; ; index++)
            {
                var currentGuid = InterfaceGuid;
                var interfaceData = new Native.DeviceInterfaceData
                {
                    Size = checked((uint)Marshal.SizeOf<Native.DeviceInterfaceData>())
                };

                if (!Native.SetupDiEnumDeviceInterfaces(
                    infoSet, IntPtr.Zero, ref currentGuid, index, ref interfaceData))
                    break;

                _ = Native.SetupDiGetDeviceInterfaceDetail(
                    infoSet, ref interfaceData, IntPtr.Zero, 0, out var requiredSize, IntPtr.Zero);
                if (requiredSize < 6)
                    continue;

                var detailBuffer = Marshal.AllocHGlobal(checked((int)requiredSize));
                try
                {
                    Marshal.WriteInt32(detailBuffer, IntPtr.Size == 8 ? 8 : 6);
                    if (!Native.SetupDiGetDeviceInterfaceDetail(
                        infoSet, ref interfaceData, detailBuffer, requiredSize,
                        out _, IntPtr.Zero))
                        continue;

                    // SP_DEVICE_INTERFACE_DETAIL_DATA_W keeps DevicePath at offset 4 on x64.
                    var path = Marshal.PtrToStringUni(IntPtr.Add(detailBuffer, 4));
                    if (string.IsNullOrWhiteSpace(path))
                        continue;

                    var handle = Native.CreateFile(
                        path, GenericWrite, ShareReadWrite, IntPtr.Zero,
                        OpenExisting, FileAttributeNormal, IntPtr.Zero);
                    if (!handle.IsInvalid)
                        return handle;
                    handle.Dispose();
                }
                finally
                {
                    Marshal.FreeHGlobal(detailBuffer);
                }
            }

            return null;
        }
        finally
        {
            _ = Native.SetupDiDestroyDeviceInfoList(infoSet);
        }
    }

    private void SetStatus(string value)
    {
        lock (_gate)
            _status = value;
    }

    public void Dispose()
    {
        lock (_gate)
        {
            if (_disposed)
                return;
            _disposed = true;
        }

        Stop();
        _stopEvent.Dispose();
    }

    private static class Native
    {
        [StructLayout(LayoutKind.Sequential)]
        internal struct DeviceInterfaceData
        {
            public uint Size;
            public Guid InterfaceClassGuid;
            public uint Flags;
            public UIntPtr Reserved;
        }

        [DllImport("setupapi.dll", EntryPoint = "SetupDiGetClassDevsW", SetLastError = true)]
        internal static extern IntPtr SetupDiGetClassDevs(
            ref Guid classGuid, IntPtr enumerator, IntPtr hwndParent, uint flags);

        [DllImport("setupapi.dll", EntryPoint = "SetupDiEnumDeviceInterfaces", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool SetupDiEnumDeviceInterfaces(
            IntPtr deviceInfoSet, IntPtr deviceInfoData, ref Guid interfaceClassGuid,
            uint memberIndex, ref DeviceInterfaceData deviceInterfaceData);

        [DllImport("setupapi.dll", EntryPoint = "SetupDiGetDeviceInterfaceDetailW", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool SetupDiGetDeviceInterfaceDetail(
            IntPtr deviceInfoSet, ref DeviceInterfaceData deviceInterfaceData,
            IntPtr detailData, uint detailDataSize, out uint requiredSize, IntPtr deviceInfoData);

        [DllImport("setupapi.dll", EntryPoint = "SetupDiDestroyDeviceInfoList", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool SetupDiDestroyDeviceInfoList(IntPtr deviceInfoSet);

        [DllImport("kernel32.dll", EntryPoint = "CreateFileW", CharSet = CharSet.Unicode, SetLastError = true)]
        internal static extern SafeFileHandle CreateFile(
            string fileName, uint desiredAccess, uint shareMode, IntPtr securityAttributes,
            uint creationDisposition, uint flagsAndAttributes, IntPtr templateFile);

        [DllImport("kernel32.dll", EntryPoint = "DeviceIoControl", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool DeviceIoControl(
            SafeFileHandle device, uint controlCode,
            [In] byte[] inputBuffer, uint inputBufferSize,
            out uint outputValue, uint outputBufferSize,
            out uint bytesReturned, IntPtr overlapped);
    }
}
