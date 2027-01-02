using System.IO;
using System.Text.Json;

namespace WaveDeck.Models;

public sealed class QuickFolderSlot
{
    public string Label { get; set; } = string.Empty;
    public string Path { get; set; } = string.Empty;
}

public sealed class AppSettings
{
    public string? ThemeKey { get; set; }
    public string? SelectedDeviceId { get; set; }
    public string SelectedChannelRoutingKey { get; set; } = "ST_0_1";
    public double Volume { get; set; } = 0.85;
    public bool GainEnabled { get; set; } = true;
    public double GainDb { get; set; } = 0.0;
    public double ModerationDuckDb { get; set; } = -14.0;
    public bool PanEnabled { get; set; } = true;
    public double Pan { get; set; } = 0.0;
    public bool TempoEnabled { get; set; } = false;
    public double Tempo { get; set; } = 1.0;
    public bool PitchLock { get; set; } = true;
    public bool EqEnabled { get; set; } = true;
    public double[] EqGainsDb { get; set; } = [0, 0, 0, 0, 0];
    public double FadeOutSeconds { get; set; } = 3.0;
    public bool CrossfadeEnabled { get; set; } = true;
    public double CrossfadeSeconds { get; set; } = 4.0;
    public TrackEndAction TrackEndAction { get; set; } = TrackEndAction.AutoPlayNext;
    public bool RemoteLanEnabled { get; set; } = true;

    // StageLight Bridge
    public bool StageLightEnabled { get; set; } = true;
    public string StageLightHost { get; set; } = Services.StageLightClient.DefaultHost;
    public int StageLightPort { get; set; } = Services.StageLightClient.DefaultPort;
    public string StageLightSetStartSceneId { get; set; } = Services.StageLightClient.DefaultSetStartSceneId;
    public string StageLightPauseSceneId { get; set; } = Services.StageLightClient.DefaultPauseSceneId;
    public double StageLightTransitionSeconds { get; set; } = 4.0;

    // 3 Browser panes (2 audio + 1 playlist)
    public string? LeftBrowserPath { get; set; }
    public string? RightBrowserPath { get; set; }
    public string? PlaylistBrowserPath { get; set; }

    public List<QuickFolderSlot>? LeftBrowserQuickSlots { get; set; }
    public List<QuickFolderSlot>? RightBrowserQuickSlots { get; set; }
    public List<QuickFolderSlot>? PlaylistBrowserQuickSlots { get; set; }

    public List<string>? LeftBrowserColumns { get; set; }
    public List<string>? RightBrowserColumns { get; set; }
    public List<string>? PlaylistBrowserColumns { get; set; }

    public bool ShowLeftBrowser { get; set; } = true;
    public bool ShowRightBrowser { get; set; } = true;
    public bool ShowPlaylistBrowser { get; set; } = true;
    public bool ShowMixerPanel { get; set; } = false;
    public double UiScale { get; set; } = 1.0;

    // USB-Stick Tanzgruppen-Aliase (stabile Volume-ID -> Anzeigename)
    public Dictionary<string, string>? UsbAliases { get; set; }

    // Scalable & dockable transport bar
    public double TransportScale { get; set; } = 1.0;
    public bool TransportUndocked { get; set; } = false;
    public bool TransportTopmost { get; set; } = true;
    public double TransportFloatLeft { get; set; } = double.NaN;
    public double TransportFloatTop { get; set; } = double.NaN;
    public double TransportFloatWidth { get; set; } = 720;
    public double TransportFloatHeight { get; set; } = 220;

    // Undocked Touch-Dock field visibility & layout configuration
    public bool DockShowRemainingTime { get; set; } = true;
    public bool DockShowCurrentTrack { get; set; } = true;
    public bool DockShowNextTrack { get; set; } = true;
    public bool DockShowPlayPause { get; set; } = true;
    public bool DockShowCrossfade { get; set; } = true;
    public bool DockShowFadeOut { get; set; } = true;
    public bool DockShowModeration { get; set; } = true;
    public bool DockShowPauseEnd { get; set; } = true;
    public bool DockShowSetEnd { get; set; } = true;
    public bool DockShowStageLightConfig { get; set; } = true;
    public bool DockShowUtilityBar { get; set; } = false;
    public int DockHeroColumns { get; set; } = 0; // 0 = Auto, valid: 0, 1, 2, 3, 4, 6

    public double WindowLeft { get; set; } = double.NaN;
    public double WindowTop { get; set; } = double.NaN;
    public double WindowWidth { get; set; } = 1480;
    public double WindowHeight { get; set; } = 940;

    private static string GetSettingsFilePath(int instanceNumber)
    {
        string fileName = instanceNumber <= 1 ? "settings.json" : $"settings_{instanceNumber}.json";
        return Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
            "WaveDeck",
            fileName);
    }

    public static AppSettings Load(int instanceNumber = 1)
    {
        try
        {
            var path = GetSettingsFilePath(instanceNumber);
            if (File.Exists(path))
            {
                var json = File.ReadAllText(path);
                var settings = JsonSerializer.Deserialize<AppSettings>(json);
                if (settings != null)
                {
                    if (settings.EqGainsDb == null || settings.EqGainsDb.Length != 5)
                        settings.EqGainsDb = [0, 0, 0, 0, 0];
                    if (settings.TransportScale < 0.7 || settings.TransportScale > 2.2)
                        settings.TransportScale = 1.0;
                    if (double.IsNaN(settings.UiScale) || settings.UiScale < 0.75 || settings.UiScale > 1.25)
                        settings.UiScale = 1.0;
                    if (string.IsNullOrWhiteSpace(settings.StageLightHost))
                        settings.StageLightHost = Services.StageLightClient.DefaultHost;
                    if (settings.StageLightPort is < 1 or > 65535)
                        settings.StageLightPort = Services.StageLightClient.DefaultPort;
                    if (string.IsNullOrWhiteSpace(settings.StageLightSetStartSceneId))
                        settings.StageLightSetStartSceneId = Services.StageLightClient.DefaultSetStartSceneId;
                    if (string.IsNullOrWhiteSpace(settings.StageLightPauseSceneId))
                        settings.StageLightPauseSceneId = Services.StageLightClient.DefaultPauseSceneId;
                    if (double.IsNaN(settings.StageLightTransitionSeconds) ||
                        settings.StageLightTransitionSeconds < 0.5 ||
                        settings.StageLightTransitionSeconds > 20.0)
                        settings.StageLightTransitionSeconds = 4.0;
                    if (settings.DockHeroColumns is not (0 or 1 or 2 or 3 or 4 or 6))
                        settings.DockHeroColumns = 0;
                    return settings;
                }
            }
        }
        catch
        {
            // Fall back to defaults on corrupted config
        }

        return new AppSettings
        {
            ThemeKey = Services.ThemeService.GetDefaultThemeKeyForInstance(instanceNumber)
        };
    }

    public void Save(int instanceNumber = 1)
    {
        try
        {
            var path = GetSettingsFilePath(instanceNumber);
            var dir = Path.GetDirectoryName(path)!;
            Directory.CreateDirectory(dir);
            var json = JsonSerializer.Serialize(this, new JsonSerializerOptions { WriteIndented = true });
            File.WriteAllText(path, json);
        }
        catch
        {
            // Ignore settings write errors
        }
    }
}
