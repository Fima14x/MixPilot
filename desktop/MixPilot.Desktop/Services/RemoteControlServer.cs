using System.IO;
using System.Collections.Concurrent;
using System.Net;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;
using MixPilot.Desktop.Models;

namespace MixPilot.Desktop.Services;

public sealed class RemoteControlServer : IAsyncDisposable
{
    public const int Port = 8766;
    private const int MaxProtocolLineChars = 16 * 1024;
    private readonly MixerStateStore _store;
    private readonly TcpListener _listener = new(IPAddress.Any, Port);
    private readonly CancellationTokenSource _stop = new();
    private readonly ConcurrentDictionary<Guid, ClientSession> _clients = new();
    private int _activeConnectionCount;
    private int _authenticatedClientCount;
    private readonly object _authenticationFailureGate = new();
    private readonly Dictionary<IPAddress, AuthenticationFailureState> _authenticationFailures = new();
    private static readonly TimeSpan AuthenticationFailureWindow = TimeSpan.FromMinutes(5);
    private static readonly TimeSpan AuthenticationBlockDuration = TimeSpan.FromMinutes(5);
    private const int MaxAuthenticationFailures = 5;
    private const int MaxTrackedAuthenticationAddresses = 1024;
    private readonly JsonSerializerOptions _jsonOptions = new() { PropertyNamingPolicy = JsonNamingPolicy.CamelCase };
    private Task? _acceptTask;

    public string PairCode { get; } = RandomNumberGenerator.GetInt32(100000, 1000000).ToString();
    public event Action<int>? ClientCountChanged;

    public RemoteControlServer(MixerStateStore store)
    {
        _store = store;
        _store.Changed += BroadcastState;
    }

    public void Start()
    {
        _listener.Start();
        _acceptTask = AcceptLoopAsync(_stop.Token);
    }

    public static IReadOnlyList<string> GetLocalIPv4Addresses()
    {
        return Dns.GetHostAddresses(Dns.GetHostName())
            .Where(x => x.AddressFamily == AddressFamily.InterNetwork && !IPAddress.IsLoopback(x))
            .Select(x => x.ToString()).Distinct().ToArray();
    }

    private async Task AcceptLoopAsync(CancellationToken cancellationToken)
    {
        try
        {
            while (!cancellationToken.IsCancellationRequested)
            {
                var tcp = await _listener.AcceptTcpClientAsync(cancellationToken);
                // Keep unauthenticated sockets from consuming unbounded tasks/memory.
                if (Interlocked.Increment(ref _activeConnectionCount) > 12)
                {
                    Interlocked.Decrement(ref _activeConnectionCount);
                    tcp.Dispose();
                    continue;
                }
                _ = HandleClientAsync(tcp, cancellationToken);
            }
        }
        catch (OperationCanceledException) { }
        catch (ObjectDisposedException) { }
        catch (SocketException) when (cancellationToken.IsCancellationRequested) { }
        catch (Exception ex) { AppLog.Error("Remote TCP accept loop", ex); }
    }

