using System.Collections.Concurrent;
using System.Globalization;
using System.IO;
using System.Net.Http;
using System.Net.Sockets;
using System.Text;
using System.Text.Json;

namespace WaveDeckTouchPortalPlugin;

internal static class Program
{
    private const string PluginId = "wavedeck.tp.plugin";
    private const string TpHost = "127.0.0.1";
    private const int TpPort = 12136;
    private const int WaveDeckBasePort = 18400; // Instanz 1 = 18401, Instanz 2 = 18402

    private static readonly HttpClient Http = new() { Timeout = TimeSpan.FromMilliseconds(450) };
    private static readonly ConcurrentDictionary<string, string> LastStates = new(StringComparer.Ordinal);
    private static readonly ConcurrentDictionary<string, int> LastConnectorValues = new(StringComparer.Ordinal);
    private static readonly ConcurrentDictionary<string, string> ShortConnectorIds = new(StringComparer.Ordinal);

    private static readonly SemaphoreSlim SendLock = new(1, 1);
    private static volatile bool _shutdownRequested;
    private static StreamWriter? _tpWriter;

    private static async Task Main()
    {
        using var cts = new CancellationTokenSource();

        while (!_shutdownRequested && !cts.IsCancellationRequested)
        {
            try
            {
                await RunSessionAsync(cts.Token);
            }
            catch
            {
                // Touch Portal not running or restarted — retry cleanly
            }

            if (!_shutdownRequested)
                await Task.Delay(2000, cts.Token);
        }
    }

    private static async Task RunSessionAsync(CancellationToken ct)
    {
        using var client = new TcpClient();
        await client.ConnectAsync(TpHost, TpPort, ct);
        using var stream = client.GetStream();
        using var reader = new StreamReader(stream, Encoding.UTF8);
        using var writer = new StreamWriter(stream, new UTF8Encoding(false)) { AutoFlush = true, NewLine = "\n" };

        _tpWriter = writer;
        LastStates.Clear();
        LastConnectorValues.Clear();

        // Mandatory Touch Portal pair handshake
        await SendJsonAsync(new { type = "pair", id = PluginId }, ct);

        using var sessionCts = CancellationTokenSource.CreateLinkedTokenSource(ct);
        var pollTask = Task.Run(() => PollWaveDeckInstancesLoopAsync(sessionCts.Token), sessionCts.Token);

        try
        {
            string? line;
            while (!sessionCts.IsCancellationRequested && (line = await reader.ReadLineAsync(sessionCts.Token)) != null)
            {
                if (string.IsNullOrWhiteSpace(line)) continue;
                await HandleIncomingTpMessageAsync(line, sessionCts.Token);
            }
        }
        finally
        {
            sessionCts.Cancel();
            _tpWriter = null;
            try { await pollTask; } catch { }
        }
    }

    private static async Task HandleIncomingTpMessageAsync(string jsonLine, CancellationToken ct)
    {
        try
        {
            using var doc = JsonDocument.Parse(jsonLine);
            var root = doc.RootElement;
            if (!root.TryGetProperty("type", out var typeProp)) return;
            string type = typeProp.GetString() ?? string.Empty;

            switch (type)
            {
                case "closePlugin":
                    _shutdownRequested = true;
                    Environment.Exit(0);
                    break;

                case "action":
                    await HandleActionAsync(root, ct);
                    break;

                case "connectorChange":
                    await HandleConnectorChangeAsync(root, ct);
                    break;

                case "shortConnectorIdNotification":
                    if (root.TryGetProperty("connectorId", out var cid) &&
                        root.TryGetProperty("shortId", out var sid))
                    {
                        var full = cid.GetString();
                        var shortId = sid.GetString();
                        if (!string.IsNullOrEmpty(full) && !string.IsNullOrEmpty(shortId))
                            ShortConnectorIds[full] = shortId;
                    }
                    break;
            }
        }
        catch
        {
            // Ignore malformed messages
        }
    }

    private static Dictionary<string, string> ReadDataDict(JsonElement root)
    {
        var dict = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        if (root.TryGetProperty("data", out var dataArr) && dataArr.ValueKind == JsonValueKind.Array)
        {
            foreach (var item in dataArr.EnumerateArray())
            {
                string? id = item.TryGetProperty("id", out var idP) ? idP.GetString() : null;
                string? val = item.TryGetProperty("value", out var valP) ? valP.GetString() : null;
                if (!string.IsNullOrEmpty(id))
                    dict[id] = val ?? string.Empty;
            }
        }
        return dict;
    }

