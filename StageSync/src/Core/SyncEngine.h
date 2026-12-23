#pragma once

#include "SyncTypes.h"
#include <atomic>
#include <functional>
#include <vector>

namespace stagesync
{

class SyncEngine
{
public:
    using ProgressCallback = std::function<void(const SyncProgress&)>;

    static juce::String makeRunId(const juce::String& note);

    static DiffPlan computeDiffPlan(const std::vector<SourceGroup>& groups,
                                    const TargetConfig& target,
                                    std::atomic<bool>* cancelFlag = nullptr,
                                    ProgressCallback onProgress = nullptr);

    static SyncResult executeSync(const std::vector<SourceGroup>& groups,
                                  TargetConfig& ioTarget,
                                  const juce::String& userNote,
                                  std::atomic<bool>* cancelFlag = nullptr,
                                  ProgressCallback onProgress = nullptr);

    static DiffPlan computeUsbPullDiffPlan(const std::vector<SourceGroup>& localGroups,
                                           const TargetConfig& usbTarget,
                                           const juce::File& explicitSnapshotDir = {},
                                           std::atomic<bool>* cancelFlag = nullptr,
                                           ProgressCallback onProgress = nullptr);

    static SyncResult executeUsbPullToLocalPc(const std::vector<SourceGroup>& localGroups,
                                              const TargetConfig& usbTarget,
                                              const juce::File& explicitSnapshotDir,
                                              const juce::String& userNote,
                                              const juce::File& safetyBackupBaseDir = getDefaultRestoreSafetyBackupDir(),
                                              std::atomic<bool>* cancelFlag = nullptr,
                                              ProgressCallback onProgress = nullptr);

    static VerifyResult verifyTargetSha256(const std::vector<SourceGroup>& groups,
                                           const TargetConfig& target,
                                           std::atomic<bool>* cancelFlag = nullptr,
                                           ProgressCallback onProgress = nullptr);

    static std::vector<VersionRunInfo> listVersions(const TargetConfig& target);

    static std::vector<VersionFileEntry> listFilesInVersion(const VersionRunInfo& run,
                                                            const juce::String& searchFilter = {});

    static bool restoreFileOrFolder(const std::vector<SourceGroup>& groups,
                                    const VersionRunInfo& run,
                                    const juce::String& groupSlug,
                                    const juce::String& relativePath,
                                    bool restoreEnclosingSongFolder,
                                    const juce::File& safetyBackupBaseDir,
                                    juce::String& outMessage);

    static TargetHealthInfo evaluateTargetHealth(const TargetConfig& target,
                                                 const DiffPlan* cachedDiff = nullptr);

    static juce::File getDefaultRestoreSafetyBackupDir();
};

} // namespace stagesync
