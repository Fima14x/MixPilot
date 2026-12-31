using System.ComponentModel;
using System.Runtime.CompilerServices;
using System.Text.Json.Serialization;

namespace MixPilot.Desktop.Models;

public sealed class MixerState
{
    public List<ChannelState> Channels { get; set; } = DefaultChannels();
    public MasterState Masters { get; set; } = new();
    public string Profile { get; set; } = "Default";
    public string CaptureDeviceId { get; set; } = "";
    public string RenderDeviceId { get; set; } = "";

    public static List<ChannelState> DefaultChannels() =>
    [
        new() { Id = "game", Name = "GAME", Detail = "Игры", Mix = .80, Headphones = 1.00 },
        new() { Id = "chat", Name = "CHAT", Detail = "Discord / голосовой чат", Mix = 1.00, Headphones = .70 },
        new() { Id = "media", Name = "MEDIA", Detail = "Браузер / музыка", Mix = .50, Headphones = .25 },
        new() { Id = "aux1", Name = "AUX 1", Detail = "Дополнительный вход 1", Mix = 1.00, Headphones = 1.00 },
        new() { Id = "aux2", Name = "AUX 2", Detail = "Дополнительный вход 2", Mix = .50, Headphones = .50 },
        new() { Id = "mic", Name = "MIC", Detail = "Физический микрофон", Mix = 1.00, Headphones = .30,
            GateEnabled = true, EqEnabled = true, CompressorEnabled = true, LimiterEnabled = true }
    ];
}

public sealed class ChannelState : INotifyPropertyChanged
{
    public string Id { get; set; } = "";
    public string Name { get; set; } = "";
    public string Detail { get; set; } = "";
    // Stable Windows endpoint ID for GAME/CHAT/MEDIA/AUX loopback sources.
    public string AudioDeviceId { get; set; } = "";

    private double _mix = 1;
    public double Mix { get => _mix; set => Set(ref _mix, Math.Clamp(value, 0, 1)); }
    private double _headphones = 1;
    public double Headphones { get => _headphones; set => Set(ref _headphones, Math.Clamp(value, 0, 1)); }
    private double _inputGainDb;
    public double InputGainDb { get => _inputGainDb; set => Set(ref _inputGainDb, Math.Clamp(value, -60, 24)); }
    private double _pan;
    public double Pan { get => _pan; set => Set(ref _pan, Math.Clamp(value, -1, 1)); }
    private bool _enabled = true;
    public bool Enabled { get => _enabled; set => Set(ref _enabled, value); }
    private bool _mute;
    public bool Mute { get => _mute; set => Set(ref _mute, value); }
    private bool _solo;
    public bool Solo { get => _solo; set => Set(ref _solo, value); }

    private double _inputMeter;
    [JsonIgnore]
    public double InputMeter
    {
        get => _inputMeter;
        set
        {
            var next = Math.Clamp(value, 0, 1);
            if (Math.Abs(_inputMeter - next) < 0.003) return;
            Set(ref _inputMeter, next);
        }
    }

    private double _outputMeter;
    [JsonIgnore]
    public double OutputMeter
    {
        get => _outputMeter;
        set
        {
            var next = Math.Clamp(value, 0, 1);
            if (Math.Abs(_outputMeter - next) < 0.003) return;
            Set(ref _outputMeter, next);
        }
    }

    private bool _gateEnabled;
    public bool GateEnabled { get => _gateEnabled; set => Set(ref _gateEnabled, value); }
    private double _gateThresholdDb = -55;
    public double GateThresholdDb { get => _gateThresholdDb; set => Set(ref _gateThresholdDb, Math.Clamp(value, -90, -5)); }
    private bool _eqEnabled;
    public bool EqEnabled { get => _eqEnabled; set => Set(ref _eqEnabled, value); }
    private double _eqLowDb;
    public double EqLowDb { get => _eqLowDb; set => Set(ref _eqLowDb, Math.Clamp(value, -18, 18)); }
    private double _eqMidDb;
    public double EqMidDb { get => _eqMidDb; set => Set(ref _eqMidDb, Math.Clamp(value, -18, 18)); }
    private double _eqHighDb;
    public double EqHighDb { get => _eqHighDb; set => Set(ref _eqHighDb, Math.Clamp(value, -18, 18)); }
    private bool _compressorEnabled;
    public bool CompressorEnabled { get => _compressorEnabled; set => Set(ref _compressorEnabled, value); }
    private double _compressorThresholdDb = -18;
    public double CompressorThresholdDb { get => _compressorThresholdDb; set => Set(ref _compressorThresholdDb, Math.Clamp(value, -60, 0)); }
    private double _compressorRatio = 3;
    public double CompressorRatio { get => _compressorRatio; set => Set(ref _compressorRatio, Math.Clamp(value, 1, 20)); }
    private bool _limiterEnabled;
    public bool LimiterEnabled { get => _limiterEnabled; set => Set(ref _limiterEnabled, value); }
    private double _limiterCeilingDb = -1;
    public double LimiterCeilingDb { get => _limiterCeilingDb; set => Set(ref _limiterCeilingDb, Math.Clamp(value, -12, 0)); }

    public event PropertyChangedEventHandler? PropertyChanged;

    public void UpdateMeters(double input, double output)
    {
        InputMeter = input;
        OutputMeter = output;
    }

    private void Set<T>(ref T field, T value, [CallerMemberName] string? propertyName = null)
    {
        if (EqualityComparer<T>.Default.Equals(field, value)) return;
        field = value;
        PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
    }
}

public sealed class MasterState : INotifyPropertyChanged
{
    private double _mix = .85;
    public double Mix { get => _mix; set => Set(ref _mix, Math.Clamp(value, 0, 1)); }
    private double _headphones = .65;
    public double Headphones { get => _headphones; set => Set(ref _headphones, Math.Clamp(value, 0, 1)); }
    private bool _mixMute;
    public bool MixMute { get => _mixMute; set => Set(ref _mixMute, value); }
    private bool _headphonesMute;
    public bool HeadphonesMute { get => _headphonesMute; set => Set(ref _headphonesMute, value); }

    private double _mixMeter;
    [JsonIgnore]
    public double MixMeter
    {
        get => _mixMeter;
        set
        {
            var next = Math.Clamp(value, 0, 1);
            if (Math.Abs(_mixMeter - next) < 0.003) return;
            Set(ref _mixMeter, next);
        }
    }

    private double _headphonesMeter;
    [JsonIgnore]
    public double HeadphonesMeter
    {
        get => _headphonesMeter;
        set
        {
            var next = Math.Clamp(value, 0, 1);
            if (Math.Abs(_headphonesMeter - next) < 0.003) return;
            Set(ref _headphonesMeter, next);
        }
    }

    public void UpdateMeters(double mix, double headphones)
    {
        MixMeter = mix;
        HeadphonesMeter = headphones;
    }

    public event PropertyChangedEventHandler? PropertyChanged;
    private void Set<T>(ref T field, T value, [CallerMemberName] string? propertyName = null)
    {
        if (EqualityComparer<T>.Default.Equals(field, value)) return;
        field = value;
        PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
    }
}
