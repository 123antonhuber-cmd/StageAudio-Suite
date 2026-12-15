#pragma once

#include "RecTypes.h"
#include <juce_core/juce_core.h>
#include <vector>

namespace stagerec
{

struct RecConfigData
{
    std::vector<RecProfile> profiles;
    juce::String activeProfileId;
    juce::String lastVscSessionFolder;

    RecConfigData()
    {
        auto def = createSoundCelebrationWingDefaultProfile();
        activeProfileId = def.id;
        profiles.push_back(std::move(def));
    }

    const RecProfile* findProfileById(const juce::String& id) const;
    RecProfile* findProfileById(const juce::String& id);
    const RecProfile& getActiveProfileOrDefault() const;
};

class RecConfig
{
public:
    RecConfig();
    explicit RecConfig(const juce::File& customConfigFile);

    bool load();
    bool save() const;

    const juce::File& getConfigFile() const noexcept { return configFile; }

    RecConfigData data;

private:
    static bool writeTextAtomicallyWithBackup(const juce::File& targetFile, const juce::String& content);
    static juce::String readTextWithBackupFallback(const juce::File& targetFile);

    juce::File configFile;
};

} // namespace stagerec
