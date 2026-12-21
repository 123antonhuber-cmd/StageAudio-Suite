using System.Net.Http;
using System.Text;
using System.Text.Json;

namespace WaveDeck.Services;

public sealed record StageLightSceneItem(string Id, string Name, string Category)
{
    public string DisplayName => string.IsNullOrWhiteSpace(Category) ? Name : $"{Name} [{Category}]";
    public override string ToString() => DisplayName;
}

/// <summary>
/// Lightweight HTTP client for StageLight (default http://127.0.0.1:8090):
/// - GET  /api/status  -> connectivity check
/// - GET  /api/scenes  -> scene library listing
/// - POST /api/scene   -> activate scene with explicit fadeMs
/// All network failures are caught and returned as result tuples.
/// </summary>
public sealed class StageLightClient : IDisposable
{
    public const string DefaultHost = "127.0.0.1";
    public const int DefaultPort = 8090;
    public const string DefaultSetStartSceneId = "dmxc3_21_song_setstart";
    public const string DefaultPauseSceneId = "dmxc3_20_song_setpause";

    public static readonly IReadOnlyList<StageLightSceneItem> DefaultFallbackScenes =
    [
        new(DefaultSetStartSceneId, "21 Song Setstart", "dmxc3_song"),
        new(DefaultPauseSceneId, "20 Song Setpause", "dmxc3_song"),
        new("pause_warm", "Pause / Ansage Warm", "pause"),
        new("auto_start_warm", "Auto-Start Grundlicht", "base_pause"),
        new("dmxc3_setpause_blau", "Setpause blau", "dmxc3_song")
    ];

    private readonly HttpClient _http;
    private bool _disposed;

    public StageLightClient(TimeSpan? timeout = null)
    {
        _http = new HttpClient
        {
            Timeout = timeout ?? TimeSpan.FromMilliseconds(1500)
        };
    }

    private static string BuildBaseUrl(string host, int port)
    {
        string cleanHost = string.IsNullOrWhiteSpace(host) ? DefaultHost : host.Trim();
        int cleanPort = port is >= 1 and <= 65535 ? port : DefaultPort;
        return $"http://{cleanHost}:{cleanPort}";
    }

    public async Task<(bool Connected, string? Error)> CheckStatusAsync(
        string host,
        int port,
        CancellationToken ct = default)
    {
        try
        {
            string url = $"{BuildBaseUrl(host, port)}/api/status";
            using var resp = await _http.GetAsync(url, ct).ConfigureAwait(false);
            if (!resp.IsSuccessStatusCode)
                return (false, $"HTTP {(int)resp.StatusCode} {resp.ReasonPhrase}".Trim());

            return (true, null);
        }
        catch (OperationCanceledException) when (!ct.IsCancellationRequested)
        {
            return (false, "Zeitüberschreitung bei StageLight-Verbindung.");
        }
        catch (Exception ex)
        {
            return (false, ex.Message);
        }
    }

    public async Task<(bool Connected, List<StageLightSceneItem> Scenes, string? Error)> FetchScenesAsync(
        string host,
        int port,
        CancellationToken ct = default)
    {
        try
        {
            string url = $"{BuildBaseUrl(host, port)}/api/scenes";
            using var resp = await _http.GetAsync(url, ct).ConfigureAwait(false);
            if (!resp.IsSuccessStatusCode)
                return (false, [], $"HTTP {(int)resp.StatusCode} {resp.ReasonPhrase}".Trim());

            string json = await resp.Content.ReadAsStringAsync(ct).ConfigureAwait(false);
            var scenes = ParseScenesJson(json);
            return (true, scenes, null);
        }
        catch (OperationCanceledException) when (!ct.IsCancellationRequested)
        {
            return (false, [], "Zeitüberschreitung beim Laden der StageLight-Szenen.");
        }
        catch (Exception ex)
        {
            return (false, [], ex.Message);
        }
    }

