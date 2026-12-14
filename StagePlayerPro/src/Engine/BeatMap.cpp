#include "BeatMap.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace stage
{

int BeatMap::findBeatIndexAtOrBefore(double timeSec) const noexcept
{
    if (beats.empty())
        return -1;
    if (timeSec < beats.front().timeSec)
        return -1;

    auto it = std::upper_bound(
        beats.begin(), beats.end(), timeSec,
        [](double t, const BeatMarker& m) { return t < m.timeSec; });

    if (it == beats.begin())
        return 0;
    return static_cast<int>(std::distance(beats.begin(), it) - 1);
}

double BeatMap::getBpmAtTime(double timeSec) const noexcept
{
    const int idx = findBeatIndexAtOrBefore(timeSec);
    if (idx >= 0 && static_cast<size_t>(idx) < beats.size())
    {
        const double b = beats[static_cast<size_t>(idx)].localBpm;
        if (b >= 30.0 && b <= 300.0)
            return b;
    }
    return averageBpm;
}

void BeatMap::shiftBeatOnePhase(int deltaBeats) noexcept
{
    if (beats.empty() || beatsPerBar < 1)
        return;

    const int n = std::max(1, beatsPerBar);
    const int shift = ((deltaBeats % n) + n) % n;
    for (auto& b : beats)
    {
        const int zeroBased = juce::jlimit(0, n - 1, b.beatInBar - 1);
        b.beatInBar = ((zeroBased + shift) % n) + 1;
    }

    int curBar = 0;
    bool seenFirstDownbeat = false;
    for (auto& b : beats)
    {
        if (b.beatInBar == 1)
        {
            if (seenFirstDownbeat)
                ++curBar;
            seenFirstDownbeat = true;
        }
        b.barIndex = curBar;
    }
}

void BeatMap::recomputeBarsAndLocalBpm() noexcept
{
    if (beats.empty())
        return;

    std::sort(beats.begin(), beats.end(), [](const BeatMarker& a, const BeatMarker& b)
    {
        return a.timeSec < b.timeSec;
    });

    const int bpb = std::max(1, beatsPerBar);
    std::vector<double> intervals;
    intervals.reserve(beats.size());
    for (size_t i = 0; i + 1 < beats.size(); ++i)
    {
        const double dt = beats[i + 1].timeSec - beats[i].timeSec;
        if (dt > 0.15 && dt < 2.5)
        {
            beats[i].localBpm = juce::jlimit(30.0, 300.0, 60.0 / dt);
            intervals.push_back(dt);
        }
        else if (averageBpm >= 30.0)
        {
            beats[i].localBpm = averageBpm;
        }
    }
    if (beats.size() >= 2)
        beats.back().localBpm = beats[beats.size() - 2].localBpm;

    if (!intervals.empty())
    {
        std::nth_element(intervals.begin(), intervals.begin() + intervals.size() / 2, intervals.end());
        const double medDt = intervals[intervals.size() / 2];
        if (medDt > 0.15)
            averageBpm = juce::jlimit(30.0, 300.0, 60.0 / medDt);
    }

    int curBar = 0;
    bool started = false;
    for (size_t i = 0; i < beats.size(); ++i)
    {
        if (beats[i].beatInBar < 1 || beats[i].beatInBar > bpb)
            beats[i].beatInBar = static_cast<int>(i % static_cast<size_t>(bpb)) + 1;
        if (beats[i].beatInBar == 1)
        {
            if (started)
                ++curBar;
            started = true;
        }
        beats[i].barIndex = curBar;
    }
}

juce::File BeatMap::getBeatsFileForSongFolder(const juce::File& songFolder)
{
    return songFolder.getChildFile("beats.json");
}

bool BeatMap::saveToFile(const juce::File& file) const
{
    auto parent = file.getParentDirectory();
    if (!parent.isDirectory() && !parent.createDirectory())
        return false;

    juce::DynamicObject::Ptr root = new juce::DynamicObject();
    root->setProperty("version", version);
    root->setProperty("sourceFile", sourceFile);
    root->setProperty("channelMode", channelMode);
    root->setProperty("averageBpm", std::round(averageBpm * 100.0) / 100.0);
    root->setProperty("beatsPerBar", beatsPerBar);
    root->setProperty("confidence", std::round(confidence * 1000.0) / 1000.0);

    juce::Array<juce::var> beatArr;
    beatArr.ensureStorageAllocated(static_cast<int>(beats.size()));
    for (const auto& b : beats)
    {
        juce::DynamicObject::Ptr bObj = new juce::DynamicObject();
        bObj->setProperty("t", std::round(b.timeSec * 10000.0) / 10000.0);
        bObj->setProperty("beat", b.beatInBar);
        bObj->setProperty("bar", b.barIndex);
        bObj->setProperty("bpm", std::round(b.localBpm * 100.0) / 100.0);
        bObj->setProperty("strength", std::round(b.strength * 1000.0) / 1000.0);
        beatArr.add(juce::var(bObj.get()));
    }
    root->setProperty("beats", beatArr);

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

bool BeatMap::loadFromFile(const juce::File& file, BeatMap& outMap)
{
    if (!file.existsAsFile())
        return false;

    const auto parsed = juce::JSON::parse(file.loadFileAsString());
    const auto* root = parsed.getDynamicObject();
    if (root == nullptr)
        return false;

    BeatMap loaded;
    loaded.version = root->hasProperty("version") ? static_cast<int>(root->getProperty("version")) : 1;
    loaded.sourceFile = root->getProperty("sourceFile").toString();
    loaded.channelMode = root->getProperty("channelMode").toString();
    if (loaded.channelMode.isEmpty())
        loaded.channelMode = "auto";
    loaded.averageBpm = root->hasProperty("averageBpm")
        ? juce::jlimit(30.0, 300.0, static_cast<double>(root->getProperty("averageBpm")))
        : 120.0;
    loaded.beatsPerBar = root->hasProperty("beatsPerBar")
        ? juce::jlimit(1, 16, static_cast<int>(root->getProperty("beatsPerBar")))
        : 4;
    loaded.confidence = root->hasProperty("confidence")
        ? juce::jlimit(0.0, 1.0, static_cast<double>(root->getProperty("confidence")))
        : 0.0;

    if (const auto* arr = root->getProperty("beats").getArray())
    {
        loaded.beats.reserve(static_cast<size_t>(arr->size()));
        for (const auto& item : *arr)
        {
            if (const auto* bObj = item.getDynamicObject())
            {
                BeatMarker m;
                m.timeSec = std::max(0.0, static_cast<double>(bObj->getProperty("t")));
                m.beatInBar = bObj->hasProperty("beat")
                    ? juce::jlimit(1, loaded.beatsPerBar, static_cast<int>(bObj->getProperty("beat")))
                    : 1;
                m.barIndex = bObj->hasProperty("bar")
                    ? std::max(0, static_cast<int>(bObj->getProperty("bar")))
                    : 0;
                m.localBpm = bObj->hasProperty("bpm")
                    ? juce::jlimit(30.0, 300.0, static_cast<double>(bObj->getProperty("bpm")))
                    : loaded.averageBpm;
                m.strength = bObj->hasProperty("strength")
                    ? juce::jlimit(0.0, 1.0, static_cast<double>(bObj->getProperty("strength")))
                    : 1.0;
                loaded.beats.push_back(m);
            }
        }
    }

    if (!loaded.beats.empty())
    {
        std::sort(loaded.beats.begin(), loaded.beats.end(),
                  [](const BeatMarker& a, const BeatMarker& b) { return a.timeSec < b.timeSec; });
    }

    if (!loaded.isValid())
        return false;

    outMap = std::move(loaded);
    return true;
}

} // namespace stage
