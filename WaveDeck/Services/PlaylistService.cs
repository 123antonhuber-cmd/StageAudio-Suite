using System.Globalization;
using System.IO;
using System.Text;
using WaveDeck.Models;

namespace WaveDeck.Services;

public sealed class PlaylistTrackEntry
{
    public string FilePath { get; init; } = string.Empty;
    public List<(double Seconds, string Name)> Cues { get; init; } = [];
}

public static class PlaylistService
{
    private const string LegacyCueTagPrefix = "#EXTWAVEDECK-CUE:";
    private const string MultiCueTagPrefix = "#EXTWAVEDECK-CUES:";

    public static readonly HashSet<string> SupportedPlaylistExtensions = new(StringComparer.OrdinalIgnoreCase)
    {
        ".m3u", ".m3u8", ".pls"
    };

    public static bool IsSupportedPlaylistFile(string path)
    {
        if (string.IsNullOrWhiteSpace(path)) return false;
        return SupportedPlaylistExtensions.Contains(Path.GetExtension(path));
    }

    public static int CountTracksInPlaylist(string filePath)
    {
        try
        {
            var ext = Path.GetExtension(filePath).ToLowerInvariant();
            if (ext == ".pls")
            {
                return File.ReadLines(filePath)
                    .Count(l => l.TrimStart().StartsWith("File", StringComparison.OrdinalIgnoreCase) && l.Contains('='));
            }

            return File.ReadLines(filePath)
                .Select(l => l.Trim())
                .Count(l => !string.IsNullOrEmpty(l) && !l.StartsWith('#'));
        }
        catch
        {
            return 0;
        }
    }

    public static void SaveM3U(string filePath, IEnumerable<TrackItem> tracks)
    {
        var sb = new StringBuilder();
        sb.AppendLine("#EXTM3U");

        var baseDir = Path.GetDirectoryName(filePath) ?? string.Empty;

        foreach (var track in tracks)
        {
            int secs = (int)Math.Round(track.Duration.TotalSeconds);
            sb.AppendLine($"#EXTINF:{secs},{track.Artist} - {track.Title}");

            if (track.CuePoints.Count > 0)
            {
                // Save all named cue points (URL-escaped names to stay safe with delimiters)
                var parts = track.CuePoints
                    .OrderBy(c => c.PositionSeconds)
                    .Select(c => $"{c.PositionSeconds.ToString("F3", CultureInfo.InvariantCulture)}|{Uri.EscapeDataString(c.Name)}");
                sb.AppendLine($"{MultiCueTagPrefix}{string.Join(";", parts)}");
            }

            string outPath = track.FilePath;
            try
            {
                if (!string.IsNullOrEmpty(baseDir) &&
                    string.Equals(Path.GetPathRoot(baseDir), Path.GetPathRoot(track.FilePath), StringComparison.OrdinalIgnoreCase))
                {
                    outPath = Path.GetRelativePath(baseDir, track.FilePath);
                }
            }
            catch
            {
                outPath = track.FilePath;
            }

            sb.AppendLine(outPath);
        }

        File.WriteAllText(filePath, sb.ToString(), new UTF8Encoding(false));
    }

    public static List<PlaylistTrackEntry> LoadM3U(string filePath)
    {
        var result = new List<PlaylistTrackEntry>();
        var baseDir = Path.GetDirectoryName(filePath) ?? string.Empty;
        var ext = Path.GetExtension(filePath).ToLowerInvariant();

        if (ext == ".pls")
        {
            foreach (var rawLine in File.ReadLines(filePath))
            {
                var line = rawLine.Trim();
                if (!line.StartsWith("File", StringComparison.OrdinalIgnoreCase)) continue;
                int eq = line.IndexOf('=');
                if (eq <= 0 || eq >= line.Length - 1) continue;
                var candidate = line[(eq + 1)..].Trim();
                if (!Path.IsPathRooted(candidate) && !string.IsNullOrEmpty(baseDir))
                    candidate = Path.GetFullPath(Path.Combine(baseDir, candidate));
                if (File.Exists(candidate) && MetadataService.IsSupportedAudioFile(candidate))
                    result.Add(new PlaylistTrackEntry { FilePath = candidate });
            }
            return result;
        }

        var pendingCues = new List<(double Seconds, string Name)>();

        foreach (var rawLine in File.ReadLines(filePath))
        {
            var line = rawLine.Trim();
            if (string.IsNullOrEmpty(line)) continue;

            if (line.StartsWith(MultiCueTagPrefix, StringComparison.OrdinalIgnoreCase))
            {
                pendingCues.Clear();
                var payload = line[MultiCueTagPrefix.Length..].Trim();
                foreach (var entry in payload.Split(';', StringSplitOptions.RemoveEmptyEntries))
                {
                    var parts = entry.Split('|', 2);
                    if (double.TryParse(parts[0], NumberStyles.Float, CultureInfo.InvariantCulture, out var sec))
                    {
                        string name = parts.Length > 1 ? Uri.UnescapeDataString(parts[1]) : $"Cue {pendingCues.Count + 1}";
                        pendingCues.Add((Math.Max(0, sec), name));
                    }
                }
                continue;
            }

            if (line.StartsWith(LegacyCueTagPrefix, StringComparison.OrdinalIgnoreCase))
            {
                var valStr = line[LegacyCueTagPrefix.Length..].Trim();
                if (double.TryParse(valStr, NumberStyles.Float, CultureInfo.InvariantCulture, out var cue) && cue > 0.005)
                {
                    pendingCues.Clear();
                    pendingCues.Add((cue, "Start"));
                }
                continue;
            }

            if (line.StartsWith('#'))
                continue;

            string resolved = line;
            if (!Path.IsPathRooted(resolved) && !string.IsNullOrEmpty(baseDir))
            {
                resolved = Path.GetFullPath(Path.Combine(baseDir, resolved));
            }

            if (File.Exists(resolved) && MetadataService.IsSupportedAudioFile(resolved))
            {
                result.Add(new PlaylistTrackEntry
                {
                    FilePath = resolved,
                    Cues = [.. pendingCues]
                });
            }

            pendingCues.Clear();
        }

        return result;
    }
}