    public async Task<(bool Ok, string? Error)> ActivateSceneAsync(
        string host,
        int port,
        string sceneId,
        int fadeMs,
        CancellationToken ct = default)
    {
        if (string.IsNullOrWhiteSpace(sceneId))
            return (false, "Keine StageLight-Szene ausgewählt.");

        try
        {
            string url = $"{BuildBaseUrl(host, port)}/api/scene";
            var payload = new
            {
                action = "activate",
                sceneId = sceneId.Trim(),
                fadeMs = Math.Clamp(fadeMs, 0, 30000)
            };

            string body = JsonSerializer.Serialize(payload);
            using var content = new StringContent(body, Encoding.UTF8, "application/json");
            using var resp = await _http.PostAsync(url, content, ct).ConfigureAwait(false);

            if (!resp.IsSuccessStatusCode)
            {
                string errText = await resp.Content.ReadAsStringAsync(ct).ConfigureAwait(false);
                if (!string.IsNullOrWhiteSpace(errText))
                {
                    try
                    {
                        using var doc = JsonDocument.Parse(errText);
                        if (TryGetPropertyIgnoreCase(doc.RootElement, "error", out var errProp) &&
                            errProp.ValueKind == JsonValueKind.String)
                        {
                            return (false, errProp.GetString());
                        }
                    }
                    catch
                    {
                        // Keep HTTP status fallback
                    }
                }
                return (false, $"HTTP {(int)resp.StatusCode} {resp.ReasonPhrase}".Trim());
            }

            return (true, null);
        }
        catch (OperationCanceledException) when (!ct.IsCancellationRequested)
        {
            return (false, "Zeitüberschreitung beim Senden an StageLight.");
        }
        catch (Exception ex)
        {
            return (false, ex.Message);
        }
    }

    public static List<StageLightSceneItem> ParseScenesJson(string json)
    {
        var result = new List<StageLightSceneItem>();
        if (string.IsNullOrWhiteSpace(json))
            return result;

        using var doc = JsonDocument.Parse(json);
        var root = doc.RootElement;

        JsonElement arrayEl;
        if (root.ValueKind == JsonValueKind.Array)
        {
            arrayEl = root;
        }
        else if (root.ValueKind == JsonValueKind.Object &&
                 TryGetPropertyIgnoreCase(root, "scenes", out var scenesProp) &&
                 scenesProp.ValueKind == JsonValueKind.Array)
        {
            arrayEl = scenesProp;
        }
        else
        {
            return result;
        }

        foreach (var el in arrayEl.EnumerateArray())
        {
            if (el.ValueKind != JsonValueKind.Object) continue;
            string id = TryGetStringIgnoreCase(el, "id");
            if (string.IsNullOrWhiteSpace(id)) continue;

            string name = TryGetStringIgnoreCase(el, "name");
            if (string.IsNullOrWhiteSpace(name)) name = id;
            string category = TryGetStringIgnoreCase(el, "category");

            result.Add(new StageLightSceneItem(id, name, category));
        }

        return result;
    }

    private static bool TryGetPropertyIgnoreCase(JsonElement obj, string name, out JsonElement value)
    {
        if (obj.TryGetProperty(name, out value))
            return true;

        foreach (var prop in obj.EnumerateObject())
        {
            if (string.Equals(prop.Name, name, StringComparison.OrdinalIgnoreCase))
            {
                value = prop.Value;
                return true;
            }
        }

        value = default;
        return false;
    }

    private static string TryGetStringIgnoreCase(JsonElement obj, string name)
    {
        if (TryGetPropertyIgnoreCase(obj, name, out var prop) && prop.ValueKind == JsonValueKind.String)
            return prop.GetString() ?? string.Empty;
        return string.Empty;
    }

    public void Dispose()
    {
        if (_disposed) return;
        _disposed = true;
        _http.Dispose();
    }
}
