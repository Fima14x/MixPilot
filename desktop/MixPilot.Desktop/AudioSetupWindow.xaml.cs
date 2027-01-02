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

    // This order is part of the native audio-host ABI: channels 0..4 feed
    // GAME/CHAT/MEDIA/AUX1/AUX2; channel 5 is the physical MIC.
    private static readonly (string ChannelId, string EndpointName)[] VirtualRenderRoutes =
    [
        ("game", "MixPilot GAME"),
        ("chat", "MixPilot CHAT"),
        ("media", "MixPilot MEDIA"),
        ("aux1", "MixPilot AUX 1"),
        ("aux2", "MixPilot AUX 2")
    ];

    private static readonly string[] ExpectedChannelOrder =
        ["game", "chat", "media", "aux1", "aux2", "mic"];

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

            // Match the five virtual endpoints by stable channel IDs rather than
            // relying on whatever order the WPF collection happens to have.
            foreach (var route in VirtualRenderRoutes)
            {
                var channel = FindChannel(route.ChannelId);
                if (channel is null)
                {
                    AppLog.Error("Audio routing", $"Mixer state is missing the {route.ChannelId} strip.");
                    continue;
                }

                var endpoint = allRenderDevices.FirstOrDefault(x =>
                    string.Equals(x.Name, route.EndpointName, StringComparison.OrdinalIgnoreCase));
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

    private ChannelState? FindChannel(string id) =>
        _state.Channels.FirstOrDefault(x =>
            string.Equals(x.Id, id, StringComparison.OrdinalIgnoreCase));

    private bool HasExpectedChannelOrder()
    {
        if (_state.Channels.Count != ExpectedChannelOrder.Length)
            return false;

        for (var index = 0; index < ExpectedChannelOrder.Length; index++)
        {
            if (!string.Equals(_state.Channels[index].Id, ExpectedChannelOrder[index],
                    StringComparison.OrdinalIgnoreCase))
                return false;
        }
        return true;
    }

    private string?[] GetVirtualRenderDeviceIds() =>
        VirtualRenderRoutes.Select(route => FindChannel(route.ChannelId)?.AudioDeviceId)
            .Select(id => string.IsNullOrWhiteSpace(id) ? null : id)
            .ToArray();

    private void Start_Click(object sender, RoutedEventArgs e)
    {
        if (CaptureDeviceBox.SelectedItem is not AudioEndpoint capture ||
            RenderDeviceBox.SelectedItem is not AudioEndpoint render)
        {
            StatusText.Text = "Select an active physical microphone and playback device first.";
            return;
        }

        if (!HasExpectedChannelOrder())
        {
            const string message = "The mixer channel order does not match the native audio routing contract. Audio was not started.";
            StatusText.Text = message;
            AppLog.Error("Audio routing", message);
            return;
        }

        try
        {
            _store.UpdateAudioDevices(capture.Id, render.Id);
            var loopbackIds = GetVirtualRenderDeviceIds();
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

    private static int GetLoopbackError(AudioHostSnapshot status, int index) => index switch
    {
        0 => status.LoopbackErrorGame,
        1 => status.LoopbackErrorChat,
        2 => status.LoopbackErrorMedia,
        3 => status.LoopbackErrorAux1,
        4 => status.LoopbackErrorAux2,
        _ => 0
    };

    private string BuildLoopbackSummary(AudioHostSnapshot status) =>
        string.Join(" · ", VirtualRenderRoutes.Select((route, index) =>
        {
            var channel = FindChannel(route.ChannelId);
            var active = (status.LoopbackActiveMask & (1u << index)) != 0;
            var configured = !string.IsNullOrWhiteSpace(channel?.AudioDeviceId);
            var error = GetLoopbackError(status, index);
            var routeState = active ? "ACTIVE" :
                !configured ? "NOT FOUND" :
                error != 0 ? $"ERROR 0x{unchecked((uint)error):X8}" : "INACTIVE";
            var displayName = route.EndpointName["MixPilot ".Length..];
            return $"{displayName}: {routeState}";
        }));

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
            var routeSummary = BuildLoopbackSummary(status);
            var micState = string.IsNullOrWhiteSpace(_state.CaptureDeviceId)
                ? "MIC: NOT CONFIGURED"
                : "MIC: CONNECTED";
            var routeHint = activeLoopbacks == VirtualRenderRoutes.Length
                ? "All virtual sources are active."
                : "After installing or reconnecting the virtual driver, press STOP then START AUDIO to reload endpoints.";
            DiagnosticsText.Text = $"Sources {activeLoopbacks}/5 · captured {status.CapturedFrames:N0} frames · rendered {status.RenderedFrames:N0} frames · input FIFO {status.CaptureFifoFrames:N0} frames · clock correction {status.DriftCorrectionPpm:+0;-0;0} ppm · MIX FIFO {status.MixBusFifoFrames:N0} frames · FIFO drops {status.MixBusDroppedFrames:N0} · driver: {_mixBusTransport.Status} · input overruns {status.CaptureOverruns:N0} · input underruns {status.RenderUnderruns:N0}.{Environment.NewLine}{micState} · {routeSummary}.{Environment.NewLine}{routeHint}";
        }
        else if (status.State == 4)
        {
            if (_lastLoggedAudioError != status.LastError)
            {
                _lastLoggedAudioError = status.LastError;
                AppLog.Error("WASAPI host", $"The selected audio endpoint was invalidated (HRESULT 0x{unchecked((uint)status.LastError):X8}); automatic reopen is in progress.");
            }
            StatusText.Text = $"Audio device unavailable (0x{unchecked((uint)status.LastError):X8}). MixPilot is retrying the selected devices automatically; press STOP to cancel.";
            DiagnosticsText.Text = $"The selected endpoint IDs are retained. Retry interval increases up to five seconds. {BuildLoopbackSummary(status)}";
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
