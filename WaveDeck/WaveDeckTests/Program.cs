using System.IO;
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

await RunTest("PlaylistReorderHelper moves single and multiple items accurately", () =>
{
    List<string> MakeList() => ["A", "B", "C", "D", "E"];

    // Single item forward (B before E -> index 4 means after D, so final index 3)
    var l1 = MakeList();
    var r1 = PlaylistReorderHelper.MoveItemsToIndex(l1, [l1[1]], 4);
    Assert(r1.Changed && r1.NewStartIndex == 3 && r1.MovedCount == 1, $"Unexpected r1: {r1}");
    Assert(string.Join(",", l1) == "A,C,D,B,E", $"Unexpected l1: {string.Join(",", l1)}");

    // Single item to very end (insertBeforeIndex == list.Count)
    var l2 = MakeList();
    var r2 = PlaylistReorderHelper.MoveItemsToIndex(l2, [l2[0]], l2.Count);
    Assert(r2.Changed && r2.NewStartIndex == 4 && r2.MovedCount == 1, $"Unexpected r2: {r2}");
    Assert(string.Join(",", l2) == "B,C,D,E,A", $"Unexpected l2: {string.Join(",", l2)}");

    // Single item backward
    var l3 = MakeList();
    var r3 = PlaylistReorderHelper.MoveItemsToIndex(l3, [l3[4]], 1);
    Assert(r3.Changed && r3.NewStartIndex == 1 && r3.MovedCount == 1, $"Unexpected r3: {r3}");
    Assert(string.Join(",", l3) == "A,E,B,C,D", $"Unexpected l3: {string.Join(",", l3)}");

    // No-op when dropped before itself or immediately after itself
    var l4 = MakeList();
    var r4a = PlaylistReorderHelper.MoveItemsToIndex(l4, [l4[2]], 2);
    var r4b = PlaylistReorderHelper.MoveItemsToIndex(l4, [l4[2]], 3);
    Assert(!r4a.Changed && !r4b.Changed, "Dropping item at its own position should be a no-op");
    Assert(string.Join(",", l4) == "A,B,C,D,E", "List changed on no-op");

    // Multi-item non-contiguous drag preserving relative order
    var l5 = MakeList();
    var r5 = PlaylistReorderHelper.MoveItemsToIndex(l5, [l5[4], l5[1]], 3);
    Assert(r5.Changed && r5.NewStartIndex == 2 && r5.MovedCount == 2, $"Unexpected r5: {r5}");
    Assert(string.Join(",", l5) == "A,C,B,E,D", $"Unexpected l5: {string.Join(",", l5)}");

    // MoveItemsByOffset up & down with boundary clamping & non-contiguous selection
    var l6 = MakeList();
    var r6up = PlaylistReorderHelper.MoveItemsByOffset(l6, [l6[0], l6[2]], -1);
    Assert(r6up.Changed, "Expected non-contiguous move up to change list");
    Assert(string.Join(",", l6) == "A,C,B,D,E", $"Unexpected l6 up: {string.Join(",", l6)}");

    var r6down = PlaylistReorderHelper.MoveItemsByOffset(l6, [l6[1], l6[4]], +1);
    Assert(r6down.Changed, "Expected non-contiguous move down to change list");
    Assert(string.Join(",", l6) == "A,B,C,D,E", $"Unexpected l6 down: {string.Join(",", l6)}");

    // MoveItemsToTop / MoveItemsToBottom
    var l7 = MakeList();
    var rTop = PlaylistReorderHelper.MoveItemsToTop(l7, [l7[2], l7[4]]);
    Assert(rTop.Changed && rTop.NewStartIndex == 0 && string.Join(",", l7) == "C,E,A,B,D", $"Unexpected l7 top: {string.Join(",", l7)}");
    var rBot = PlaylistReorderHelper.MoveItemsToBottom(l7, [l7[0], l7[1]]);
    Assert(rBot.Changed && rBot.NewStartIndex == 3 && string.Join(",", l7) == "A,B,D,C,E", $"Unexpected l7 bottom: {string.Join(",", l7)}");

    // MoveItemsAfterReference (including reference inside selection and null reference)
    var l8 = MakeList();
    var rAfter = PlaylistReorderHelper.MoveItemsAfterReference(l8, [l8[1], l8[4]], l8[1]);
    Assert(rAfter.Changed && string.Join(",", l8) == "A,B,E,C,D", $"Unexpected l8 after ref: {string.Join(",", l8)}");
    var rAfterNull = PlaylistReorderHelper.MoveItemsAfterReference(l8, [l8[3]], null);
    Assert(rAfterNull.Changed && string.Join(",", l8) == "C,A,B,E,D", $"Unexpected l8 after null: {string.Join(",", l8)}");

    return Task.CompletedTask;
});