    private async Task HandleClientAsync(TcpClient tcp, CancellationToken cancellationToken)
    {
        var id = Guid.NewGuid();
        var authenticated = false;
        var remoteAddress = (tcp.Client.RemoteEndPoint as IPEndPoint)?.Address.MapToIPv6();
        try
        {
            await using var session = new ClientSession(tcp);
            if (IsAuthenticationRateLimited(remoteAddress, out var retryAfter))
            {
                await session.SendAsync(new
                {
                    type = "auth_error",
                    message = $"Too many failed pairing attempts. Try again in {Math.Max(1, (int)Math.Ceiling(retryAfter.TotalSeconds))} seconds."
                }, _jsonOptions);
                return;
            }

            using var authTimeout = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
            authTimeout.CancelAfter(TimeSpan.FromSeconds(10));
            var firstLine = await session.ReadLineAsync(authTimeout.Token);
            if (firstLine is null) return;
            using (var doc = JsonDocument.Parse(firstLine))
            {
                var root = doc.RootElement;
                var type = ReadString(root, "type");
                var code = ReadString(root, "code");
                if (type != "auth" || !CryptographicOperations.FixedTimeEquals(
                    Encoding.UTF8.GetBytes(code), Encoding.UTF8.GetBytes(PairCode)))
                {
                    RecordAuthenticationFailure(remoteAddress);
                    await session.SendAsync(new { type = "auth_error", message = "Неверный код подключения" }, _jsonOptions);
                    return;
                }
            }

            ClearAuthenticationFailures(remoteAddress);

            if (!TryReserveAuthenticatedClient())
            {
                await session.SendAsync(new { type = "auth_error", message = "Too many connected devices" }, _jsonOptions);
                return;
            }
            // Reserve the slot immediately and mark it for release before any
            // awaited network write. Even an unexpected auth response failure
            // must not leak one of the four available client slots.
            authenticated = true;
            // Complete the authentication response before registering the client
            // for broadcasts, so a concurrent state change cannot precede auth_ok.
            await session.SendAsync(new { type = "auth_ok", state = JsonNode.Parse(_store.ToJson()) }, _jsonOptions);
            _clients[id] = session;
            ClientCountChanged?.Invoke(_clients.Count);

            while (!cancellationToken.IsCancellationRequested)
            {
                var line = await session.ReadLineAsync(cancellationToken);
                if (line is null) break;
                try { await HandleMessage(line, session); }
                catch { await session.SendAsync(new { type = "error", message = "Некорректная команда" }, _jsonOptions); }
            }
        }
        catch (InvalidDataException) { }
        catch (IOException) { }
        catch (SocketException) { }
        catch (OperationCanceledException) { }
        catch (ObjectDisposedException) { }
        catch (JsonException)
        {
            RecordAuthenticationFailure(remoteAddress);
        }
        catch (InvalidOperationException) { }
        catch (Exception ex) { AppLog.Error("Remote TCP client", ex); }
        finally
        {
            var wasConnected = _clients.TryRemove(id, out _);
            if (authenticated)
                Interlocked.Decrement(ref _authenticatedClientCount);
            Interlocked.Decrement(ref _activeConnectionCount);
            if (wasConnected)
                ClientCountChanged?.Invoke(_clients.Count);
        }
    }

    private sealed class AuthenticationFailureState
    {
        public DateTimeOffset WindowStartedAt { get; set; }
        public DateTimeOffset BlockedUntil { get; set; }
        public int FailureCount { get; set; }
    }

    private bool IsAuthenticationRateLimited(IPAddress? address, out TimeSpan retryAfter)
    {
        retryAfter = TimeSpan.Zero;
        if (address is null)
            return false;

        lock (_authenticationFailureGate)
        {
            if (!_authenticationFailures.TryGetValue(address, out var state))
                return false;

            var now = DateTimeOffset.UtcNow;
            if (state.BlockedUntil > now)
            {
                retryAfter = state.BlockedUntil - now;
                return true;
            }

            if (now - state.WindowStartedAt >= AuthenticationFailureWindow)
                _authenticationFailures.Remove(address);

            return false;
        }
    }

    private void RecordAuthenticationFailure(IPAddress? address)
    {
        if (address is null)
            return;

        lock (_authenticationFailureGate)
        {
            var now = DateTimeOffset.UtcNow;
            if (!_authenticationFailures.TryGetValue(address, out var state))
            {
                if (_authenticationFailures.Count >= MaxTrackedAuthenticationAddresses)
                {
                    foreach (var stale in _authenticationFailures
                        .Where(pair => pair.Value.BlockedUntil <= now &&
                            now - pair.Value.WindowStartedAt >= AuthenticationFailureWindow)
                        .Select(pair => pair.Key)
                        .ToArray())
                    {
                        _authenticationFailures.Remove(stale);
                    }
                }

                // Do not grow the address table without bound under a LAN scan.
                if (_authenticationFailures.Count >= MaxTrackedAuthenticationAddresses)
                    return;

                state = new AuthenticationFailureState { WindowStartedAt = now };
                _authenticationFailures[address] = state;
            }
            else if (now - state.WindowStartedAt >= AuthenticationFailureWindow &&
                     state.BlockedUntil <= now)
            {
                state.WindowStartedAt = now;
                state.FailureCount = 0;
            }

            state.FailureCount++;
            if (state.FailureCount >= MaxAuthenticationFailures)
            {
                state.BlockedUntil = now + AuthenticationBlockDuration;
                state.FailureCount = 0;
                state.WindowStartedAt = state.BlockedUntil;
            }
        }
    }

