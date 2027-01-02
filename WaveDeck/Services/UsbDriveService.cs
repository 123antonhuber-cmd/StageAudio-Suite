using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using WaveDeck.Models;

namespace WaveDeck.Services;

public sealed class UsbDriveInfo
{
    public string Id { get; init; } = string.Empty;
    public string RootPath { get; init; } = string.Empty;
    public string DriveLetter { get; init; } = string.Empty;
    public string VolumeLabel { get; init; } = string.Empty;
    public string Alias { get; set; } = string.Empty;
    public int AudioFileCount { get; init; } = -1;
    public int PlaylistFileCount { get; init; }
    public long TotalBytes { get; init; }
    public long FreeBytes { get; init; }

    public string DisplayName => UsbDriveService.BuildDisplayName(Alias, VolumeLabel, RootPath);
}

public sealed class UsbCacheCopyResult
{
    public bool Ok { get; init; }
    public string CacheDirectory { get; init; } = string.Empty;
    public Dictionary<string, string> OriginalToCachedPath { get; init; } = new(StringComparer.OrdinalIgnoreCase);
    public List<string> CopiedAudioFiles { get; init; } = [];
    public string ErrorMessage { get; init; } = string.Empty;
}

public static class UsbDriveService
{
    public const int MaxScannedFilesPerStick = 5000;

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern bool GetVolumeInformationW(
        string lpRootPathName,
        StringBuilder? lpVolumeNameBuffer,
        int nVolumeNameSize,
        out uint lpVolumeSerialNumber,
        out uint lpMaximumComponentLength,
        out uint lpFileSystemFlags,
        StringBuilder? lpFileSystemNameBuffer,
        int nFileSystemNameSize);

    public static string NormalizeDriveRoot(string? path)
    {
        if (string.IsNullOrWhiteSpace(path))
            return string.Empty;

        var trimmed = path.Trim().Replace('/', '\\');
        if (trimmed.Length == 2 && char.IsLetter(trimmed[0]) && trimmed[1] == ':')
            return trimmed + "\\";

        if (trimmed.Length > 3)
            trimmed = trimmed.TrimEnd('\\');
        else if (trimmed.Length == 3 && char.IsLetter(trimmed[0]) && trimmed[1] == ':' && trimmed[2] == '\\')
            return trimmed;

        return trimmed;
    }

    public static string BuildDisplayName(string? alias, string? volumeLabel, string? rootPath)
    {
        if (!string.IsNullOrWhiteSpace(alias))
            return alias.Trim();
        if (!string.IsNullOrWhiteSpace(volumeLabel))
            return volumeLabel.Trim();
        var root = NormalizeDriveRoot(rootPath);
        if (!string.IsNullOrEmpty(root))
            return $"USB {root.TrimEnd('\\')}";
        return "USB-Stick";
    }

    public static bool IsPathOnDrive(string? filePath, string? driveRoot)
    {
        var normRoot = NormalizeDriveRoot(driveRoot);
        if (string.IsNullOrEmpty(normRoot) || string.IsNullOrWhiteSpace(filePath))
            return false;

        var normFile = filePath.Trim().Replace('/', '\\');
        if (!normRoot.EndsWith('\\'))
            normRoot += "\\";

        return normFile.StartsWith(normRoot, StringComparison.OrdinalIgnoreCase)
            || string.Equals(normFile + "\\", normRoot, StringComparison.OrdinalIgnoreCase);
    }

    public static List<int> FindAffectedTrackIndices(IReadOnlyList<TrackItem> playlist, string? driveRoot)
    {
        var indices = new List<int>();
        for (int i = 0; i < playlist.Count; i++)
        {
            if (IsPathOnDrive(playlist[i].FilePath, driveRoot))
                indices.Add(i);
        }
        return indices;
    }

    public static string SanitizeFolderName(string? rawName)
    {
        if (string.IsNullOrWhiteSpace(rawName))
            return "USB_Stick";

        var sb = new StringBuilder(rawName.Length);
        foreach (char c in rawName.Trim())
        {
            bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
                   || (c >= '0' && c <= '9') || c == '-' || c == '_';
            sb.Append(ok ? c : '_');
        }
        var cleaned = sb.ToString();
        while (cleaned.Contains("__", StringComparison.Ordinal))
            cleaned = cleaned.Replace("__", "_", StringComparison.Ordinal);
        cleaned = cleaned.Trim('_');
        if (cleaned.Length > 48)
            cleaned = cleaned[..48];
        return string.IsNullOrEmpty(cleaned) ? "USB_Stick" : cleaned;
    }

