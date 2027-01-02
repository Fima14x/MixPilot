using System.IO;
using System.Text.Json;
using MixPilot.Desktop.Models;

namespace MixPilot.Desktop.Services;

public sealed class MixerStateStore : IDisposable
{
    private readonly string _filePath;
    private readonly JsonSerializerOptions _jsonOptions = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        PropertyNameCaseInsensitive = true,
        WriteIndented = true
    };
    private readonly Timer _saveTimer;
    private readonly object _saveLock = new();
    private readonly SynchronizationContext? _uiContext;
    private string _cachedJson = "{}";

    public MixerState State { get; }
    public event Action? Changed;

    public MixerStateStore(SynchronizationContext? uiContext = null)
    {
        // The store is created by the WPF UI thread. Remote TCP messages are
        // marshalled back here before changing bindable state.
        _uiContext = uiContext ?? SynchronizationContext.Current;
        var folder = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "MixPilot");
        Directory.CreateDirectory(folder);
        _filePath = Path.Combine(folder, "state.json");
        State = Load();
        Subscribe();
        _cachedJson = SerializeState();
        AppLog.Info("Settings", $"State loaded from {_filePath}.");
        _saveTimer = new Timer(_ => QueueSave(), null, Timeout.Infinite, Timeout.Infinite);
    }

    private MixerState Load()
    {
        try
        {
            if (File.Exists(_filePath))
            {
                var loaded = JsonSerializer.Deserialize<MixerState>(File.ReadAllText(_filePath), _jsonOptions);
                if (loaded is null || loaded.Channels is not { Count: > 0 })
                    throw new JsonException("Saved mixer state does not contain any channel strips.");

                {
                    var defaults = MixerState.DefaultChannels();
                    foreach (var channel in defaults)
                    {
                        var saved = loaded.Channels.FirstOrDefault(x => x.Id == channel.Id);
                        if (saved is not null)
                        {
                            // Use the stable built-in channel order and names, but retain its settings.
                            channel.Mix = saved.Mix;
                            channel.Headphones = saved.Headphones;
                            channel.AudioDeviceId = saved.AudioDeviceId ?? "";
                            channel.InputGainDb = saved.InputGainDb;
                            channel.Pan = saved.Pan;
                            channel.Enabled = saved.Enabled;
                            channel.Mute = saved.Mute;
                            channel.Solo = saved.Solo;
                            channel.GateEnabled = saved.GateEnabled;
                            channel.GateThresholdDb = saved.GateThresholdDb;
                            channel.EqEnabled = saved.EqEnabled;
                            channel.EqLowDb = saved.EqLowDb;
                            channel.EqMidDb = saved.EqMidDb;
                            channel.EqHighDb = saved.EqHighDb;
                            channel.CompressorEnabled = saved.CompressorEnabled;
                            channel.CompressorThresholdDb = saved.CompressorThresholdDb;
                            channel.CompressorRatio = saved.CompressorRatio;
                            channel.LimiterEnabled = saved.LimiterEnabled;
                            channel.LimiterCeilingDb = saved.LimiterCeilingDb;
                        }
                    }
                    loaded.Channels = defaults;
                    loaded.Masters ??= new MasterState();
                    return loaded;
                }
            }
        }
        catch (Exception ex)
        {
            PreserveCorruptSettingsFile();
            AppLog.Error("Settings load; defaults will be used", ex);
        }
        return new MixerState();
    }

    private void PreserveCorruptSettingsFile()
    {
        try
        {
            if (!File.Exists(_filePath))
                return;

            var backupPath = Path.Combine(
                Path.GetDirectoryName(_filePath)!,
                $"state.corrupt-{DateTime.UtcNow:yyyyMMdd-HHmmssfff}.json");
            File.Copy(_filePath, backupPath, overwrite: false);
            AppLog.Info("Settings", $"Preserved unreadable settings as {backupPath}.");
        }
        catch (Exception backupError)
        {
            AppLog.Error("Preserve unreadable settings", backupError);
        }
    }

    private void Subscribe()
    {
        foreach (var channel in State.Channels)
        {
            channel.PropertyChanged += (_, e) =>
            {
                if (e.PropertyName is nameof(ChannelState.InputMeter) or nameof(ChannelState.OutputMeter))
                    return;
                OnChanged();
            };
        }

        State.Masters.PropertyChanged += (_, e) =>
        {
            if (e.PropertyName is nameof(MasterState.MixMeter) or nameof(MasterState.HeadphonesMeter))
                return;
            OnChanged();
        };
    }

    private void OnChanged()
    {
        // Publish an immutable JSON snapshot from the UI-owned state. Remote
        // TCP workers read this string without synchronously invoking the
        // dispatcher, avoiding UI/network shutdown deadlocks.
        Volatile.Write(ref _cachedJson, SerializeState());
        _saveTimer.Change(350, Timeout.Infinite);
        Changed?.Invoke();
    }

    private void QueueSave()
    {
        if (_uiContext is null)
        {
            Save();
            return;
        }
        _uiContext.Post(_ => Save(), null);
    }

    private void Save()
    {
        lock (_saveLock)
        {
            try
            {
                var temp = _filePath + ".tmp";
                File.WriteAllText(temp, JsonSerializer.Serialize(State, _jsonOptions));
                File.Move(temp, _filePath, true);
            }
            catch (Exception ex)
            {
                AppLog.Error("Settings save; current session remains active", ex);
            }
        }
    }

    public string ToJson() => Volatile.Read(ref _cachedJson);

    private string SerializeState() => JsonSerializer.Serialize(State, _jsonOptions);

    public void UpdateChannel(string id, Action<ChannelState> update)
    {
        if (ShouldMarshalToUi())
        {
            _uiContext!.Post(_ => ApplyChannelUpdate(id, update), null);
            return;
        }
        ApplyChannelUpdate(id, update);
    }

    private void ApplyChannelUpdate(string id, Action<ChannelState> update)
    {
        var channel = State.Channels.FirstOrDefault(x => string.Equals(x.Id, id, StringComparison.OrdinalIgnoreCase));
        if (channel is null) return;
        update(channel);
    }

    public void UpdateAudioDevices(string captureDeviceId, string renderDeviceId)
    {
        State.CaptureDeviceId = captureDeviceId ?? "";
        State.RenderDeviceId = renderDeviceId ?? "";
        OnChanged();
    }

    public void UpdateChannelAudioDevice(string id, string deviceId)
    {
        var channel = State.Channels.FirstOrDefault(x =>
            string.Equals(x.Id, id, StringComparison.OrdinalIgnoreCase));
        if (channel is null) return;
        channel.AudioDeviceId = deviceId ?? "";
        OnChanged();
    }

    public void UpdateMaster(Action<MasterState> update)
    {
        if (ShouldMarshalToUi())
        {
            _uiContext!.Post(_ => update(State.Masters), null);
            return;
        }
        update(State.Masters);
    }

    private bool ShouldMarshalToUi() =>
        _uiContext is not null && SynchronizationContext.Current != _uiContext;

    public void Dispose()
    {
        _saveTimer.Dispose();
        Save();
    }
}