    private void ClearAuthenticationFailures(IPAddress? address)
    {
        if (address is null)
            return;

        lock (_authenticationFailureGate)
            _authenticationFailures.Remove(address);
    }

    private bool TryReserveAuthenticatedClient()
    {
        while (true)
        {
            var current = Volatile.Read(ref _authenticatedClientCount);
            if (current >= 4)
                return false;
            if (Interlocked.CompareExchange(ref _authenticatedClientCount, current + 1, current) == current)
                return true;
        }
    }

    private async Task HandleMessage(string line, ClientSession requestingClient)
    {
        using var doc = JsonDocument.Parse(line);
        // The mixer store applies remote changes on the WPF UI thread. Clone the
        // element so queued callbacks do not reference the disposed document.
        var root = doc.RootElement.Clone();
        switch (ReadString(root, "type"))
        {
            case "get_state":
                await requestingClient.SendAsync(
                    new { type = "state", state = JsonNode.Parse(_store.ToJson()) }, _jsonOptions);
                break;
            case "set_channel":
            {
                var id = ReadString(root, "id");
                _store.UpdateChannel(id, channel =>
                {
                    if (TryDouble(root, "mix", out var mix)) channel.Mix = mix;
                    if (TryDouble(root, "headphones", out var hp)) channel.Headphones = hp;
                    if (TryDouble(root, "inputGainDb", out var gain)) channel.InputGainDb = gain;
                    if (TryDouble(root, "pan", out var pan)) channel.Pan = pan;
                    if (TryDouble(root, "gateThresholdDb", out var gateThreshold)) channel.GateThresholdDb = gateThreshold;
                    if (TryDouble(root, "eqLowDb", out var eqLow)) channel.EqLowDb = eqLow;
                    if (TryDouble(root, "eqMidDb", out var eqMid)) channel.EqMidDb = eqMid;
                    if (TryDouble(root, "eqHighDb", out var eqHigh)) channel.EqHighDb = eqHigh;
                    if (TryDouble(root, "compressorThresholdDb", out var compThreshold)) channel.CompressorThresholdDb = compThreshold;
                    if (TryDouble(root, "compressorRatio", out var compRatio)) channel.CompressorRatio = compRatio;
                    if (TryDouble(root, "limiterCeilingDb", out var limiterCeiling)) channel.LimiterCeilingDb = limiterCeiling;
                    if (TryBool(root, "mute", out var mute)) channel.Mute = mute;
                    if (TryBool(root, "solo", out var solo)) channel.Solo = solo;
                    if (TryBool(root, "enabled", out var enabled)) channel.Enabled = enabled;
                });
                break;
            }
            case "set_master":
                _store.UpdateMaster(master =>
                {
                    if (TryDouble(root, "mix", out var mix)) master.Mix = mix;
                    if (TryDouble(root, "headphones", out var hp)) master.Headphones = hp;
                    if (TryBool(root, "mixMute", out var mixMute)) master.MixMute = mixMute;
                    if (TryBool(root, "headphonesMute", out var hpMute)) master.HeadphonesMute = hpMute;
                });
                break;
            case "set_effect":
            {
                var id = ReadString(root, "id");
                var effect = ReadString(root, "effect");
                if (!TryBool(root, "enabled", out var enabled)) break;
                _store.UpdateChannel(id, channel =>
                {
                    switch (effect)
                    {
                        case "gate": channel.GateEnabled = enabled; break;
                        case "eq": channel.EqEnabled = enabled; break;
                        case "compressor": channel.CompressorEnabled = enabled; break;
                        case "limiter": channel.LimiterEnabled = enabled; break;
                    }
                });
                break;
            }
        }
    }

    private void BroadcastState()
    {
        var message = JsonSerializer.Serialize(new { type = "state", state = JsonNode.Parse(_store.ToJson()) }, _jsonOptions);
        // Never build an unbounded semaphore-wait queue when a LAN client is
        // slow. A busy client skips this intermediate snapshot and obtains the
        // latest state from its periodic get_state heartbeat.
        foreach (var session in _clients.Values) session.TrySendText(message);
    }