    public static string GetDefaultCacheBaseDirectory()
    {
        var localAppData = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
        return Path.Combine(localAppData, "WaveDeck", "UsbCache");
    }

    private static bool IsIgnoredDirectory(DirectoryInfo dir)
    {
        var name = dir.Name;
        if (name.StartsWith('.'))
            return true;
        if (name.Equals("System Volume Information", StringComparison.OrdinalIgnoreCase)
            || name.Equals("$RECYCLE.BIN", StringComparison.OrdinalIgnoreCase))
            return true;
        try
        {
            if ((dir.Attributes & (FileAttributes.System | FileAttributes.Hidden)) != 0)
                return true;
        }
        catch
        {
            return true;
        }
        return false;
    }

    public static void ScanDriveMediaCounts(string rootPath,
                                            out int audioCount,
                                            out int playlistCount,
                                            List<string>? outAudioFiles = null)
    {
        audioCount = 0;
        playlistCount = 0;
        outAudioFiles?.Clear();
        if (string.IsNullOrWhiteSpace(rootPath) || !Directory.Exists(rootPath))
            return;

        int remaining = MaxScannedFilesPerStick;
        var stack = new Stack<DirectoryInfo>();
        stack.Push(new DirectoryInfo(rootPath));

        while (stack.Count > 0 && remaining > 0)
        {
            var cur = stack.Pop();
            IEnumerable<FileSystemInfo> entries;
            try
            {
                entries = cur.EnumerateFileSystemInfos();
            }
            catch
            {
                continue;
            }

            foreach (var entry in entries.OrderBy(e => e.Name, StringComparer.OrdinalIgnoreCase))
            {
                if (remaining <= 0)
                    break;

                if (entry is DirectoryInfo subDir)
                {
                    if (!IsIgnoredDirectory(subDir))
                        stack.Push(subDir);
                }
                else if (entry is FileInfo fi)
                {
                    remaining--;
                    if (MetadataService.IsSupportedAudioFile(fi.FullName))
                    {
                        audioCount++;
                        outAudioFiles?.Add(fi.FullName);
                    }
                    else if (PlaylistService.IsSupportedPlaylistFile(fi.FullName))
                    {
                        playlistCount++;
                    }
                }
            }
        }
    }

    public static List<UsbDriveInfo> ScanConnectedDrives(IReadOnlyDictionary<string, string>? aliases)
    {
        var result = new List<UsbDriveInfo>();
        DriveInfo[] drives;
        try
        {
            drives = DriveInfo.GetDrives();
        }
        catch
        {
            return result;
        }

        foreach (var d in drives)
        {
            try
            {
                if (d.DriveType != DriveType.Removable || !d.IsReady)
                    continue;

                var root = NormalizeDriveRoot(d.RootDirectory.FullName);
                var letter = root.Length >= 2 ? root[..2] : root;
                var label = string.Empty;
                try { label = d.VolumeLabel?.Trim() ?? string.Empty; } catch { }

                string id = $"drive:{root}|{label}";
                try
                {
                    if (GetVolumeInformationW(root, null, 0, out uint serial, out _, out _, null, 0) && serial != 0)
                        id = $"vol:{serial:X8}";
                }
                catch { }

                string alias = string.Empty;
                if (aliases != null && aliases.TryGetValue(id, out var found) && !string.IsNullOrWhiteSpace(found))
                    alias = found.Trim();

                ScanDriveMediaCounts(root, out int audioCnt, out int plCnt, null);

                long totalBytes = 0;
                long freeBytes = 0;
                try { totalBytes = d.TotalSize; freeBytes = d.AvailableFreeSpace; } catch { }

                result.Add(new UsbDriveInfo
                {
                    Id = id,
                    RootPath = root,
                    DriveLetter = letter,
                    VolumeLabel = label,
                    Alias = alias,
                    AudioFileCount = audioCnt,
                    PlaylistFileCount = plCnt,
                    TotalBytes = totalBytes,
                    FreeBytes = freeBytes
                });
            }
            catch
            {
                // Skip unreadable/busy drives gracefully
            }
        }

        result.Sort((a, b) => string.Compare(a.DisplayName, b.DisplayName, StringComparison.OrdinalIgnoreCase));
        return result;
    }

