using System.IO;
using System.Net;
using System.Net.Http;
using System.Net.NetworkInformation;
using System.Net.Sockets;
using System.Text;
using System.Text.Json;

namespace WaveDeck.Services;

public sealed class RemoteCueDto
{
    public string Id { get; init; } = string.Empty;
    public string Name { get; init; } = string.Empty;
    public string TimeDisplay { get; init; } = "00:00.0";
    public double PositionSeconds { get; init; }
    public bool IsActive { get; init; }
}

public sealed class RemoteTrackDto
{
    public int Index { get; init; }
    public int Number { get; init; }
    public string Title { get; init; } = string.Empty;
    public string Artist { get; init; } = string.Empty;
    public string DurationDisplay { get; init; } = "00:00";
    public string CueDisplay { get; init; } = "00:00.0";
    public bool IsPlaying { get; init; }
}

public sealed class RemoteStatusSnapshot
{
    public int Instance { get; init; }
    public bool Connected => true;
    public string Theme { get; init; } = "Cyan";
    public bool IsPlaying { get; init; }
    public bool IsFadingOut { get; init; }
    public bool IsCrossfading { get; init; }
    public bool IsModeration { get; init; }
    public bool IsMuted { get; init; }
    public int Volume { get; init; }
    public double GainDb { get; init; }
    public double ModerationDuckDb { get; init; }
    public double FadeOutSeconds { get; init; }
    public double CrossfadeSeconds { get; init; }
    public bool CrossfadeAuto { get; init; }
    public string TrackEndAction { get; init; } = "AutoPlayNext";
    public string CurrentTitle { get; init; } = string.Empty;
    public string CurrentArtist { get; init; } = string.Empty;
    public string CurrentDisplay { get; init; } = "Kein Track";
    public double PositionSeconds { get; init; }
    public double DurationSeconds { get; init; }
    public string ElapsedDisplay { get; init; } = "00:00";
    public string RemainingDisplay { get; init; } = "-00:00";
    public string RemainingPreciseDisplay { get; init; } = "-00:00.0";
    public double RemainingSeconds { get; init; }
    public string TotalDisplay { get; init; } = "00:00";
    public string NextTitle { get; init; } = "—";
    public string NextMeta { get; init; } = string.Empty;
    public string PlaylistRemainingDisplay { get; init; } = "00:00";
    public int PlaylistCount { get; init; }
    public string ActiveCueName { get; init; } = "—";
    public string ActiveCueTime { get; init; } = "00:00.0";
    public int CueCount { get; init; }
    public bool StageLightConnected { get; init; }
    public double StageLightTransitionSeconds { get; init; } = 4.0;
    public string StageLightSetStartScene { get; init; } = string.Empty;
    public string StageLightPauseScene { get; init; } = string.Empty;
    public List<RemoteCueDto> Cues { get; init; } = [];
    public List<RemoteTrackDto> Playlist { get; init; } = [];
}

/// <summary>
/// Built-in HTTP/1.1 Remote Server (TcpListener — requires no admin URLACL):
/// - Serves the touch-optimized Tablet Web Remote at "/"
/// - Exposes JSON status & control API at "/api/..." (used by both Tablet Web UI and Touch Portal plugin)
/// - Transparently proxies "/proxy/{1|2}/api/..." so ONE Tablet URL controls BOTH WaveDeck Instance 1 & Instance 2!
/// </summary>
public sealed class RemoteApiServer : IDisposable
{
    public const int BasePort = 18400;

    private static readonly HttpClient ProxyHttp = new() { Timeout = TimeSpan.FromMilliseconds(600) };
    private static readonly JsonSerializerOptions JsonOpts = new() { PropertyNamingPolicy = JsonNamingPolicy.CamelCase };

    private readonly int _instanceNumber;
    private readonly int _port;
    private readonly Func<RemoteStatusSnapshot> _statusProvider;
    private readonly Func<string, Dictionary<string, string>, Task<bool>> _commandHandler;
    private readonly CancellationTokenSource _cts = new();

    private TcpListener? _listener;
    private Task? _acceptTask;

    public int Port => _port;
    public bool IsRunning { get; private set; }
    public bool IsLanBound { get; private set; }

