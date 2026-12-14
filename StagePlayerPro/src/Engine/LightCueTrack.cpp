#include "LightCueTrack.h"
#include <algorithm>
#include <cmath>

namespace stage
{

void LightCueTrack::sortCues() noexcept
{
    std::stable_sort(cues.begin(), cues.end(), [](const LightCue& a, const LightCue& b)
    {
        return a.timeSec < b.timeSec;
    });
}

int LightCueTrack::findCueIndexAtOrBefore(double timeSec) const noexcept
{
    if (cues.empty() || timeSec < cues.front().timeSec)
        return -1;

    auto it = std::upper_bound(cues.begin(), cues.end(), timeSec,
                               [](double t, const LightCue& c) { return t < c.timeSec; });
    if (it == cues.begin())
        return 0;
    return static_cast<int>(std::distance(cues.begin(), it) - 1);
}

int LightCueTrack::addOrReplaceCue(const LightCue& cue, double mergeToleranceSec)
{
    LightCue sanitized = cue;
    sanitized.timeSec = std::max(0.0, sanitized.timeSec);
    sanitized.sceneId = sanitized.sceneId.trim();
    if (sanitized.sceneId.isEmpty())
        return -1;

    if (mergeToleranceSec > 0.0)
    {
        for (size_t i = 0; i < cues.size(); ++i)
        {
            if (std::abs(cues[i].timeSec - sanitized.timeSec) <= mergeToleranceSec)
            {
                cues[i] = sanitized;
                sortCues();
                for (size_t k = 0; k < cues.size(); ++k)
                {
                    if (cues[k].sceneId == sanitized.sceneId
                        && std::abs(cues[k].timeSec - sanitized.timeSec) < 1.0e-5)
                        return static_cast<int>(k);
                }
                return static_cast<int>(i);
            }
        }
    }

    cues.push_back(sanitized);
    sortCues();
    for (size_t k = 0; k < cues.size(); ++k)
    {
        if (cues[k].sceneId == sanitized.sceneId
            && std::abs(cues[k].timeSec - sanitized.timeSec) < 1.0e-5)
            return static_cast<int>(k);
    }
    return static_cast<int>(cues.size()) - 1;
}

bool LightCueTrack::removeCueAt(size_t index)
{
    if (index >= cues.size())
        return false;
    cues.erase(cues.begin() + static_cast<ptrdiff_t>(index));
    return true;
}

bool LightCueTrack::moveCue(size_t index, double newTimeSec)
{
    if (index >= cues.size())
        return false;
    cues[index].timeSec = std::max(0.0, newTimeSec);
    sortCues();
    return true;
}

double LightCueTrack::snapTimeToBeat(double timeSec, const BeatMap& beatMap, double maxSnapWindowSec) noexcept
{
    const double t = std::max(0.0, timeSec);
    if (!beatMap.isValid() || beatMap.beats.empty())
        return t;

    const auto it = std::lower_bound(beatMap.beats.begin(), beatMap.beats.end(), t,
                                     [](const BeatMarker& m, double val) { return m.timeSec < val; });

    double bestTime = t;
    double bestDist = maxSnapWindowSec + 1.0e-6;
    if (it != beatMap.beats.end())
    {
        const double d = std::abs(it->timeSec - t);
        if (d < bestDist)
        {
            bestDist = d;
            bestTime = it->timeSec;
        }
    }
    if (it != beatMap.beats.begin())
    {
        const auto prev = std::prev(it);
        const double d = std::abs(prev->timeSec - t);
        if (d <= bestDist)
        {
            bestDist = d;
            bestTime = prev->timeSec;
        }
    }
    return (bestDist <= maxSnapWindowSec) ? bestTime : t;
}

juce::File LightCueTrack::getLightsFileForSongFolder(const juce::File& songFolder)
{
    return songFolder.getChildFile("lights.json");
}

bool LightCueTrack::saveToFile(const juce::File& file) const
{
    auto parent = file.getParentDirectory();
    if (!parent.isDirectory() && !parent.createDirectory())
        return false;

    juce::DynamicObject::Ptr root = new juce::DynamicObject();
    root->setProperty("version", version);
    root->setProperty("sourceInfo", sourceInfo);

    juce::Array<juce::var> arr;
    arr.ensureStorageAllocated(static_cast<int>(cues.size()));
    for (const auto& c : cues)
    {
        juce::DynamicObject::Ptr cObj = new juce::DynamicObject();
        cObj->setProperty("t", std::round(std::max(0.0, c.timeSec) * 10000.0) / 10000.0);
        cObj->setProperty("sceneId", c.sceneId);
        if (c.label.isNotEmpty())
            cObj->setProperty("label", c.label);
        if (c.fadeMs >= 0)
            cObj->setProperty("fadeMs", c.fadeMs);
        if (c.source.isNotEmpty())
            cObj->setProperty("source", c.source);
        arr.add(juce::var(cObj.get()));
    }
    root->setProperty("cues", arr);

    const juce::String jsonText = juce::JSON::toString(juce::var(root.get()), false);
    const juce::File tmpFile = file.getSiblingFile(file.getFileName() + ".tmp");
    if (!tmpFile.replaceWithText(jsonText))
        return false;

    if (!tmpFile.moveFileTo(file))
    {
        tmpFile.deleteFile();
        return file.replaceWithText(jsonText);
    }
    return true;
}

bool LightCueTrack::loadFromFile(const juce::File& file, LightCueTrack& outTrack)
{
    if (!file.existsAsFile())
        return false;

    const auto parsed = juce::JSON::parse(file.loadFileAsString());
    const auto* root = parsed.getDynamicObject();
    if (root == nullptr)
        return false;

    LightCueTrack loaded;
    loaded.version = root->hasProperty("version") ? static_cast<int>(root->getProperty("version")) : 1;
    loaded.sourceInfo = root->getProperty("sourceInfo").toString();

    if (const auto* arr = root->getProperty("cues").getArray())
    {
        loaded.cues.reserve(static_cast<size_t>(arr->size()));
        for (const auto& item : *arr)
        {
            if (const auto* cObj = item.getDynamicObject())
            {
                LightCue c;
                c.timeSec = std::max(0.0, static_cast<double>(cObj->getProperty("t")));
                c.sceneId = cObj->getProperty("sceneId").toString().trim();
                c.label = cObj->getProperty("label").toString();
                c.fadeMs = cObj->hasProperty("fadeMs") ? static_cast<int>(cObj->getProperty("fadeMs")) : -1;
                c.source = cObj->getProperty("source").toString();
                if (c.source.isEmpty())
                    c.source = "manual";
                if (c.sceneId.isNotEmpty())
                    loaded.cues.push_back(std::move(c));
            }
        }
    }

    loaded.sortCues();
    outTrack = std::move(loaded);
    return true;
}

LightCueTrack::LightRepertoireAuditResult LightCueTrack::auditLibraryFolders(
    const std::vector<juce::File>& songFolders,
    const juce::StringArray& knownSceneIds)
{
    LightRepertoireAuditResult res;
    for (const auto& folder : songFolders)
    {
        if (!folder.isDirectory())
            continue;
        ++res.totalSongs;

        BeatMap bm;
        if (BeatMap::loadFromFile(BeatMap::getBeatsFileForSongFolder(folder), bm) && bm.isValid())
            ++res.songsWithBeats;

        LightCueTrack lt;
        if (loadFromFile(getLightsFileForSongFolder(folder), lt))
        {
            ++res.songsWithLights;
            res.totalLightCues += static_cast<int>(lt.cues.size());

            if (!knownSceneIds.isEmpty())
            {
                for (const auto& cue : lt.cues)
                {
                    if (!knownSceneIds.contains(cue.sceneId))
                    {
                        ++res.missingSceneRefCount;
                        if (res.missingSceneDetails.size() < 10)
                            res.missingSceneDetails.add(folder.getFileName() + ": " + cue.sceneId);
                    }
                }
            }
        }
    }
    return res;
}

} // namespace stage
