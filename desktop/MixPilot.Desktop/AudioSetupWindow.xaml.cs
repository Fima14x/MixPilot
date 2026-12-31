using System.Windows;
using System.Windows.Controls;
using System.Windows.Threading;
using MixPilot.Desktop.Models;
using MixPilot.Desktop.Services;

namespace MixPilot.Desktop;

public partial class AudioSetupWindow : Window
{
    private readonly MixerState _state;
    private readonly MixerStateStore _store;
    private readonly NativeAudioEngine _engine;
    private readonly MixBusTransport _mixBusTransport;
    private readonly DispatcherTimer _statusTimer;
    private int? _lastLoggedAudioError;

    public AudioSetupWindow(
        MixerState state, MixerStateStore store, NativeAudioEngine engine, MixBusTransport mixBusTransport)
    {
        InitializeComponent();
        _state = state;
        _store = store;
        _engine = engine;
        _mixBusTransport = mixBusTransport;

        _statusTimer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(500) };
        _statusTimer.Tick += (_, _) =>
        {
            try { RefreshStatus(); }
            catch (Exception ex)
            {
                AppLog.Error("Audio status poll", ex);
                StatusText.Text = $"Audio status error: {ex.Message}";
            }
        };
        Closed += (_, _) => _statusTimer.Stop();