    public RemoteApiServer(
        int instanceNumber,
        Func<RemoteStatusSnapshot> statusProvider,
        Func<string, Dictionary<string, string>, Task<bool>> commandHandler)
    {
        _instanceNumber = Math.Max(1, instanceNumber);
        _port = BasePort + _instanceNumber;
        _statusProvider = statusProvider;
        _commandHandler = commandHandler;
    }

    public bool Start(bool allowLan = true)
    {
        if (allowLan)
        {
            try
            {
                _listener = new TcpListener(IPAddress.Any, _port);
                _listener.Start();
                IsRunning = true;
                IsLanBound = true;
                _acceptTask = Task.Run(() => AcceptLoopAsync(_cts.Token));
                return true;
            }
            catch
            {
                _listener = null;
            }
        }

        try
        {
            _listener = new TcpListener(IPAddress.Loopback, _port);
            _listener.Start();
            IsRunning = true;
            IsLanBound = false;
            _acceptTask = Task.Run(() => AcceptLoopAsync(_cts.Token));
            return true;
        }
        catch
        {
            IsRunning = false;
            IsLanBound = false;
            return false;
        }
    }

    public static List<string> GetLocalLanIps()
    {
        var ips = new List<string>();
        try
        {
            foreach (var ni in NetworkInterface.GetAllNetworkInterfaces())
            {
                if (ni.OperationalStatus != OperationalStatus.Up) continue;
                if (ni.NetworkInterfaceType is NetworkInterfaceType.Loopback or NetworkInterfaceType.Tunnel) continue;

                var desc = (ni.Description + " " + ni.Name).ToLowerInvariant();
                if (desc.Contains("virtual") || desc.Contains("vethernet") || desc.Contains("wsl") || desc.Contains("docker"))
                    continue;

                foreach (var ua in ni.GetIPProperties().UnicastAddresses)
                {
                    if (ua.Address.AddressFamily == AddressFamily.InterNetwork && !IPAddress.IsLoopback(ua.Address))
                    {
                        var ipStr = ua.Address.ToString();
                        if (!ipStr.StartsWith("169.254."))
                            ips.Add(ipStr);
                    }
                }
            }
        }
        catch { }

        if (ips.Count == 0)
            ips.Add("127.0.0.1");

        return ips.Distinct().ToList();
    }

    private async Task AcceptLoopAsync(CancellationToken ct)
    {
        while (!ct.IsCancellationRequested && _listener != null)
        {
            TcpClient? client = null;
            try
            {
                client = await _listener.AcceptTcpClientAsync(ct);
                _ = Task.Run(() => HandleClientAsync(client, ct), ct);
            }
            catch (OperationCanceledException)
            {
                break;
            }
            catch
            {
                client?.Dispose();
                if (ct.IsCancellationRequested) break;
                await Task.Delay(50, ct);
            }
        }
    }