    private static int[] ResolveTargetInstances(string? selection) => selection switch
    {
        "Instanz 2" => [2],
        "Beide Instanzen" => [1, 2],
        _ => [1]
    };

    private static async Task HandleActionAsync(JsonElement root, CancellationToken ct)
    {
        string actionId = root.TryGetProperty("actionId", out var aid) ? (aid.GetString() ?? "") : "";
        var data = ReadDataDict(root);
        var targets = ResolveTargetInstances(data.GetValueOrDefault("wd_instance"));

        string? endpoint = null;

        switch (actionId)
        {
            case "wd_act_playpause":
                endpoint = "/api/playpause";
                break;

            case "wd_act_transport":
                endpoint = data.GetValueOrDefault("wd_transport_cmd") switch
                {
                    "Play" => "/api/play",
                    "Pause" => "/api/pause",
                    "Stopp" => "/api/stop",
                    "Nächster Titel" => "/api/next",
                    "Vorheriger Titel" => "/api/prev",
                    _ => "/api/playpause"
                };
                break;

            case "wd_act_crossfade":
            {
                string dur = data.GetValueOrDefault("wd_cf_dur") ?? "Aktuell";
                endpoint = ParseDurationSeconds(dur, out double secs)
                    ? $"/api/crossfade?seconds={secs.ToString("F1", CultureInfo.InvariantCulture)}"
                    : "/api/crossfade";
                break;
            }

            case "wd_act_fadeout":
            {
                string dur = data.GetValueOrDefault("wd_fo_dur") ?? "Aktuell";
                endpoint = ParseDurationSeconds(dur, out double secs)
                    ? $"/api/fadeout?seconds={secs.ToString("F1", CultureInfo.InvariantCulture)}"
                    : "/api/fadeout";
                break;
            }

            case "wd_act_moderation":
                endpoint = data.GetValueOrDefault("wd_mod_mode") switch
                {
                    "Reduziert (Moderation)" => "/api/moderation/on",
                    "Normal" => "/api/moderation/off",
                    _ => "/api/moderation/toggle"
                };
                break;

            case "wd_act_mute":
                endpoint = data.GetValueOrDefault("wd_mute_mode") switch
                {
                    "Stumm" => "/api/mute/on",
                    "Ton ein" => "/api/mute/off",
                    _ => "/api/mute/toggle"
                };
                break;

            case "wd_act_cue":
                endpoint = data.GetValueOrDefault("wd_cue_cmd") switch
                {
                    "Vorheriger Cue" => "/api/cue/prev",
                    "Zum Start-Cue" => "/api/cue/start",
                    "Cue hier setzen" => "/api/cue/add",
                    _ => "/api/cue/next"
                };
                break;

            case "wd_act_trackend":
                int mode = data.GetValueOrDefault("wd_trackend_mode") switch
                {
                    "Am Ende stoppen" => 1,
                    "Nächster (ohne Start)" => 2,
                    _ => 0
                };
                endpoint = $"/api/trackend?mode={mode}";
                break;

            case "wd_act_set_volume":
                if (double.TryParse(data.GetValueOrDefault("wd_vol_val"), NumberStyles.Float, CultureInfo.InvariantCulture, out var vol))
                    endpoint = $"/api/volume?value={Math.Clamp(vol, 0, 100).ToString("F0", CultureInfo.InvariantCulture)}";
                break;

            case "wd_act_set_times":
            {
                string which = data.GetValueOrDefault("wd_time_type") ?? "Crossfade";
                if (double.TryParse(data.GetValueOrDefault("wd_time_sec")?.Replace(',', '.'), NumberStyles.Float, CultureInfo.InvariantCulture, out var secs))
                {
                    endpoint = which == "Fade Out"
                        ? $"/api/fadeout-time?seconds={Math.Clamp(secs, 0.5, 20.0).ToString("F1", CultureInfo.InvariantCulture)}"
                        : $"/api/crossfade-time?seconds={Math.Clamp(secs, 0.5, 15.0).ToString("F1", CultureInfo.InvariantCulture)}";
                }
                break;
            }
        }

        if (endpoint != null)
        {
            foreach (int inst in targets)
                await SendToWaveDeckAsync(inst, endpoint, ct);
        }
    }

