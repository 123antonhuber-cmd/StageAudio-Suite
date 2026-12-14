#pragma once

#include "SyncTypes.h"
#include <array>
#include <vector>

namespace stagesync
{

class SyncConfig
{
public:
    SyncConfig();
    explicit SyncConfig(const juce::File& customConfigFile);

    bool load();
    bool save() const;

    const juce::File& getConfigFile() const noexcept { return configFile; }

    TargetConfig& getTarget(TargetKind kind) noexcept;
    const TargetConfig& getTarget(TargetKind kind) const noexcept;

    std::vector<SourceGroup> sourceGroups { createDefaultSourceGroups() };
    std::array<TargetConfig, 3> targets { createDefaultTargets() };

private:
    static bool writeTextAtomicallyWithBackup(const juce::File& targetFile, const juce::String& content);
    static juce::String readTextWithBackupFallback(const juce::File& targetFile);

    void ensureBuiltInDefaultsPresent();

    juce::File configFile;
};

} // namespace stagesync
