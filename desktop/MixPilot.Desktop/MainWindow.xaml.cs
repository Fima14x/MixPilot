using System.Windows;
using System.Diagnostics;
using System.IO;
using MixPilot.Desktop.Services;
using MixPilot.Desktop.Models;
using System.Windows.Threading;

namespace MixPilot.Desktop;

public partial class MainWindow : Window
{
    private readonly MixerStateStore _store;
    private readonly RemoteControlServer _remote;
    private readonly NativeAudioEngine _nativeEngine;
    private readonly MixBusTransport _mixBusTransport;
    private readonly DispatcherTimer _meterTimer;
    private bool _meterReadFailedLogged;

    public MainWindow()
    {
        InitializeComponent();
        _store = new MixerStateStore(new DispatcherSynchronizationContext(Dispatcher));
        _nativeEngine = new NativeAudioEngine(_store.State);
        _mixBusTransport = new MixBusTransport(_nativeEngine);
        _meterTimer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(50) };
        _meterTimer.Tick += (_, _) => RefreshMeters();
        _meterTimer.Start();
        DataContext = _store.State;
        _store.Changed += OnStateChanged;

        _remote = new RemoteControlServer(_store);
        _remote.ClientCountChanged += count =>
        {
            if (!Dispatcher.HasShutdownStarted && !Dispatcher.HasShutdownFinished)
                Dispatcher.BeginInvoke(new Action(() => ConnectionStatus.Text = $"Phone: {count} connected"));
        };
        try
        {
            _remote.Start();
            PairCodeText.Text = _remote.PairCode;
            var addresses = RemoteControlServer.GetLocalIPv4Addresses();
            NetworkAddressText.Text = addresses.Count > 0
                ? string.Join("  ·  ", addresses.Select(x => $"{x}:{RemoteControlServer.Port}"))
                : $"Port {RemoteControlServer.Port}";
        }
        catch (Exception ex)
        {
            AppLog.Error("Remote control startup", ex);
            ConnectionStatus.Text = $"Remote control unavailable: {ex.Message}";
        }

        EngineStatus.Text = _nativeEngine.Status;
        AppLog.Info("Main window", "Mixer UI initialized.");
    }


    private void OpenAudioSetup(object sender, RoutedEventArgs e)
    {
        var window = new AudioSetupWindow(_store.State, _store, _nativeEngine, _mixBusTransport) { Owner = this };
        window.ShowDialog();
        EngineStatus.Text = _nativeEngine.Status;
    }

    private void OpenLogsFolder(object sender, RoutedEventArgs e)
    {
        try
        {
            Directory.CreateDirectory(AppLog.LogDirectory);
            Process.Start(new ProcessStartInfo
            {
                FileName = AppLog.LogDirectory,
                UseShellExecute = true
            });
        }
        catch (Exception ex)
        {
            AppLog.Error("Open diagnostics folder", ex);
            MessageBox.Show(this, $"Could not open the log folder: {ex.Message}",
                "MixPilot diagnostics", MessageBoxButton.OK, MessageBoxImage.Warning);
        }
    }

    private void OpenChannelSettings(object sender, RoutedEventArgs e)
    {
        if (sender is FrameworkElement { DataContext: ChannelState channel })
        {
            var window = new ChannelSettingsWindow { Owner = this, DataContext = channel };
            window.ShowDialog();
        }
    }

    private void OnStateChanged()
    {
        _nativeEngine.Sync(_store.State);
    }

    private void RefreshMeters()
    {
        try
        {
            var channels = _store.State.Channels;
            if (!_nativeEngine.GetAudioHostStatus().IsRunning)
            {
                foreach (var channel in channels)
                    channel.UpdateMeters(0, 0);
                _store.State.Masters.UpdateMeters(0, 0);
                return;
            }

            for (var i = 0; i < channels.Count; i++)
            {
                var meters = _nativeEngine.GetMeters((uint)i);
                channels[i].UpdateMeters(meters.Input, meters.Output);
                if (i == 0)
                    _store.State.Masters.UpdateMeters(meters.Mix, meters.Headphones);
            }
            _meterReadFailedLogged = false;
        }
        catch (Exception ex)
        {
            if (!_meterReadFailedLogged)
            {
                _meterReadFailedLogged = true;
                AppLog.Error("Read DSP meters", ex);
            }
        }
    }

    protected override void OnClosed(EventArgs e)
    {
        _meterTimer.Stop();
        _store.Changed -= OnStateChanged;
        try { _mixBusTransport.Dispose(); }
        catch (Exception ex) { AppLog.Error("Dispose MIX transport", ex); }
        try { _nativeEngine.Dispose(); }
        catch (Exception ex) { AppLog.Error("Dispose native audio engine", ex); }
        try { _remote.DisposeAsync().AsTask().GetAwaiter().GetResult(); }
        catch (Exception ex) { AppLog.Error("Dispose remote server", ex); }
        try { _store.Dispose(); }
        catch (Exception ex) { AppLog.Error("Dispose settings store", ex); }
        base.OnClosed(e);
    }
}