    private static async Task HandleConnectorChangeAsync(JsonElement root, CancellationToken ct)
    {
        string connectorId = root.TryGetProperty("connectorId", out var cid) ? (cid.GetString() ?? "") : "";
        int value = 0;
        if (root.TryGetProperty("value", out var vp))
        {
            if (vp.ValueKind == JsonValueKind.Number) value = vp.GetInt32();
            else if (vp.ValueKind == JsonValueKind.String) int.TryParse(vp.GetString(), out value);
        }

        var data = ReadDataDict(root);
        var targets = ResolveTargetInstances(data.GetValueOrDefault("wd_conn_instance"));
        value = Math.Clamp(value, 0, 100);

        if (connectorId == "wd_conn_volume")
        {
            foreach (int inst in targets)
                await SendToWaveDeckAsync(inst, $"/api/volume?value={value}", ct);
        }
        else if (connectorId == "wd_conn_gain")
        {
            // Map 0..100 slider -> -18.0 .. +12.0 dB (60 = 0.0 dB)
            double db = -18.0 + (value / 100.0) * 30.0;
            foreach (int inst in targets)
                await SendToWaveDeckAsync(inst, $"/api/gain?db={db.ToString("F1", CultureInfo.InvariantCulture)}", ct);
        }
    }

    private static bool ParseDurationSeconds(string text, out double seconds)
    {
        seconds = 0;
        if (string.IsNullOrWhiteSpace(text) || text.StartsWith("Aktuell", StringComparison.OrdinalIgnoreCase))
            return false;
        string cleaned = text.Replace("s", "", StringComparison.OrdinalIgnoreCase).Replace(',', '.').Trim();
        return double.TryParse(cleaned, NumberStyles.Float, CultureInfo.InvariantCulture, out seconds);
    }

    private static async Task SendToWaveDeckAsync(int instance, string endpoint, CancellationToken ct)
    {
        int port = WaveDeckBasePort + instance;
        try
        {
            using var resp = await Http.GetAsync($"http://127.0.0.1:{port}{endpoint}", ct);
        }
        catch
        {
            // Instance offline
        }
    }

    private static async Task PollWaveDeckInstancesLoopAsync(CancellationToken ct)
    {
        while (!ct.IsCancellationRequested)
        {
            await PollSingleInstanceAsync(1, ct);
            await PollSingleInstanceAsync(2, ct);
            await Task.Delay(250, ct);
        }
    }