    private static string ReadString(JsonElement root, string name) =>
        root.TryGetProperty(name, out var value) && value.ValueKind == JsonValueKind.String ? value.GetString() ?? "" : "";
    private static bool TryDouble(JsonElement root, string name, out double result)
    {
        result = 0;
        return root.TryGetProperty(name, out var value) &&
            value.ValueKind == JsonValueKind.Number && value.TryGetDouble(out result) && double.IsFinite(result);
    }
    private static bool TryBool(JsonElement root, string name, out bool result)
    {
        result = false;
        if (!root.TryGetProperty(name, out var value) || (value.ValueKind != JsonValueKind.True && value.ValueKind != JsonValueKind.False)) return false;
        result = value.GetBoolean();
        return true;
    }

    public async ValueTask DisposeAsync()
    {
        _store.Changed -= BroadcastState;
        _stop.Cancel();
        _listener.Stop();
        foreach (var client in _clients.Values) client.Dispose();
        if (_acceptTask is not null)
        {
            try { await _acceptTask; } catch { }
        }
        _stop.Dispose();
    }

    private sealed class ClientSession : IAsyncDisposable
    {
        private readonly TcpClient _tcp;
        private readonly NetworkStream _stream;
        private readonly SemaphoreSlim _sendLock = new(1, 1);
        private readonly BoundedLineReader _reader;

        public ClientSession(TcpClient tcp)
        {
            _tcp = tcp;
            _stream = tcp.GetStream();
            _reader = new BoundedLineReader(new StreamReader(_stream, new UTF8Encoding(false), false, 4096, leaveOpen: true));
        }

        public Task<string?> ReadLineAsync(CancellationToken cancellationToken) =>
            _reader.ReadLineAsync(cancellationToken);

        public async Task SendAsync<T>(T payload, JsonSerializerOptions options)
        {
            var json = JsonSerializer.Serialize(payload, options);
            await SendTextAsync(json);
        }

        public async Task SendTextAsync(string json)
        {
            await _sendLock.WaitAsync();
            try { await WriteTextCoreAsync(json); }
            finally { _sendLock.Release(); }
        }

        public void TrySendText(string json)
        {
            if (!_sendLock.Wait(0))
                return;
            _ = SendTextLockedAsync(json);
        }

        private async Task SendTextLockedAsync(string json)
        {
            try { await WriteTextCoreAsync(json); }
            finally { _sendLock.Release(); }
        }

        private async Task WriteTextCoreAsync(string json)
        {
            try
            {
                var bytes = Encoding.UTF8.GetBytes(json + "\n");
                await _stream.WriteAsync(bytes);
                await _stream.FlushAsync();
            }
            catch (IOException) { }
            catch (SocketException) { }
            catch (ObjectDisposedException) { }
        }

        public void Dispose() => _tcp.Dispose();
        public ValueTask DisposeAsync()
        {
            _reader.Dispose();
            _stream.Dispose();
            _tcp.Dispose();
            // Semaphore is intentionally left undisposed: an in-flight broadcast
            // may still be unwinding while the session is being removed.
            return ValueTask.CompletedTask;
        }
    }

    /// <summary>
    /// Reads newline-delimited protocol frames without allowing an unbounded line
    /// to be accumulated from a LAN client.
    /// </summary>
    private sealed class BoundedLineReader : IDisposable
    {
        private readonly StreamReader _reader;
        private readonly char[] _buffer = new char[1024];
        private int _offset;
        private int _count;

        public BoundedLineReader(StreamReader reader) => _reader = reader;

        public async Task<string?> ReadLineAsync(CancellationToken cancellationToken)
        {
            var line = new StringBuilder(128);
            while (true)
            {
                if (_offset >= _count)
                {
                    _count = await _reader.ReadAsync(_buffer.AsMemory(), cancellationToken);
                    _offset = 0;
                    if (_count == 0)
                        return line.Length == 0 ? null : line.ToString();
                }

                var value = _buffer[_offset++];
                if (value == '\n')
                    return line.ToString();
                if (value == '\r')
                    continue;
                if (line.Length >= MaxProtocolLineChars)
                    throw new InvalidDataException($"Protocol line exceeds {MaxProtocolLineChars} characters.");
                line.Append(value);
            }
        }

        public void Dispose() => _reader.Dispose();
    }
}
