using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Text.Json;
using WaveDeck.Models;
using WaveDeck.Services;

int passed = 0;
int failed = 0;

async Task RunTest(string name, Func<Task> body)
{
    try
    {
        await body();
        Console.WriteLine($"[PASS] {name}");
        passed++;
    }
    catch (Exception ex)
    {
        Console.WriteLine($"[FAIL] {name}: {ex.Message}");
        failed++;
    }
}

void Assert(bool condition, string message)
{
    if (!condition)
        throw new InvalidOperationException(message);
}

await RunTest("AppSettings StageLight defaults & JSON roundtrip", () =>
{
    var s = new AppSettings();
    Assert(s.StageLightEnabled, "StageLightEnabled default should be true");
    Assert(s.StageLightHost == "127.0.0.1", $"Unexpected host: {s.StageLightHost}");
    Assert(s.StageLightPort == 8090, $"Unexpected port: {s.StageLightPort}");
    Assert(s.StageLightSetStartSceneId == "dmxc3_21_song_setstart", $"Unexpected setStart scene: {s.StageLightSetStartSceneId}");
    Assert(s.StageLightPauseSceneId == "dmxc3_20_song_setpause", $"Unexpected pause scene: {s.StageLightPauseSceneId}");
    Assert(Math.Abs(s.StageLightTransitionSeconds - 4.0) < 0.001, $"Unexpected transition seconds: {s.StageLightTransitionSeconds}");

    s.WindowLeft = 100;
    s.WindowTop = 100;
    s.TransportFloatLeft = 150;
    s.TransportFloatTop = 150;
    s.StageLightHost = "192.168.1.50";
    s.StageLightPort = 9090;
    s.StageLightSetStartSceneId = "auto_start_warm";
    s.StageLightPauseSceneId = "pause_warm";
    s.StageLightTransitionSeconds = 6.5;

    string json = JsonSerializer.Serialize(s);
    var loaded = JsonSerializer.Deserialize<AppSettings>(json);
    Assert(loaded != null, "Deserialized settings should not be null");
    Assert(loaded!.StageLightHost == "192.168.1.50", "Host roundtrip mismatch");
    Assert(loaded.StageLightPort == 9090, "Port roundtrip mismatch");
    Assert(loaded.StageLightSetStartSceneId == "auto_start_warm", "SetStartScene roundtrip mismatch");
    Assert(loaded.StageLightPauseSceneId == "pause_warm", "PauseScene roundtrip mismatch");
    Assert(Math.Abs(loaded.StageLightTransitionSeconds - 6.5) < 0.001, "TransitionSeconds roundtrip mismatch");
    return Task.CompletedTask;
});

await RunTest("AppSettings Dock layout defaults & JSON roundtrip", () =>
{
    var s = new AppSettings();
    Assert(s.DockShowRemainingTime, "DockShowRemainingTime default should be true");
    Assert(s.DockShowCurrentTrack, "DockShowCurrentTrack default should be true");
    Assert(s.DockShowNextTrack, "DockShowNextTrack default should be true");
    Assert(s.DockShowPlayPause, "DockShowPlayPause default should be true");
    Assert(s.DockShowCrossfade, "DockShowCrossfade default should be true");
    Assert(s.DockShowFadeOut, "DockShowFadeOut default should be true");
    Assert(s.DockShowModeration, "DockShowModeration default should be true");
    Assert(s.DockShowPauseEnd, "DockShowPauseEnd default should be true");
    Assert(s.DockShowSetEnd, "DockShowSetEnd default should be true");
    Assert(s.DockShowStageLightConfig, "DockShowStageLightConfig default should be true");
    Assert(!s.DockShowUtilityBar, "DockShowUtilityBar default should be false for compact dock");
    Assert(s.DockHeroColumns == 0, $"Unexpected DockHeroColumns default: {s.DockHeroColumns}");

    s.WindowLeft = 100;
    s.WindowTop = 100;
    s.TransportFloatLeft = 150;
    s.TransportFloatTop = 150;
    s.DockShowNextTrack = false;
    s.DockShowCrossfade = false;
    s.DockShowModeration = false;
    s.DockShowUtilityBar = true;
    s.DockHeroColumns = 2;

    string json = JsonSerializer.Serialize(s);
    var loaded = JsonSerializer.Deserialize<AppSettings>(json);
    Assert(loaded != null, "Deserialized dock settings should not be null");
    Assert(!loaded!.DockShowNextTrack, "DockShowNextTrack roundtrip mismatch");
    Assert(!loaded.DockShowCrossfade, "DockShowCrossfade roundtrip mismatch");
    Assert(!loaded.DockShowModeration, "DockShowModeration roundtrip mismatch");
    Assert(loaded.DockShowUtilityBar, "DockShowUtilityBar roundtrip mismatch");
    Assert(loaded.DockHeroColumns == 2, "DockHeroColumns roundtrip mismatch");
    return Task.CompletedTask;
});

