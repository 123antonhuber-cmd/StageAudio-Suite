using System.IO;
using System.Windows.Media.Imaging;
using WaveDeck.Models;

namespace WaveDeck.Services;

public static class MetadataService
{
    public static readonly HashSet<string> SupportedExtensions = new(StringComparer.OrdinalIgnoreCase)
    {
        ".mp3", ".wav", ".flac", ".ogg", ".m4a", ".aac", ".wma", ".aiff", ".aif"
    };

    public static bool IsSupportedAudioFile(string path)
    {
        if (string.IsNullOrWhiteSpace(path)) return false;
        var ext = Path.GetExtension(path);
        return SupportedExtensions.Contains(ext);
    }

    public static IEnumerable<string> ExpandPathsToAudioFiles(IEnumerable<string> paths)
    {
        foreach (var path in paths)
        {
            if (File.Exists(path))
            {
                if (IsSupportedAudioFile(path))
                    yield return path;
            }
            else if (Directory.Exists(path))
            {
                IEnumerable<string> files;
                try
                {
                    files = Directory.EnumerateFiles(path, "*.*", SearchOption.AllDirectories)
                        .Where(IsSupportedAudioFile)
                        .OrderBy(p => p, StringComparer.OrdinalIgnoreCase);
                }
                catch
                {
                    continue;
                }

                foreach (var file in files)
                    yield return file;
            }
        }
    }

    public static TrackItem LoadTrackMetadata(string filePath, IEnumerable<(double Seconds, string Name)>? cues = null)
    {
        var ext = Path.GetExtension(filePath).TrimStart('.').ToUpperInvariant();
        var fallbackName = Path.GetFileNameWithoutExtension(filePath);
        string title = fallbackName;
        string artist = "Unbekannter Interpret";
        string album = string.Empty;
        TimeSpan duration = TimeSpan.Zero;
        int bitrate = 0;
        BitmapImage? cover = null;

        // Try "Artist - Title" split from filename as fallback
        int sepIdx = fallbackName.IndexOf(" - ", StringComparison.Ordinal);
        if (sepIdx > 0 && sepIdx < fallbackName.Length - 3)
        {
            artist = fallbackName[..sepIdx].Trim();
            title = fallbackName[(sepIdx + 3)..].Trim();
        }

        try
        {
            using var tagFile = TagLib.File.Create(filePath);
            if (!string.IsNullOrWhiteSpace(tagFile.Tag.Title))
                title = tagFile.Tag.Title.Trim();

            var performer = tagFile.Tag.FirstPerformer ?? tagFile.Tag.FirstAlbumArtist;
            if (!string.IsNullOrWhiteSpace(performer))
                artist = performer.Trim();

            if (!string.IsNullOrWhiteSpace(tagFile.Tag.Album))
                album = tagFile.Tag.Album.Trim();

            if (tagFile.Properties != null)
            {
                if (tagFile.Properties.Duration > TimeSpan.Zero)
                    duration = tagFile.Properties.Duration;
                bitrate = tagFile.Properties.AudioBitrate;
            }

            var pic = tagFile.Tag.Pictures?.FirstOrDefault();
            if (pic?.Data?.Data is { Length: > 0 } imgBytes)
            {
                cover = DecodeAlbumArt(imgBytes);
            }
        }
        catch
        {
            // Ignore TagLib parsing failures; fall back to NAudio duration if needed
        }

        if (duration <= TimeSpan.Zero)
        {
            try
            {
                using var reader = Audio.AudioDecoderFactory.OpenWaveStream(filePath);
                duration = reader.TotalTime;
            }
            catch
            {
                // Keep zero duration
            }
        }

        var track = new TrackItem
        {
            FilePath = filePath,
            Title = title,
            Artist = artist,
            Album = album,
            Duration = duration,
            Format = ext,
            BitrateKbps = bitrate,
            AlbumArt = cover
        };

        if (cues != null)
        {
            foreach (var (sec, name) in cues)
                track.AddCue(sec, name);
        }

        return track;
    }

    public static TrackItem LoadTrackMetadata(string filePath, double cuePointSeconds)
        => LoadTrackMetadata(filePath, cuePointSeconds > 0.005 ? [(cuePointSeconds, "Start")] : null);

    private static BitmapImage? DecodeAlbumArt(byte[] bytes)
    {
        try
        {
            using var ms = new MemoryStream(bytes);
            var bmp = new BitmapImage();
            bmp.BeginInit();
            bmp.CacheOption = BitmapCacheOption.OnLoad;
            bmp.DecodePixelWidth = 180;
            bmp.StreamSource = ms;
            bmp.EndInit();
            bmp.Freeze();
            return bmp;
        }
        catch
        {
            return null;
        }
    }
}