    public static UsbCacheCopyResult CopyStickAudioToCache(UsbDriveInfo drive, string? cacheBaseDir = null)
    {
        if (string.IsNullOrWhiteSpace(drive.RootPath) || !Directory.Exists(drive.RootPath))
        {
            return new UsbCacheCopyResult
            {
                Ok = false,
                ErrorMessage = $"USB-Stick nicht erreichbar: {drive.RootPath}"
            };
        }

        var sourceFiles = new List<string>();
        ScanDriveMediaCounts(drive.RootPath, out _, out _, sourceFiles);
        if (sourceFiles.Count == 0)
        {
            return new UsbCacheCopyResult
            {
                Ok = false,
                ErrorMessage = $"Keine unterstützten Audio-Dateien auf \"{drive.DisplayName}\" gefunden."
            };
        }

        try
        {
            var baseDir = string.IsNullOrWhiteSpace(cacheBaseDir) ? GetDefaultCacheBaseDirectory() : cacheBaseDir;
            var stamp = DateTime.Now.ToString("yyyyMMdd_HHmmss");
            var targetDir = Path.Combine(baseDir, $"{SanitizeFolderName(drive.DisplayName)}_{stamp}");
            Directory.CreateDirectory(targetDir);

            var map = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            var copied = new List<string>(sourceFiles.Count);

            foreach (var src in sourceFiles)
            {
                var rel = Path.GetRelativePath(drive.RootPath, src);
                var dst = Path.Combine(targetDir, rel);
                var dstParent = Path.GetDirectoryName(dst);
                if (!string.IsNullOrEmpty(dstParent))
                    Directory.CreateDirectory(dstParent);

                if (File.Exists(dst))
                {
                    var stem = Path.GetFileNameWithoutExtension(dst);
                    var ext = Path.GetExtension(dst);
                    int suffix = 2;
                    while (File.Exists(dst))
                        dst = Path.Combine(dstParent!, $"{stem} ({suffix++}){ext}");
                }

                File.Copy(src, dst, overwrite: false);
                map[src] = dst;
                copied.Add(dst);
            }

            return new UsbCacheCopyResult
            {
                Ok = true,
                CacheDirectory = targetDir,
                OriginalToCachedPath = map,
                CopiedAudioFiles = copied
            };
        }
        catch (Exception ex)
        {
            return new UsbCacheCopyResult
            {
                Ok = false,
                ErrorMessage = ex.Message
            };
        }
    }

    public static async Task<(bool Ok, string Message)> EjectDriveAsync(UsbDriveInfo drive)
    {
        var letter = drive.DriveLetter.TrimEnd('\\');
        if (letter.Length != 2 || !char.IsLetter(letter[0]) || letter[1] != ':')
            return (false, $"Ungültiger Laufwerksbuchstabe für \"{drive.DisplayName}\".");

        try
        {
            var psi = new ProcessStartInfo
            {
                FileName = "powershell.exe",
                Arguments = $"-NoProfile -NonInteractive -WindowStyle Hidden -Command \"(New-Object -ComObject Shell.Application).Namespace(17).ParseName('{letter}').InvokeVerb('Eject')\"",
                UseShellExecute = false,
                CreateNoWindow = true
            };

            using (var proc = Process.Start(psi))
            {
                if (proc != null)
                    await proc.WaitForExitAsync();
            }

            for (int i = 0; i < 10; i++)
            {
                await Task.Delay(250);
                try
                {
                    var di = new DriveInfo(drive.RootPath);
                    if (!di.IsReady)
                        return (true, $"\"{drive.DisplayName}\" sicher ausgeworfen.");
                }
                catch
                {
                    return (true, $"\"{drive.DisplayName}\" sicher ausgeworfen.");
                }
            }

            return (false, $"Auswerfen von \"{drive.DisplayName}\" nicht abgeschlossen — wird der Stick noch verwendet?");
        }
        catch (Exception ex)
        {
            return (false, $"Auswerfen von \"{drive.DisplayName}\" fehlgeschlagen: {ex.Message}");
        }
    }
}