await RunTest("StageLightClient mock HTTP: status, scenes, activate", async () =>
{
    using var listener = new TcpListener(IPAddress.Loopback, 0);
    listener.Start();
    int port = ((IPEndPoint)listener.LocalEndpoint).Port;

    string? lastPostPath = null;
    string? lastPostBody = null;

    using var cts = new CancellationTokenSource();
    var serverTask = Task.Run(async () =>
    {
        while (!cts.IsCancellationRequested)
        {
            TcpClient client;
            try
            {
                client = await listener.AcceptTcpClientAsync(cts.Token);
            }
            catch (OperationCanceledException) { break; }
            catch (ObjectDisposedException) { break; }

            using (client)
            using (var stream = client.GetStream())
            {
                var buffer = new byte[16384];
                int totalRead = 0;
                int headerEnd = -1;
                while (totalRead < buffer.Length)
                {
                    int n = await stream.ReadAsync(buffer.AsMemory(totalRead, buffer.Length - totalRead), cts.Token);
                    if (n <= 0) break;
                    totalRead += n;
                    string textSoFar = Encoding.UTF8.GetString(buffer, 0, totalRead);
                    headerEnd = textSoFar.IndexOf("\r\n\r\n", StringComparison.Ordinal);
                    if (headerEnd >= 0) break;
                }

                if (headerEnd < 0) continue;

                string raw = Encoding.UTF8.GetString(buffer, 0, totalRead);
                string headersPart = raw[..headerEnd];
                string[] lines = headersPart.Split("\r\n");
                string[] reqLine = lines[0].Split(' ');
                string method = reqLine.Length > 0 ? reqLine[0] : "";
                string path = reqLine.Length > 1 ? reqLine[1] : "";

                int contentLen = 0;
                foreach (string line in lines.Skip(1))
                {
                    if (line.StartsWith("Content-Length:", StringComparison.OrdinalIgnoreCase) &&
                        int.TryParse(line["Content-Length:".Length..].Trim(), out int len))
                    {
                        contentLen = len;
                    }
                }

                int bodyStartByteIndex = Encoding.UTF8.GetByteCount(raw[..(headerEnd + 4)]);
                int bodyBytesRead = totalRead - bodyStartByteIndex;
                while (bodyBytesRead < contentLen && totalRead < buffer.Length)
                {
                    int n = await stream.ReadAsync(buffer.AsMemory(totalRead, buffer.Length - totalRead), cts.Token);
                    if (n <= 0) break;
                    totalRead += n;
                    bodyBytesRead += n;
                }

                string body = contentLen > 0
                    ? Encoding.UTF8.GetString(buffer, bodyStartByteIndex, Math.Min(contentLen, bodyBytesRead))
                    : string.Empty;

                string respJson;
                int statusCode = 200;
                string statusText = "OK";

                if (method == "GET" && path == "/api/status")
                {
                    respJson = """{"type":"state_snapshot","version":"1.0.0","engine":{"running":true}}""";
                }
                else if (method == "GET" && path == "/api/scenes")
                {
                    respJson = """
                    {
                      "type": "scene_library",
                      "version": 1,
                      "scenes": [
                        { "id": "dmxc3_20_song_setpause", "name": "20 Song Setpause", "category": "dmxc3_song" },
                        { "id": "dmxc3_21_song_setstart", "name": "21 Song Setstart", "category": "dmxc3_song" },
                        { "id": "pause_warm", "name": "Pause / Ansage Warm", "category": "pause" }
                      ]
                    }
                    """;
                }
                else if (method == "POST" && path == "/api/scene")
                {
                    lastPostPath = path;
                    lastPostBody = body;
                    respJson = """{"ok":true,"type":"state_snapshot"}""";
                }
                else
                {
                    statusCode = 404;
                    statusText = "Not Found";
                    respJson = """{"ok":false,"error":"Not found"}""";
                }

                byte[] respBytes = Encoding.UTF8.GetBytes(respJson);
                string header = $"HTTP/1.1 {statusCode} {statusText}\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: {respBytes.Length}\r\nConnection: close\r\n\r\n";
                byte[] headerBytes = Encoding.ASCII.GetBytes(header);
                await stream.WriteAsync(headerBytes, cts.Token);
                await stream.WriteAsync(respBytes, cts.Token);
            }
        }
    });

    try
    {
        using var client = new StageLightClient(TimeSpan.FromSeconds(2));

        var (connected, statusErr) = await client.CheckStatusAsync("127.0.0.1", port);
        Assert(connected && statusErr == null, $"CheckStatusAsync failed: {statusErr}");

        var (scenesOk, scenes, scenesErr) = await client.FetchScenesAsync("127.0.0.1", port);
        Assert(scenesOk && scenesErr == null, $"FetchScenesAsync failed: {scenesErr}");
        Assert(scenes.Count == 3, $"Expected 3 scenes, got {scenes.Count}");
        Assert(scenes.Any(s => s.Id == "dmxc3_21_song_setstart" && s.Name == "21 Song Setstart"), "Missing setstart scene");
        Assert(scenes.Any(s => s.Id == "dmxc3_20_song_setpause" && s.Name == "20 Song Setpause"), "Missing setpause scene");

        var (actOk, actErr) = await client.ActivateSceneAsync("127.0.0.1", port, "dmxc3_21_song_setstart", 4500);
        Assert(actOk && actErr == null, $"ActivateSceneAsync failed: {actErr}");
        Assert(lastPostPath == "/api/scene", $"Expected POST /api/scene, got {lastPostPath}");
        Assert(!string.IsNullOrEmpty(lastPostBody), "POST body was empty");

        using var doc = JsonDocument.Parse(lastPostBody!);
        Assert(doc.RootElement.GetProperty("action").GetString() == "activate", "action != activate");
        Assert(doc.RootElement.GetProperty("sceneId").GetString() == "dmxc3_21_song_setstart", "sceneId mismatch");
        Assert(doc.RootElement.GetProperty("fadeMs").GetInt32() == 4500, "fadeMs mismatch");
    }
    finally
    {
        cts.Cancel();
        listener.Stop();
        try { await serverTask; } catch { }
    }
});

