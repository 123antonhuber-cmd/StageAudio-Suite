#pragma once

#include "Library/SongLibraryManager.h"
#include <juce_core/juce_core.h>
#include <vector>

namespace stage
{

enum class BandHelperMatchSource : int
{
    Unmatched      = 0,
    OscPreset      = 1,
    ExactName      = 2,
    NormalizedName = 3
};

struct BandHelperImportOptions
{
    bool includeRounds { true };
    bool includePauses { false };
    bool skipEmptyRounds { true };
    bool overwriteExistingByName { true };
};

struct BandHelperSongInfo
{
    juce::String id;
    juce::String name;
    juce::String artist;
    juce::StringArray oscSongTargets;
    std::vector<int> oscSongIds;
};

struct BandHelperSetlistToken
{
    enum class Kind : int
    {
        Song     = 0,
        SetBreak = 1,
        Pause    = 2
    };

    Kind kind { Kind::Song };
    juce::String rawId;
    juce::String label;
    juce::String artist;
    juce::String matchedFolderName;
    juce::String matchedTitle;
    BandHelperMatchSource matchSource { BandHelperMatchSource::Unmatched };
};

struct BandHelperSetlist
{
    juce::String id;
    juce::String name;
    juce::String notes;
    juce::String dateUpdated;
    bool favorite { false };
    std::vector<BandHelperSetlistToken> tokens;
    int totalSongs { 0 };
    int matchedSongs { 0 };
    int setBreakCount { 0 };
};

struct BandHelperParseResult
{
    bool ok { false };
    juce::String errorMessage;
    juce::String sourceName;
    std::vector<BandHelperSetlist> setlists;
};

/**
 * Reiner Parser & Song-Matcher für BandHelper-JSON-Exporte (ohne GUI-Abhängigkeit).
 * Unterstützt Setlisten, Sets/Runden (- / -<id>), Pausen (~ / ~<id>),
 * StagePlayer-OSC-Presets (/stageplayer/song*) sowie exaktes & normalisiertes Namens-Matching.
 */
class BandHelperImporter
{
public:
    static BandHelperParseResult parseFromFile(const juce::File& file,
                                               const SongLibraryManager& library);

    static BandHelperParseResult parseFromJsonString(const juce::String& jsonText,
                                                     const SongLibraryManager& library,
                                                     const juce::String& sourceName = {});

    static PlaylistData buildPlaylistData(const BandHelperSetlist& setlist,
                                          const BandHelperImportOptions& options);

    static juce::String normalizeMatchKey(const juce::String& input);

    static void extractStagePlayerOscTargets(const juce::String& oscMessagesField,
                                             juce::StringArray& outNameTargets,
                                             std::vector<int>& outIdTargets);
};

} // namespace stage