    private static async Task PollSingleInstanceAsync(int instance, CancellationToken ct)
    {
        string prefix = $"wd_i{instance}_";
        int port = WaveDeckBasePort + instance;

        try
        {
            var json = await Http.GetStringAsync($"http://127.0.0.1:{port}/api/status", ct);
            using var doc = JsonDocument.Parse(json);
            var r = doc.RootElement;

            bool isPlaying = GetBool(r, "isPlaying");
            bool isFading = GetBool(r, "isFadingOut");
            bool isMod = GetBool(r, "isModeration");
            bool isMuted = GetBool(r, "isMuted");
            int volume = GetInt(r, "volume");
            double gainDb = GetDouble(r, "gainDb");
            double remSecs = GetDouble(r, "remainingSeconds");
            string currentDisplay = GetString(r, "currentDisplay", "Kein Track");
            string remainingDisplay = GetString(r, "remainingDisplay", "-00:00");
            string nextTitle = GetString(r, "nextTitle", "—");
            string plRem = GetString(r, "playlistRemainingDisplay", "00:00");
            string cueName = GetString(r, "activeCueName", "—");
            string cueTime = GetString(r, "activeCueTime", "00:00.0");
            string trackEnd = GetString(r, "trackEndAction", "AutoPlayNext") switch
            {
                "StopAtEnd" => "Am Ende stoppen",
                "LoadNextPaused" => "Nächster (Pause)",
                _ => "Nächsten abspielen"
            };

            string remWarn = "Normal";
            if (isPlaying && remSecs > 0 && remSecs <= 10.0) remWarn = "Kritisch (<10s)";
            else if (isPlaying && remSecs > 0 && remSecs <= 20.0) remWarn = "Warnung (<20s)";

            await PushStateIfChangedAsync(prefix + "connected", "Verbunden", ct);
            await PushStateIfChangedAsync(prefix + "play_state", isPlaying ? "Spielt" : "Pausiert", ct);
            await PushStateIfChangedAsync(prefix + "moderation_state", isMod ? "Aktiv" : "Normal", ct);
            await PushStateIfChangedAsync(prefix + "fadeout_state", isFading ? "Aktiv" : "Aus", ct);
            await PushStateIfChangedAsync(prefix + "mute_state", isMuted ? "Stumm" : "Ton ein", ct);
            await PushStateIfChangedAsync(prefix + "current_track", currentDisplay, ct);
            await PushStateIfChangedAsync(prefix + "remaining_time", remainingDisplay, ct);
            await PushStateIfChangedAsync(prefix + "remaining_warning", remWarn, ct);
            await PushStateIfChangedAsync(prefix + "next_track", nextTitle, ct);
            await PushStateIfChangedAsync(prefix + "playlist_remaining", plRem, ct);
            await PushStateIfChangedAsync(prefix + "active_cue", cueName == "—" ? "—" : $"{cueName} ({cueTime})", ct);
            await PushStateIfChangedAsync(prefix + "volume", volume.ToString(CultureInfo.InvariantCulture), ct);
            await PushStateIfChangedAsync(prefix + "trackend_mode", trackEnd, ct);

            // Bi-directional Connector slider sync
            string instLabel = $"Instanz {instance}";
            await PushConnectorIfChangedAsync($"pc_{PluginId}_wd_conn_volume|wd_conn_instance={instLabel}", Math.Clamp(volume, 0, 100), ct);
            int gainPct = Math.Clamp((int)Math.Round(((gainDb + 18.0) / 30.0) * 100.0), 0, 100);
            await PushConnectorIfChangedAsync($"pc_{PluginId}_wd_conn_gain|wd_conn_instance={instLabel}", gainPct, ct);
        }
        catch
        {
            await PushStateIfChangedAsync(prefix + "connected", "Getrennt", ct);
            await PushStateIfChangedAsync(prefix + "play_state", "Pausiert", ct);
            await PushStateIfChangedAsync(prefix + "moderation_state", "Normal", ct);
            await PushStateIfChangedAsync(prefix + "fadeout_state", "Aus", ct);
            await PushStateIfChangedAsync(prefix + "remaining_warning", "Normal", ct);
            await PushStateIfChangedAsync(prefix + "remaining_time", "-00:00", ct);
        }
    }

    private static async Task PushStateIfChangedAsync(string stateId, string value, CancellationToken ct)
    {
        if (LastStates.TryGetValue(stateId, out var prev) && prev == value)
            return;

        LastStates[stateId] = value;
        await SendJsonAsync(new { type = "stateUpdate", id = stateId, value }, ct);
    }

    private static async Task PushConnectorIfChangedAsync(string fullConnectorId, int value, CancellationToken ct)
    {
        if (LastConnectorValues.TryGetValue(fullConnectorId, out var prev) && prev == value)
            return;

        LastConnectorValues[fullConnectorId] = value;
        if (ShortConnectorIds.TryGetValue(fullConnectorId, out var shortId))
            await SendJsonAsync(new { type = "connectorUpdate", shortId, value }, ct);
        else
            await SendJsonAsync(new { type = "connectorUpdate", connectorId = fullConnectorId, value }, ct);
    }

    private static async Task SendJsonAsync(object payload, CancellationToken ct)
    {
        var writer = _tpWriter;
        if (writer == null) return;

        string json = JsonSerializer.Serialize(payload);
        await SendLock.WaitAsync(ct);
        try
        {
            await writer.WriteLineAsync(json);
        }
        finally
        {
            SendLock.Release();
        }
    }

    private static bool GetBool(JsonElement r, string prop)
        => r.TryGetProperty(prop, out var p) && p.ValueKind == JsonValueKind.True;

    private static int GetInt(JsonElement r, string prop)
        => r.TryGetProperty(prop, out var p) && p.TryGetInt32(out var v) ? v : 0;

    private static double GetDouble(JsonElement r, string prop)
        => r.TryGetProperty(prop, out var p) && p.TryGetDouble(out var v) ? v : 0.0;

    private static string GetString(JsonElement r, string prop, string fallback)
        => r.TryGetProperty(prop, out var p) ? (p.GetString() ?? fallback) : fallback;
}