    private async Task HandleClientAsync(TcpClient client, CancellationToken ct)
    {
        using (client)
        {
            try
            {
                client.ReceiveTimeout = 2500;
                client.SendTimeout = 2500;
                using var stream = client.GetStream();
                using var reader = new StreamReader(stream, Encoding.UTF8, detectEncodingFromByteOrderMarks: false, bufferSize: 1024, leaveOpen: true);

                var requestLine = await reader.ReadLineAsync(ct);
                if (string.IsNullOrWhiteSpace(requestLine)) return;

                string? header;
                while (!string.IsNullOrEmpty(header = await reader.ReadLineAsync(ct))) { }

                var parts = requestLine.Split(' ');
                if (parts.Length < 2)
                {
                    await WriteResponseAsync(stream, 400, "application/json; charset=utf-8", "{\"ok\":false}", ct);
                    return;
                }

                string rawTarget = parts[1];
                string path = rawTarget;
                string rawQuery = string.Empty;
                var query = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);

                int qIdx = rawTarget.IndexOf('?');
                if (qIdx >= 0)
                {
                    path = rawTarget[..qIdx];
                    rawQuery = rawTarget[qIdx..];
                    string qs = rawTarget[(qIdx + 1)..];
                    foreach (var pair in qs.Split('&', StringSplitOptions.RemoveEmptyEntries))
                    {
                        var kv = pair.Split('=', 2);
                        string k = Uri.UnescapeDataString(kv[0]);
                        string v = kv.Length > 1 ? Uri.UnescapeDataString(kv[1]) : string.Empty;
                        query[k] = v;
                    }
                }

                // 1. Tablet Web Remote HTML UI
                if (path == "/" || string.Equals(path, "/index.html", StringComparison.OrdinalIgnoreCase))
                {
                    await WriteResponseAsync(stream, 200, "text/html; charset=utf-8", RemoteWebUi.Html, ct);
                    return;
                }

                // 2. Dual-Deck Proxy: /proxy/{1|2}/api/...
                if (path.StartsWith("/proxy/", StringComparison.OrdinalIgnoreCase))
                {
                    var rest = path["/proxy/".Length..];
                    int slash = rest.IndexOf('/');
                    if (slash > 0 && int.TryParse(rest[..slash], out int targetInst) && targetInst >= 1 && targetInst <= 8)
                    {
                        string innerPath = rest[slash..];
                        if (targetInst == _instanceNumber)
                        {
                            await DispatchLocalApiAsync(stream, innerPath, query, ct);
                            return;
                        }

                        int targetPort = BasePort + targetInst;
                        try
                        {
                            using var resp = await ProxyHttp.GetAsync($"http://127.0.0.1:{targetPort}{innerPath}{rawQuery}", ct);
                            string body = await resp.Content.ReadAsStringAsync(ct);
                            await WriteResponseAsync(stream, (int)resp.StatusCode, "application/json; charset=utf-8", body, ct);
                        }
                        catch
                        {
                            await WriteResponseAsync(stream, 200, "application/json; charset=utf-8",
                                $"{{\"instance\":{targetInst},\"connected\":false}}", ct);
                        }
                        return;
                    }
                }

                // 3. Direct Local API: /api/...
                if (path.StartsWith("/api/", StringComparison.OrdinalIgnoreCase))
                {
                    await DispatchLocalApiAsync(stream, path, query, ct);
                    return;
                }

                await WriteResponseAsync(stream, 404, "application/json; charset=utf-8", "{\"ok\":false,\"error\":\"not_found\"}", ct);
            }
            catch
            {
                // Ignore transient client disconnects
            }
        }
    }

    private async Task DispatchLocalApiAsync(NetworkStream stream, string path, Dictionary<string, string> query, CancellationToken ct)
    {
        if (string.Equals(path, "/api/status", StringComparison.OrdinalIgnoreCase))
        {
            var snap = _statusProvider();
            var json = JsonSerializer.Serialize(snap, JsonOpts);
            await WriteResponseAsync(stream, 200, "application/json; charset=utf-8", json, ct);
            return;
        }

        string cmd = path.StartsWith("/api/", StringComparison.OrdinalIgnoreCase)
            ? path["/api/".Length..].Trim('/').ToLowerInvariant()
            : string.Empty;

        bool handled = await _commandHandler(cmd, query);
        if (handled)
            await WriteResponseAsync(stream, 200, "application/json; charset=utf-8", "{\"ok\":true}", ct);
        else
            await WriteResponseAsync(stream, 404, "application/json; charset=utf-8", "{\"ok\":false,\"error\":\"unknown_command\"}", ct);
    }

    private static async Task WriteResponseAsync(NetworkStream stream, int statusCode, string contentType, string body, CancellationToken ct)
    {
        byte[] bodyBytes = Encoding.UTF8.GetBytes(body);
        string statusText = statusCode switch
        {
            200 => "OK",
            404 => "Not Found",
            _ => "Bad Request"
        };

        string headers =
            $"HTTP/1.1 {statusCode} {statusText}\r\n" +
            $"Content-Type: {contentType}\r\n" +
            $"Content-Length: {bodyBytes.Length}\r\n" +
            "Cache-Control: no-store\r\n" +
            "Access-Control-Allow-Origin: *\r\n" +
            "Connection: close\r\n\r\n";

        byte[] headerBytes = Encoding.ASCII.GetBytes(headers);
        await stream.WriteAsync(headerBytes, ct);
        await stream.WriteAsync(bodyBytes, ct);
        await stream.FlushAsync(ct);
    }

    public void Dispose()
    {
        IsRunning = false;
        IsLanBound = false;
        try { _cts.Cancel(); } catch { }
        try { _listener?.Stop(); } catch { }
        _cts.Dispose();
    }
}
