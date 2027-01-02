#pragma once

#include "Core/PlaylistModel.h"
#include <juce_core/juce_core.h>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace wavedeck
{

struct UsbDriveInfo
{
    juce::String id;
    juce::String deviceNode;
    juce::String mountPath;
    juce::String volumeLabel;
    juce::String alias;
    int audioFileCount = -1;
    int playlistFileCount = 0;
    int64_t totalBytes = 0;
    int64_t freeBytes = 0;

    juce::String getDisplayName() const;
    bool operator==(const UsbDriveInfo& other) const noexcept;
};

struct UsbCacheCopyResult
{
    bool ok = false;
    juce::File cacheDirectory;
    std::map<juce::String, juce::String> originalToCachedPath;
    juce::Array<juce::File> copiedAudioFiles;
    juce::String errorMessage;
};

struct UsbEjectResult
{
    bool ok = false;
    juce::String message;
};

class UsbDriveService
{
public:
    static constexpr int kMaxScannedFilesPerStick = 5000;

    static std::string unescapeMountOctal(const std::string& raw);
    static juce::String unescapeUdevHex(const juce::String& raw);
    static juce::String sanitizeFolderName(const juce::String& rawName);

    static std::vector<UsbDriveInfo> parseProcMountsText(const std::string& procMountsContent,
                                                         bool requireExistingDirectory = true);

    static std::vector<UsbDriveInfo> scanConnectedDrives(const std::map<juce::String, juce::String>& aliases);

    static void scanDriveMediaCounts(const juce::File& rootDir,
                                     int& outAudioCount,
                                     int& outPlaylistCount,
                                     juce::Array<juce::File>* outAudioFiles = nullptr);

    static bool isPathOnMount(const juce::String& filePath, const juce::String& mountPath);
    static std::vector<int> findAffectedPlaylistIndices(const PlaylistModel& playlist,
                                                        const juce::String& mountPath);

    static juce::File getDefaultCacheBaseDirectory();
    static UsbCacheCopyResult copyStickTracksToCache(const UsbDriveInfo& drive,
                                                     const juce::File& cacheBaseDir = {});
    static UsbEjectResult ejectDrive(const UsbDriveInfo& drive);
};

} // namespace wavedeck