await RunTest("StageLightClient offline fallback returns error without throwing", async () =>
{
    int closedPort;
    using (var temp = new TcpListener(IPAddress.Loopback, 0))
    {
        temp.Start();
        closedPort = ((IPEndPoint)temp.LocalEndpoint).Port;
    }

    using var client = new StageLightClient(TimeSpan.FromMilliseconds(500));
    var (connected, err) = await client.CheckStatusAsync("127.0.0.1", closedPort);
    Assert(!connected, "Closed port should report disconnected");
    Assert(!string.IsNullOrWhiteSpace(err), "Closed port should populate error message");

    var (actOk, actErr) = await client.ActivateSceneAsync("127.0.0.1", closedPort, "dmxc3_21_song_setstart", 4000);
    Assert(!actOk, "Closed port activate should return false");
    Assert(!string.IsNullOrWhiteSpace(actErr), "Closed port activate should populate error message");
});

await RunTest("TransportBarControl repeated undock/redock keeps all controls visible without Visual-parent errors", () =>
{
    Exception? staError = null;
    var thread = new Thread(() =>
    {
        try
        {
            var bar = new WaveDeck.Controls.TransportBarControl();
            var settings = new AppSettings
            {
                DockShowUtilityBar = false,
                DockShowStageLightConfig = true,
                DockShowCrossfade = false,
                DockShowModeration = false,
                DockHeroColumns = 2
            };

            bar.ApplyDockLayoutConfig(settings);

            // Cycle 1: undock (utility hidden) -> redock
            bar.IsUndocked = true;
            bar.IsUndocked = false;

            var utilityPanel = (System.Windows.FrameworkElement)bar.FindName("DockedUtilityPanel");
            var dockBtn = (System.Windows.FrameworkElement)bar.FindName("DockToggleButton");
            var scaleBorder = (System.Windows.FrameworkElement)bar.FindName("ScaleControlBorder");
            var playGroup = (System.Windows.FrameworkElement)bar.FindName("PlayPauseGroup");
            var pauseEndBtn = (System.Windows.FrameworkElement)bar.FindName("PauseEndButton");
            var setEndBtn = (System.Windows.FrameworkElement)bar.FindName("SetEndButton");

            Assert(utilityPanel.Visibility == System.Windows.Visibility.Visible, "DockedUtilityPanel must be Visible after redock (cycle 1)");
            Assert(dockBtn.Visibility == System.Windows.Visibility.Visible, "DockToggleButton must be Visible after redock (cycle 1)");
            Assert(scaleBorder.Visibility == System.Windows.Visibility.Visible, "ScaleControlBorder must be Visible after redock (cycle 1)");
            Assert(playGroup.Visibility == System.Windows.Visibility.Visible, "PlayPauseGroup must be Visible after redock (cycle 1)");
            Assert(pauseEndBtn.Visibility == System.Windows.Visibility.Visible, "PauseEndButton must be Visible after redock (cycle 1)");
            Assert(setEndBtn.Visibility == System.Windows.Visibility.Visible, "SetEndButton must be Visible after redock (cycle 1)");

            // Cycle 2: undock (utility shown) -> redock -> narrow compact width -> undock -> redock
            settings.DockShowUtilityBar = true;
            bar.IsUndocked = true;
            bar.ApplyDockLayoutConfig(settings);
            bar.IsUndocked = false;
            Assert(utilityPanel.Visibility == System.Windows.Visibility.Visible, "DockedUtilityPanel must be Visible after redock (cycle 2)");
            Assert(dockBtn.Visibility == System.Windows.Visibility.Visible, "DockToggleButton must be Visible after redock (cycle 2)");

            // Force compact two-row docked placement via reflection-safe layout call
            var compactHost = (System.Windows.Controls.Panel)bar.FindName("CompactUtilityHost");
            Assert(compactHost != null, "CompactUtilityHost Panel should exist");

            settings.DockShowUtilityBar = false;
            bar.IsUndocked = true;
            bar.ApplyDockLayoutConfig(settings);
            bar.IsUndocked = false;
            Assert(utilityPanel.Visibility == System.Windows.Visibility.Visible, "DockedUtilityPanel must be Visible after redock (cycle 3)");
            Assert(dockBtn.Visibility == System.Windows.Visibility.Visible, "DockToggleButton must be Visible after redock (cycle 3)");
        }
        catch (Exception ex)
        {
            staError = ex;
        }
    });
    thread.SetApartmentState(ApartmentState.STA);
    thread.Start();
    thread.Join();

    if (staError != null)
        throw staError;

    return Task.CompletedTask;
});