        RefreshDevices();
        RefreshStatus();
        _statusTimer.Start();
    }

    private void RefreshDevices_Click(object sender, RoutedEventArgs e) => RefreshDevices();

    private void RefreshDevices()
    {
        try
        {
            var allCaptureDevices = WindowsAudioDevices.Enumerate(AudioDeviceFlow.Capture)
                .Where(x => x.IsActive).ToList();
            // The virtual MIX capture endpoint is an output for OBS/Discord,
            // not a physical input to the WASAPI mixer. Never allow feedback
            // by offering it in the physical microphone selector.
            var physicalCaptureDevices = allCaptureDevices
                .Where(x => !x.Name.StartsWith("MixPilot ", StringComparison.OrdinalIgnoreCase))
                .ToList();
            var mixCapturePresent = allCaptureDevices.Any(x =>
                string.Equals(x.Name, "MixPilot MIX", StringComparison.OrdinalIgnoreCase));
            var allRenderDevices = WindowsAudioDevices.Enumerate(AudioDeviceFlow.Render)
                .Where(x => x.IsActive).ToList();
            var physicalRenderDevices = allRenderDevices
                .Where(x => !x.Name.StartsWith("MixPilot ", StringComparison.OrdinalIgnoreCase))
                .ToList();

            CaptureDeviceBox.ItemsSource = physicalCaptureDevices;
            RenderDeviceBox.ItemsSource = physicalRenderDevices;
            CaptureDeviceBox.SelectedItem = Pick(physicalCaptureDevices, _state.CaptureDeviceId);
            RenderDeviceBox.SelectedItem = Pick(physicalRenderDevices, _state.RenderDeviceId);

            // Match endpoints created by the MixPilot virtual driver by their
            // stable friendly names, retaining saved IDs when the driver is absent.
            foreach (var channel in _state.Channels.Take(5))
            {
                var expectedName = $"MixPilot {channel.Name}";
                var endpoint = allRenderDevices.FirstOrDefault(x =>
                    string.Equals(x.Name, expectedName, StringComparison.OrdinalIgnoreCase));
                if (endpoint is not null &&
                    !string.Equals(channel.AudioDeviceId, endpoint.Id, StringComparison.OrdinalIgnoreCase))
                    _store.UpdateChannelAudioDevice(channel.Id, endpoint.Id);
            }

            if (physicalCaptureDevices.Count == 0 || physicalRenderDevices.Count == 0)
                StatusText.Text = "Windows did not report an active physical microphone or playback endpoint. Connect/enable the device and refresh.";
            else
                StatusText.Text = $"Physical MIC {physicalCaptureDevices.Count} · physical playback {physicalRenderDevices.Count} · virtual playback {allRenderDevices.Count - physicalRenderDevices.Count} · MixPilot MIX capture {(mixCapturePresent ? "present" : "not installed")}.";

        }
        catch (Exception ex)
        {
            AppLog.Error("Audio device enumeration", ex);
            StatusText.Text = $"Device enumeration failed: {ex.Message}";
        }
    }

    private static AudioEndpoint? Pick(IReadOnlyList<AudioEndpoint> devices, string? savedId) =>
        devices.FirstOrDefault(x => !string.IsNullOrWhiteSpace(savedId) &&
                                    string.Equals(x.Id, savedId, StringComparison.OrdinalIgnoreCase))
        ?? devices.FirstOrDefault(x => x.IsDefault)
        ?? devices.FirstOrDefault();

    private void Start_Click(object sender, RoutedEventArgs e)
    {
        if (CaptureDeviceBox.SelectedItem is not AudioEndpoint capture ||
            RenderDeviceBox.SelectedItem is not AudioEndpoint render)
        {
            StatusText.Text = "Select an active physical microphone and playback device first.";
            return;
        }

        try
        {
            _store.UpdateAudioDevices(capture.Id, render.Id);
            var loopbackIds = _state.Channels.Take(5)
                .Select(channel => string.IsNullOrWhiteSpace(channel.AudioDeviceId)
                    ? null
                    : channel.AudioDeviceId)
                .ToArray();
            // The transport reads the native host handle; stop it before replacing that host.
            _mixBusTransport.Stop();
            _engine.StartPhysicalAudio(capture.Id, render.Id, loopbackIds);
            _mixBusTransport.Start();
            StatusText.Text = "WASAPI host is starting…";
            RefreshStatus();
        }
        catch (Exception ex)
        {
            AppLog.Error("Start WASAPI audio host", ex);
            StatusText.Text = $"Could not start audio: {ex.Message}";
        }
    }

    private void Stop_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            _mixBusTransport.Stop();
            _engine.StopPhysicalAudio();
            StatusText.Text = "Physical audio host stopped.";
            RefreshStatus();
        }
        catch (Exception ex)
        {
            AppLog.Error("Stop WASAPI audio host", ex);
            StatusText.Text = $"Could not stop audio cleanly: {ex.Message}";
        }
    }

    private void RefreshStatus()
    {
        if (!_engine.IsLoaded)
        {
            StartButton.IsEnabled = false;
            StopButton.IsEnabled = false;
            StatusText.Text = "Native DSP library is unavailable. Build/package MixPilotNative.dll before starting audio.";
            DiagnosticsText.Text = "No physical audio host is available.";
            return;
        }

        var status = _engine.GetAudioHostStatus();
        // An errored worker has already stopped. Allow Start to replace its failed handle
        // with a fresh host instead of forcing the user through a separate Stop click.
        var hostActive = status.State is 0 or 1 or 4;
        StartButton.IsEnabled = !hostActive;
        StopButton.IsEnabled = hostActive;

        // Keep the same failure deduplicated across the reconnecting/starting
        // transitions. Clear it only after a stable running or stopped state.
        if (status.State is 1 or 2)
            _lastLoggedAudioError = null;

        if (status.State == 0)
        {
            StatusText.Text = "WASAPI host is starting and opening the selected devices…";
        }
        else if (status.State == 1)
        {
            StatusText.Text = $"Running · {status.SampleRate} Hz · capture buffer {status.CaptureBufferFrames} frames · render buffer {status.RenderBufferFrames} frames.";
            var activeLoopbacks = System.Numerics.BitOperations.PopCount(status.LoopbackActiveMask);
            var routeSummary = string.Join(" · ", _state.Channels.Take(5).Select((channel, index) =>
            {
                var active = (status.LoopbackActiveMask & (1u << index)) != 0;
                var configured = !string.IsNullOrWhiteSpace(channel.AudioDeviceId);
                var routeState = active ? "ACTIVE" : configured ? "INACTIVE" : "NOT FOUND";
                return $"{channel.Name}: {routeState}";
            }));
            var micState = string.IsNullOrWhiteSpace(_state.CaptureDeviceId)
                ? "MIC: NOT CONFIGURED"
                : "MIC: CONNECTED";
            DiagnosticsText.Text = $"Sources {activeLoopbacks}/5 · captured {status.CapturedFrames:N0} frames · rendered {status.RenderedFrames:N0} frames · input FIFO {status.CaptureFifoFrames:N0} frames · clock correction {status.DriftCorrectionPpm:+0;-0;0} ppm · MIX FIFO {status.MixBusFifoFrames:N0} frames · FIFO drops {status.MixBusDroppedFrames:N0} · driver: {_mixBusTransport.Status} · input overruns {status.CaptureOverruns:N0} · input underruns {status.RenderUnderruns:N0}.{Environment.NewLine}{micState} · {routeSummary}.";
        }
        else if (status.State == 4)
        {
            if (_lastLoggedAudioError != status.LastError)
            {
                _lastLoggedAudioError = status.LastError;
                AppLog.Error("WASAPI host", $"The selected audio endpoint was invalidated (HRESULT 0x{unchecked((uint)status.LastError):X8}); automatic reopen is in progress.");
            }
            StatusText.Text = $"Audio device unavailable (0x{unchecked((uint)status.LastError):X8}). MixPilot is retrying the selected devices automatically; press STOP to cancel.";
            DiagnosticsText.Text = "The selected endpoint IDs are retained. The retry interval increases up to five seconds; MixPilot will not silently change your device routing.";
        }
        else if (status.State == 3)
        {
            if (_lastLoggedAudioError != status.LastError)
            {
                _lastLoggedAudioError = status.LastError;
                AppLog.Error("WASAPI host", $"The audio worker stopped with HRESULT 0x{unchecked((uint)status.LastError):X8}.");
            }
            StatusText.Text = $"WASAPI failed: HRESULT 0x{unchecked((uint)status.LastError):X8}. Press Start to retry.";
            DiagnosticsText.Text = "The selected endpoint could not be opened.";
        }
        else
        {
            StatusText.Text = "Physical audio host stopped.";
            DiagnosticsText.Text = "No audio frames processed.";
        }
    }
}