await RunTest("App.xaml ContextMenu, MenuItem and Separator styles override Aero2 defaults", () =>
{
    Exception? staError = null;
    var thread = new Thread(() =>
    {
        try
        {
            var app = System.Windows.Application.Current as WaveDeck.App;
            if (app == null)
            {
                app = new WaveDeck.App();
                app.InitializeComponent();
            }

            var cmStyle = app.Resources[typeof(System.Windows.Controls.ContextMenu)] as System.Windows.Style;
            Assert(cmStyle != null, "ContextMenu style missing from App.Resources");
            var cmOverride = cmStyle!.Setters.OfType<System.Windows.Setter>()
                .FirstOrDefault(s => s.Property == System.Windows.FrameworkElement.OverridesDefaultStyleProperty);
            Assert(cmOverride?.Value is true, "ContextMenu style must set OverridesDefaultStyle = True");
            var cmTemplate = cmStyle.Setters.OfType<System.Windows.Setter>()
                .FirstOrDefault(s => s.Property == System.Windows.Controls.Control.TemplateProperty);
            Assert(cmTemplate?.Value is System.Windows.Controls.ControlTemplate, "ContextMenu style must define a custom ControlTemplate");

            var sepStyle = app.Resources[System.Windows.Controls.MenuItem.SeparatorStyleKey] as System.Windows.Style;
            Assert(sepStyle != null, "MenuItem.SeparatorStyleKey style missing from App.Resources");
            var sepOverride = sepStyle!.Setters.OfType<System.Windows.Setter>()
                .FirstOrDefault(s => s.Property == System.Windows.FrameworkElement.OverridesDefaultStyleProperty);
            Assert(sepOverride?.Value is true, "Separator style must set OverridesDefaultStyle = True");
            var sepTemplate = sepStyle.Setters.OfType<System.Windows.Setter>()
                .FirstOrDefault(s => s.Property == System.Windows.Controls.Control.TemplateProperty);
            Assert(sepTemplate?.Value is System.Windows.Controls.ControlTemplate, "Separator style must define a custom ControlTemplate");

            var miStyle = app.Resources[typeof(System.Windows.Controls.MenuItem)] as System.Windows.Style;
            Assert(miStyle != null, "MenuItem style missing from App.Resources");
            var miOverride = miStyle!.Setters.OfType<System.Windows.Setter>()
                .FirstOrDefault(s => s.Property == System.Windows.FrameworkElement.OverridesDefaultStyleProperty);
            Assert(miOverride?.Value is true, "MenuItem style must set OverridesDefaultStyle = True");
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

await RunTest("UsbDriveService helpers, cache copy & AppSettings.UsbAliases roundtrip", () =>
{
    Assert(UsbDriveService.NormalizeDriveRoot("E:") == @"E:\", "NormalizeDriveRoot should add trailing backslash");
    Assert(UsbDriveService.BuildDisplayName("Prinzengarde", "INTENSO", @"E:\") == "Prinzengarde", "Alias takes precedence");
    Assert(UsbDriveService.BuildDisplayName("", "INTENSO", @"E:\") == "INTENSO", "Volume label used when alias empty");
    Assert(UsbDriveService.BuildDisplayName("", "", @"E:\") == "USB E:", "Fallback uses drive letter");
    Assert(UsbDriveService.IsPathOnDrive(@"E:\Einmarsch\track.mp3", @"E:\"), "IsPathOnDrive matches child path");
    Assert(!UsbDriveService.IsPathOnDrive(@"F:\track.mp3", @"E:\"), "IsPathOnDrive rejects other drive");

    var playlist = new List<TrackItem>
    {
        new() { FilePath = @"E:\01.mp3", Title = "One" },
        new() { FilePath = @"C:\Music\02.wav", Title = "Two" },
        new() { FilePath = @"E:\Sub\03.flac", Title = "Three" }
    };
    var affected = UsbDriveService.FindAffectedTrackIndices(playlist, @"E:\");
    Assert(affected.Count == 2 && affected[0] == 0 && affected[1] == 2, "FindAffectedTrackIndices finds matching tracks");

    var settings = new AppSettings
    {
        WindowLeft = 100,
        WindowTop = 100,
        TransportFloatLeft = 150,
        TransportFloatTop = 150,
        UsbAliases = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase)
        {
            ["vol:1234ABCD"] = "Funkenmariechen",
            ["vol:5678EF01"] = "Elferrat"
        }
    };
    var json = JsonSerializer.Serialize(settings);
    var loaded = JsonSerializer.Deserialize<AppSettings>(json)!;
    Assert(loaded.UsbAliases != null && loaded.UsbAliases.Count == 2 && loaded.UsbAliases["vol:1234ABCD"] == "Funkenmariechen",
        "AppSettings.UsbAliases roundtrips via JSON");

    var tmp = Path.Combine(Path.GetTempPath(), "wavedeck_usb_test_" + Guid.NewGuid().ToString("N"));
    var stickDir = Path.Combine(tmp, "stick");
    var cacheDir = Path.Combine(tmp, "cache");
    var subDir = Path.Combine(stickDir, "Show");
    Directory.CreateDirectory(subDir);
    try
    {
        var f1 = Path.Combine(stickDir, "01_Intro.mp3");
        var f2 = Path.Combine(subDir, "02_Main.wav");
        var m3u = Path.Combine(stickDir, "set.m3u");
        File.WriteAllText(f1, "mp3");
        File.WriteAllText(f2, "wav");
        File.WriteAllText(m3u, "#EXTM3U");

        UsbDriveService.ScanDriveMediaCounts(stickDir, out int audioCnt, out int plCnt);
        Assert(audioCnt == 2 && plCnt == 1, $"Expected 2 audio & 1 playlist, got {audioCnt}/{plCnt}");

        var drive = new UsbDriveInfo { Id = "vol:TEST", RootPath = stickDir, Alias = "Garde Mix" };
        var res = UsbDriveService.CopyStickAudioToCache(drive, cacheDir);
        Assert(res.Ok && res.CopiedAudioFiles.Count == 2, "CopyStickAudioToCache copies both audio files");
        Assert(res.OriginalToCachedPath.ContainsKey(f1) && File.Exists(res.OriginalToCachedPath[f1]), "Copied file 1 exists");
        Assert(res.OriginalToCachedPath.ContainsKey(f2) && File.Exists(res.OriginalToCachedPath[f2]), "Copied file 2 exists");
    }
    finally
    {
        if (Directory.Exists(tmp))
            Directory.Delete(tmp, recursive: true);
    }

    return Task.CompletedTask;
});

Console.WriteLine($"WaveDeckTests finished: {passed} passed, {failed} failed.");
return failed == 0 ? 0 : 1;