await RunTest("RemoteWebUi contains collapsible Pause/Set Ende section and StageLight snapshot serializes", () =>
{
    Assert(RemoteWebUi.Html.Contains("/api/stagelight/pause-end", StringComparison.Ordinal), "Missing /api/stagelight/pause-end in RemoteWebUi.Html");
    Assert(RemoteWebUi.Html.Contains("/api/stagelight/set-end", StringComparison.Ordinal), "Missing /api/stagelight/set-end in RemoteWebUi.Html");
    Assert(RemoteWebUi.Html.Contains("/api/stagelight/transition?seconds=", StringComparison.Ordinal), "Missing /api/stagelight/transition in RemoteWebUi.Html");
    Assert(RemoteWebUi.Html.Contains("d${id}-sl-body", StringComparison.Ordinal), "Missing collapsible sl section body");
    Assert(RemoteWebUi.Html.Contains("toggleSection(${id},'sl')", StringComparison.Ordinal), "Missing sl section toggle");

    var snap = new RemoteStatusSnapshot
    {
        Instance = 1,
        StageLightConnected = true,
        StageLightTransitionSeconds = 6.0,
        StageLightSetStartScene = "dmxc3_21_song_setstart",
        StageLightPauseScene = "dmxc3_20_song_setpause"
    };
    string json = JsonSerializer.Serialize(snap, new JsonSerializerOptions { PropertyNamingPolicy = JsonNamingPolicy.CamelCase });
    Assert(json.Contains("\"stageLightConnected\":true", StringComparison.Ordinal), "Missing stageLightConnected in snapshot JSON");
    Assert(json.Contains("\"stageLightTransitionSeconds\":6", StringComparison.Ordinal), "Missing stageLightTransitionSeconds in snapshot JSON");
    Assert(json.Contains("\"stageLightSetStartScene\":\"dmxc3_21_song_setstart\"", StringComparison.Ordinal), "Missing stageLightSetStartScene in snapshot JSON");
    Assert(json.Contains("\"stageLightPauseScene\":\"dmxc3_20_song_setpause\"", StringComparison.Ordinal), "Missing stageLightPauseScene in snapshot JSON");
    return Task.CompletedTask;
});

Console.WriteLine($"WaveDeckTests finished: {passed} passed, {failed} failed.");
return failed == 0 ? 0 : 1;
