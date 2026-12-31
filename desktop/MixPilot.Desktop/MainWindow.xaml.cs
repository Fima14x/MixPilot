using System.Windows;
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

    public MainWindow()
    {
        InitializeComponent();
        _store = new MixerStateStore(new DispatcherSynchronizationContext(Dispatcher));
        _nativeEngine = new NativeAudioEngine(_store.State);
        _mixBusTransport = new MixBusTransport(_nativeEngine);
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
            ConnectionStatus.Text = $"Remote control unavailable: {ex.Message}";
        }

        EngineStatus.Text = _nativeEngine.Status;
    }


    private void OpenAudioSetup(object sender, RoutedEventArgs e)
    {
        var window = new AudioSetupWindow(_store.State, _store, _nativeEngine, _mixBusTransport) { Owner = this };
        window.ShowDialog();
        EngineStatus.Text = _nativeEngine.Status;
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

    protected override void OnClosed(EventArgs e)
    {
        _store.Changed -= OnStateChanged;
        _mixBusTransport.Dispose();
        _nativeEngine.Dispose();
        _remote.DisposeAsync().AsTask().GetAwaiter().GetResult();
        _store.Dispose();
        base.OnClosed(e);
    }
}
