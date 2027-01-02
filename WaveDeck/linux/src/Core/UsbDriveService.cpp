#include "Core/UsbDriveService.h"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace wavedeck
{

namespace
{

bool isIgnoredDirectoryName(const juce::String& name)
{
    const auto lower = name.toLowerCase();
    return name.startsWithChar('.')
        || lower == "system volume information"
        || lower == "$recycle.bin"
        || lower == "lost+found"
        || lower.startsWith(".trash");
}

bool isVirtualFsType(const std::string& fstype)
{
    return fstype == "proc"
        || fstype == "sysfs"
        || fstype == "tmpfs"
        || fstype == "devtmpfs"
        || fstype == "autofs"
        || fstype == "overlay"
        || fstype == "squashfs"
        || fstype == "cgroup"
        || fstype == "cgroup2"
        || fstype == "fuse.portal"
        || fstype == "tracefs";
}

bool isRemovableMountPrefix(const std::string& mountPoint)
{
    return mountPoint.rfind("/media/", 0) == 0
        || mountPoint.rfind("/run/media/", 0) == 0
        || mountPoint.rfind("/mnt/", 0) == 0
        || mountPoint.rfind("/Volumes/", 0) == 0;
}

juce::String normalizeMountPath(const juce::String& raw)
{
    juce::String p = raw.trim();
    while (p.length() > 1 && p.endsWithChar('/'))
        p = p.dropLastCharacters(1);
    return p;
}

#ifndef _WIN32
void buildDeviceSymlinkMap(const char* dirPath, std::map<juce::String, juce::String>& outByDevice)
{
    const juce::File dir(dirPath);
    if (!dir.isDirectory())
        return;

    juce::Array<juce::File> entries;
    dir.findChildFiles(entries, juce::File::findFilesAndDirectories | juce::File::ignoreHiddenFiles, false);
    for (const auto& entry : entries)
    {
        const auto target = entry.getLinkedTarget();
        if (target.exists())
            outByDevice[target.getFullPathName()] = UsbDriveService::unescapeUdevHex(entry.getFileName());
    }
}
#endif

void scanRecursive(const juce::File& dir,
                   int& remainingBudget,
                   int& outAudioCount,
                   int& outPlaylistCount,
                   juce::Array<juce::File>* outAudioFiles)
{
    if (remainingBudget <= 0 || !dir.isDirectory())
        return;

    juce::Array<juce::File> children;
    dir.findChildFiles(children, juce::File::findFilesAndDirectories, false);
    children.sort();

    for (const auto& child : children)
    {
        if (remainingBudget <= 0)
            return;

        if (child.isDirectory())
        {
            if (isIgnoredDirectoryName(child.getFileName()))
                continue;
            scanRecursive(child, remainingBudget, outAudioCount, outPlaylistCount, outAudioFiles);
        }
        else if (child.existsAsFile())
        {
            --remainingBudget;
            if (PlaylistModel::isSupportedAudioFile(child))
            {
                ++outAudioCount;
                if (outAudioFiles != nullptr)
                    outAudioFiles->add(child);
            }
            else if (PlaylistModel::isSupportedPlaylistFile(child))
            {
                ++outPlaylistCount;
            }
        }
    }
}

bool runCommandAndCapture(const juce::StringArray& args, juce::String& outText, int timeoutMs = 8000)
{
    juce::ChildProcess proc;
    if (!proc.start(args))
        return false;

    const bool finished = proc.waitForProcessToFinish(timeoutMs);
    outText = proc.readAllProcessOutput().trim();
    if (!finished)
    {
        proc.kill();
        return false;
    }
    return proc.getExitCode() == 0;
}

} // namespace

juce::String UsbDriveInfo::getDisplayName() const
{
    if (alias.trim().isNotEmpty())
        return alias.trim();
    if (volumeLabel.trim().isNotEmpty())
        return volumeLabel.trim();
    const juce::String base = juce::File(mountPath).getFileName().trim();
    if (base.isNotEmpty())
        return base;
    return "USB-Stick";
}

bool UsbDriveInfo::operator==(const UsbDriveInfo& other) const noexcept
{
    return id == other.id
        && deviceNode == other.deviceNode
        && mountPath == other.mountPath
        && volumeLabel == other.volumeLabel
        && alias == other.alias
        && audioFileCount == other.audioFileCount
        && playlistFileCount == other.playlistFileCount;
}

std::string UsbDriveService::unescapeMountOctal(const std::string& raw)
{
    std::string out;
    out.reserve(raw.size());
    for (size_t i = 0; i < raw.size(); ++i)
    {
        if (raw[i] == '\\' && i + 3 < raw.size()
            && raw[i + 1] >= '0' && raw[i + 1] <= '7'
            && raw[i + 2] >= '0' && raw[i + 2] <= '7'
            && raw[i + 3] >= '0' && raw[i + 3] <= '7')
        {
            const int val = ((raw[i + 1] - '0') << 6)
                          | ((raw[i + 2] - '0') << 3)
                          | (raw[i + 3] - '0');
            out.push_back(static_cast<char>(val));
            i += 3;
        }
        else
        {
            out.push_back(raw[i]);
        }
    }
    return out;
}

juce::String UsbDriveService::unescapeUdevHex(const juce::String& raw)
{
    std::string src = raw.toStdString();
    std::string out;
    out.reserve(src.size());
    auto hexVal = [](char c) -> int
    {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
        if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
        return -1;
    };

    for (size_t i = 0; i < src.size(); ++i)
    {
        if (src[i] == '\\' && i + 3 < src.size() && src[i + 1] == 'x')
        {
            const int hi = hexVal(src[i + 2]);
            const int lo = hexVal(src[i + 3]);
            if (hi >= 0 && lo >= 0)
            {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 3;
                continue;
            }
        }
        out.push_back(src[i]);
    }
    return juce::String::fromUTF8(out.c_str());
}

juce::String UsbDriveService::sanitizeFolderName(const juce::String& rawName)
{
    juce::String cleaned;
    for (int i = 0; i < rawName.length(); ++i)
    {
        const auto ch = rawName[i];
        const bool ok = (ch >= 'a' && ch <= 'z')
                     || (ch >= 'A' && ch <= 'Z')
                     || (ch >= '0' && ch <= '9')
                     || ch == '-' || ch == '_';
        cleaned += ok ? ch : juce::juce_wchar('_');
    }
    while (cleaned.contains("__"))
        cleaned = cleaned.replace("__", "_");
    cleaned = cleaned.trimCharactersAtStart("_").trimCharactersAtEnd("_");
    if (cleaned.length() > 48)
        cleaned = cleaned.substring(0, 48);
    return cleaned.isNotEmpty() ? cleaned : juce::String("USB_Stick");
}

std::vector<UsbDriveInfo> UsbDriveService::parseProcMountsText(const std::string& procMountsContent,
                                                               bool requireExistingDirectory)
{
    std::vector<UsbDriveInfo> result;
    std::istringstream stream(procMountsContent);
    std::string line;

    while (std::getline(stream, line))
    {
        std::istringstream iss(line);
        std::string dev, mnt, fstype;
        if (!(iss >> dev >> mnt >> fstype))
            continue;

        if (isVirtualFsType(fstype))
            continue;

        const std::string unescapedMount = unescapeMountOctal(mnt);
        if (!isRemovableMountPrefix(unescapedMount))
            continue;

        const juce::String mountPath = normalizeMountPath(juce::String::fromUTF8(unescapedMount.c_str()));
        if (mountPath.isEmpty())
            continue;

        if (requireExistingDirectory && !juce::File(mountPath).isDirectory())
            continue;

        // Duplikate vermeiden
        const bool exists = std::any_of(result.begin(), result.end(), [&](const UsbDriveInfo& d)
        {
            return d.mountPath == mountPath;
        });
        if (exists)
            continue;

        UsbDriveInfo info;
        info.deviceNode = juce::String::fromUTF8(dev.c_str());
        info.mountPath = mountPath;
        info.volumeLabel = juce::File(mountPath).getFileName();
        info.id = info.deviceNode + "|" + info.mountPath;
        result.push_back(std::move(info));
    }

    return result;
}

std::vector<UsbDriveInfo> UsbDriveService::scanConnectedDrives(const std::map<juce::String, juce::String>& aliases)
{
#ifdef _WIN32
    juce::ignoreUnused(aliases);
    return {};
#else
    std::ifstream mounts("/proc/mounts");
    if (!mounts.is_open())
        return {};

    std::stringstream buf;
    buf << mounts.rdbuf();
    auto drives = parseProcMountsText(buf.str(), true);

    std::map<juce::String, juce::String> uuidByDev;
    std::map<juce::String, juce::String> labelByDev;
    buildDeviceSymlinkMap("/dev/disk/by-uuid", uuidByDev);
    buildDeviceSymlinkMap("/dev/disk/by-label", labelByDev);

    for (auto& d : drives)
    {
        if (const auto uIt = uuidByDev.find(d.deviceNode); uIt != uuidByDev.end() && uIt->second.isNotEmpty())
            d.id = "uuid:" + uIt->second;
        if (const auto lIt = labelByDev.find(d.deviceNode); lIt != labelByDev.end() && lIt->second.isNotEmpty())
            d.volumeLabel = lIt->second;

        if (const auto aIt = aliases.find(d.id); aIt != aliases.end())
            d.alias = aIt->second.trim();

        const juce::File mountDir(d.mountPath);
        d.totalBytes = mountDir.getVolumeTotalSize();
        d.freeBytes = mountDir.getBytesFreeOnVolume();

        int audioCnt = 0;
        int plCnt = 0;
        scanDriveMediaCounts(mountDir, audioCnt, plCnt, nullptr);
        d.audioFileCount = audioCnt;
        d.playlistFileCount = plCnt;
    }

    std::sort(drives.begin(), drives.end(), [](const UsbDriveInfo& a, const UsbDriveInfo& b)
    {
        return a.getDisplayName().compareIgnoreCase(b.getDisplayName()) < 0;
    });

    return drives;
#endif
}

void UsbDriveService::scanDriveMediaCounts(const juce::File& rootDir,
                                           int& outAudioCount,
                                           int& outPlaylistCount,
                                           juce::Array<juce::File>* outAudioFiles)
{
    outAudioCount = 0;
    outPlaylistCount = 0;
    if (outAudioFiles != nullptr)
        outAudioFiles->clear();
    if (!rootDir.isDirectory())
        return;

    int budget = kMaxScannedFilesPerStick;
    scanRecursive(rootDir, budget, outAudioCount, outPlaylistCount, outAudioFiles);
}

bool UsbDriveService::isPathOnMount(const juce::String& filePath, const juce::String& mountPath)
{
    const juce::String normMount = normalizeMountPath(mountPath);
    if (normMount.isEmpty() || filePath.isEmpty())
        return false;
    const juce::String normFile = filePath.trim();
    return normFile == normMount || normFile.startsWith(normMount + "/");
}

std::vector<int> UsbDriveService::findAffectedPlaylistIndices(const PlaylistModel& playlist,
                                                              const juce::String& mountPath)
{
    std::vector<int> indices;
    const auto& items = playlist.items();
    for (size_t i = 0; i < items.size(); ++i)
    {
        if (isPathOnMount(items[i].filePath, mountPath))
            indices.push_back(static_cast<int>(i));
    }
    return indices;
}

juce::File UsbDriveService::getDefaultCacheBaseDirectory()
{
#if JUCE_LINUX
    const auto xdg = juce::SystemStats::getEnvironmentVariable("XDG_CACHE_HOME", {});
    const juce::File base = xdg.isNotEmpty()
        ? juce::File(xdg)
        : juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile(".cache");
    return base.getChildFile("WaveDeck").getChildFile("UsbCache");
#else
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("WaveDeck").getChildFile("UsbCache");
#endif
}

UsbCacheCopyResult UsbDriveService::copyStickTracksToCache(const UsbDriveInfo& drive,
                                                           const juce::File& cacheBaseDir)
{
    UsbCacheCopyResult res;
    const juce::File mountDir(drive.mountPath);
    if (!mountDir.isDirectory())
    {
        res.errorMessage = "USB-Stick nicht erreichbar: " + drive.mountPath;
        return res;
    }

    int audioCnt = 0;
    int plCnt = 0;
    juce::Array<juce::File> sourceFiles;
    scanDriveMediaCounts(mountDir, audioCnt, plCnt, &sourceFiles);
    if (sourceFiles.isEmpty())
    {
        res.errorMessage = "Keine unterstuetzten Audio-Dateien auf \"" + drive.getDisplayName() + "\" gefunden.";
        return res;
    }

    const juce::File base = cacheBaseDir.getFullPathName().isNotEmpty()
        ? cacheBaseDir
        : getDefaultCacheBaseDirectory();
    const juce::String stamp = juce::Time::getCurrentTime().formatted("%Y%m%d_%H%M%S");
    const juce::File targetDir = base.getChildFile(sanitizeFolderName(drive.getDisplayName()) + "_" + stamp);

    if (!targetDir.createDirectory())
    {
        res.errorMessage = "Lokaler Cache-Ordner konnte nicht erstellt werden: " + targetDir.getFullPathName();
        return res;
    }

    res.cacheDirectory = targetDir;
    for (const auto& src : sourceFiles)
    {
        const juce::String relPath = src.getRelativePathFrom(mountDir);
        juce::File dst = targetDir.getChildFile(relPath);
        if (!dst.getParentDirectory().createDirectory())
        {
            res.errorMessage = "Zielordner konnte nicht erstellt werden: " + dst.getParentDirectory().getFullPathName();
            return res;
        }
        if (dst.existsAsFile())
            dst = dst.getNonexistentSibling();

        if (!src.copyFileTo(dst))
        {
            res.errorMessage = "Kopieren fehlgeschlagen: " + src.getFileName();
            return res;
        }
        res.originalToCachedPath[src.getFullPathName()] = dst.getFullPathName();
        res.copiedAudioFiles.add(dst);
    }

    res.ok = true;
    return res;
}

UsbEjectResult UsbDriveService::ejectDrive(const UsbDriveInfo& drive)
{
#ifdef _WIN32
    juce::ignoreUnused(drive);
    return { false, "Windows-Auswurf erfolgt in der WPF-App." };
#else
    juce::String syncOut;
    runCommandAndCapture({ "sync" }, syncOut, 5000);

    juce::String out;
    if (drive.deviceNode.startsWith("/dev/")
        && runCommandAndCapture({ "udisksctl", "unmount", "-b", drive.deviceNode }, out, 10000))
    {
        return { true, "\"" + drive.getDisplayName() + "\" sicher ausgeworfen." };
    }

    juce::String gioOut;
    if (runCommandAndCapture({ "gio", "mount", "-u", drive.mountPath }, gioOut, 10000))
    {
        return { true, "\"" + drive.getDisplayName() + "\" sicher ausgeworfen." };
    }

    juce::String umountOut;
    if (runCommandAndCapture({ "umount", drive.mountPath }, umountOut, 10000))
    {
        return { true, "\"" + drive.getDisplayName() + "\" sicher ausgeworfen." };
    }

    juce::String detail = out.isNotEmpty() ? out : (gioOut.isNotEmpty() ? gioOut : umountOut);
    if (detail.isEmpty())
        detail = "Geraet wird moeglicherweise noch verwendet.";
    return { false, "Auswerfen von \"" + drive.getDisplayName() + "\" fehlgeschlagen: " + detail };
#endif
}

} // namespace wavedeck
