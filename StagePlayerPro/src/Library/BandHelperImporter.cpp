#include "BandHelperImporter.h"
#include "Engine/TrackTypes.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <unordered_map>

namespace stage
{

namespace
{

bool isAllAsciiDigits(const juce::String& text) noexcept
{
    if (text.isEmpty())
        return false;
    for (int i = 0; i < text.length(); ++i)
    {
        const auto ch = text[i];
        if (ch < '0' || ch > '9')
            return false;
    }
    return true;
}

bool isTruthyBandHelperFlag(const juce::var& v) noexcept
{
    if (v.isBool())
        return static_cast<bool>(v);
    if (v.isInt() || v.isInt64())
        return static_cast<juce::int64>(v) != 0;
    const juce::String s = v.toString().trim();
    return s == "1" || s.equalsIgnoreCase("true");
}

void appendUniqueString(juce::StringArray& arr, const juce::String& value)
{
    const juce::String trimmed = value.trim();
    if (trimmed.isEmpty())
        return;
    for (const auto& existing : arr)
    {
        if (existing.equalsIgnoreCase(trimmed))
            return;
    }
    arr.add(trimmed);
}

void appendUniqueInt(std::vector<int>& vec, int value)
{
    if (value < 1)
        return;
    if (std::find(vec.begin(), vec.end(), value) == vec.end())
        vec.push_back(value);
}

juce::String stripParentheticalGroups(const juce::String& input)
{
    juce::String out;
    out.preallocateBytes(static_cast<size_t>(input.getNumBytesAsUTF8()));
    int depth = 0;
    for (int i = 0; i < input.length(); ++i)
    {
        const auto ch = input[i];
        if (ch == '(')
        {
            ++depth;
        }
        else if (ch == ')')
        {
            if (depth > 0)
                --depth;
        }
        else if (depth == 0)
        {
            out << ch;
        }
    }
    return out.trim();
}

/**
 * Zerlegt das BandHelper-Feld midi_preset.osc_messages in einzelne Einträge.
 * Format: "<deviceId>|<oscAddress>|<arg(type)>" getrennt durch Zeilenumbruch oder Komma.
 * Kommas innerhalb eines Songtitels bleiben erhalten, weil nur vor einem neuen "<id>|/"-Muster getrennt wird.
 */
std::vector<juce::String> splitBandHelperOscEntries(const juce::String& raw)
{
    std::vector<juce::String> entries;
    const auto lines = juce::StringArray::fromLines(raw);
    for (const auto& rawLine : lines)
    {
        const juce::String line = rawLine.trim();
        if (line.isEmpty())
            continue;

        const auto commaParts = juce::StringArray::fromTokens(line, ",", {});
        juce::String current;
        for (const auto& part : commaParts)
        {
            const juce::String trimmedPart = part.trim();
            const bool startsNewRecord = trimmedPart.contains("|/");
            if (current.isEmpty())
            {
                current = part;
            }
            else if (startsNewRecord)
            {
                if (current.trim().isNotEmpty())
                    entries.push_back(current.trim());
                current = part;
            }
            else
            {
                current << "," << part;
            }
        }
        if (current.trim().isNotEmpty())
            entries.push_back(current.trim());
    }
    return entries;
}

juce::String stripBandHelperOscTypeSuffix(const juce::String& rawArg, char& outTypeHint)
{
    outTypeHint = '\0';
    juce::String arg = rawArg.trim();
    if (arg.length() >= 3 && arg.endsWithChar(')') && arg[arg.length() - 3] == '(')
    {
        const juce::juce_wchar tag = juce::CharacterFunctions::toLowerCase(arg[arg.length() - 2]);
        if (tag == 's' || tag == 'i' || tag == 'f' || tag == 'b' || tag == 't')
        {
            outTypeHint = static_cast<char>(tag);
            arg = arg.dropLastCharacters(3).trim();
        }
    }
    return arg;
}

struct PrecomputedLibraryEntry
{
    const SongLibraryItem* item { nullptr };
    juce::String normTitle;
    juce::String normFolder;
    juce::String normTitleNoParens;
    juce::String normFolderNoParens;
};

const SongLibraryItem* findByNormalizedKey(const std::vector<PrecomputedLibraryEntry>& entries,
                                           const juce::String& normKey,
                                           bool allowStrippedParens)
{
    if (normKey.isEmpty())
        return nullptr;

    for (const auto& e : entries)
    {
        if (e.normTitle == normKey || e.normFolder == normKey)
            return e.item;
    }

    if (allowStrippedParens)
    {
        for (const auto& e : entries)
        {
            if ((e.normTitleNoParens.isNotEmpty() && e.normTitleNoParens == normKey)
                || (e.normFolderNoParens.isNotEmpty() && e.normFolderNoParens == normKey))
            {
                return e.item;
            }
        }
    }

    return nullptr;
}

} // namespace

juce::String BandHelperImporter::normalizeMatchKey(const juce::String& input)
{
    juce::String lower = input.trim().toLowerCase();
    juce::String out;
    out.preallocateBytes(static_cast<size_t>(lower.getNumBytesAsUTF8()) + 8u);

    bool prevSpace = false;
    auto pushSpace = [&]()
    {
        if (!prevSpace && out.isNotEmpty())
        {
            out << ' ';
            prevSpace = true;
        }
    };

    for (int i = 0; i < lower.length(); ++i)
    {
        const uint32_t cp = static_cast<uint32_t>(lower[i]);

        // Apostrophe & Anführungszeichen ersatzlos entfernen (z. B. Can't / Can´t / Don’t)
        if (cp == '\'' || cp == '`' || cp == '"'
            || cp == 0x00B4 || cp == 0x2018 || cp == 0x2019 || cp == 0x2032
            || cp == 0x201C || cp == 0x201D)
        {
            continue;
        }

        // Deutsche Umlaute & gängige Diakritika normalisieren
        switch (cp)
        {
            case 0x00E4: out << "ae"; prevSpace = false; continue; // ä
            case 0x00F6: out << "oe"; prevSpace = false; continue; // ö
            case 0x00FC: out << "ue"; prevSpace = false; continue; // ü
            case 0x00DF: out << "ss"; prevSpace = false; continue; // ß
            case 0x00E9: case 0x00E8: case 0x00EA: case 0x00EB:
                out << 'e'; prevSpace = false; continue;
            case 0x00E1: case 0x00E0: case 0x00E2:
                out << 'a'; prevSpace = false; continue;
            case 0x00ED: case 0x00EC: case 0x00EE:
                out << 'i'; prevSpace = false; continue;
            case 0x00F3: case 0x00F2: case 0x00F4:
                out << 'o'; prevSpace = false; continue;
            case 0x00FA: case 0x00F9: case 0x00FB:
                out << 'u'; prevSpace = false; continue;
            case 0x00F1:
                out << 'n'; prevSpace = false; continue;
            case 0x00E7:
                out << 'c'; prevSpace = false; continue;
            default:
                break;
        }

        if (juce::CharacterFunctions::isLetterOrDigit(lower[i]))
        {
            out << lower[i];
            prevSpace = false;
        }
        else
        {
            pushSpace();
        }
    }

    return out.trim();
}

void BandHelperImporter::extractStagePlayerOscTargets(const juce::String& oscMessagesField,
                                                      juce::StringArray& outNameTargets,
                                                      std::vector<int>& outIdTargets)
{
    if (oscMessagesField.trim().isEmpty())
        return;

    const auto entries = splitBandHelperOscEntries(oscMessagesField);
    for (const auto& entry : entries)
    {
        const auto parts = juce::StringArray::fromTokens(entry, "|", {});
        if (parts.size() < 2)
            continue;

        juce::String addr = parts[1].trim();
        while (addr.length() > 1 && addr.endsWithChar('/'))
            addr = addr.dropLastCharacters(1);
        const juce::String addrLower = addr.toLowerCase();

        if (!addrLower.startsWith("/stageplayer/song"))
            continue;

        juce::String rawArg;
        if (parts.size() >= 3)
        {
            rawArg = parts[2];
            for (int i = 3; i < parts.size(); ++i)
                rawArg << "|" << parts[i];
        }

        char typeHint = '\0';
        const juce::String arg = stripBandHelperOscTypeSuffix(rawArg, typeHint);

        if (addrLower == "/stageplayer/song/id")
        {
            if (isAllAsciiDigits(arg))
                appendUniqueInt(outIdTargets, arg.getIntValue());
            else if (typeHint == 'f')
            {
                const int parsedId = static_cast<int>(std::lround(arg.getDoubleValue()));
                if (parsedId >= 1)
                    appendUniqueInt(outIdTargets, parsedId);
            }
        }
        else if (addrLower == "/stageplayer/song/name")
        {
            appendUniqueString(outNameTargets, arg);
        }
        else if (addrLower == "/stageplayer/song")
        {
            if (typeHint == 'i')
            {
                if (isAllAsciiDigits(arg))
                    appendUniqueInt(outIdTargets, arg.getIntValue());
            }
            else if (typeHint == 'f')
            {
                const int parsedId = static_cast<int>(std::lround(arg.getDoubleValue()));
                if (parsedId >= 1)
                    appendUniqueInt(outIdTargets, parsedId);
            }
            else if (arg.isNotEmpty())
            {
                appendUniqueString(outNameTargets, arg);
                if (isAllAsciiDigits(arg))
                    appendUniqueInt(outIdTargets, arg.getIntValue());
            }
        }
        else if (addrLower.startsWith("/stageplayer/song/"))
        {
            const juce::String rest = addr.substring(18).trim();
            if (rest.isNotEmpty())
            {
                appendUniqueString(outNameTargets, rest);
                if (isAllAsciiDigits(rest))
                    appendUniqueInt(outIdTargets, rest.getIntValue());
            }
        }
    }
}

BandHelperParseResult BandHelperImporter::parseFromFile(const juce::File& file,
                                                        const SongLibraryManager& library)
{
    BandHelperParseResult result;
    result.sourceName = file.getFileName();

    if (!file.existsAsFile())
    {
        result.errorMessage = utf8("BandHelper-Datei wurde nicht gefunden: ") + file.getFullPathName();
        return result;
    }

    const juce::String content = file.loadFileAsString();
    if (content.trim().isEmpty())
    {
        result.errorMessage = utf8("Die ausgewählte Datei ist leer.");
        return result;
    }

    return parseFromJsonString(content, library, file.getFileName());
}

BandHelperParseResult BandHelperImporter::parseFromJsonString(const juce::String& jsonText,
                                                              const SongLibraryManager& library,
                                                              const juce::String& sourceName)
{
    BandHelperParseResult result;
    result.sourceName = sourceName;

    juce::var parsedVar;
    const juce::Result parseRes = juce::JSON::parse(jsonText, parsedVar);
    if (parseRes.failed() || !parsedVar.isObject())
    {
        result.errorMessage = utf8("Ungültige JSON-Datei: ")
                            + (parseRes.failed() ? parseRes.getErrorMessage() : utf8("Kein JSON-Objekt."));
        return result;
    }

    const auto* rootObj = parsedVar.getDynamicObject();
    if (rootObj == nullptr)
    {
        result.errorMessage = utf8("Ungültiges BandHelper-Dateiformat.");
        return result;
    }

    const auto* setListTable = rootObj->getProperty("set_list").getDynamicObject();
    if (setListTable == nullptr || setListTable->getProperties().isEmpty())
    {
        result.errorMessage = utf8("Keine BandHelper-Setlisten (\"set_list\") in dieser Datei gefunden.");
        return result;
    }

    // 1. Set- und Pausen-Namen einlesen (BandHelper speichert leere Tabellen als [] -> nullptr-safe)
    std::map<juce::String, juce::String> setNames;
    if (const auto* snObj = rootObj->getProperty("set_list_set_name").getDynamicObject())
    {
        for (const auto& prop : snObj->getProperties())
        {
            if (const auto* entry = prop.value.getDynamicObject())
                setNames[prop.name.toString()] = entry->getProperty("name").toString().trim();
        }
    }

    std::map<juce::String, juce::String> pauseNames;
    if (const auto* pnObj = rootObj->getProperty("set_list_pause_name").getDynamicObject())
    {
        for (const auto& prop : pnObj->getProperties())
        {
            if (const auto* entry = prop.value.getDynamicObject())
                pauseNames[prop.name.toString()] = entry->getProperty("name").toString().trim();
        }
    }

    // 2. StagePlayer-OSC-Ziele aus midi_preset vorab parsen
    struct PresetOscTargets
    {
        juce::StringArray names;
        std::vector<int> ids;
    };
    std::unordered_map<juce::String, PresetOscTargets> presetOscMap;
    if (const auto* mpObj = rootObj->getProperty("midi_preset").getDynamicObject())
    {
        for (const auto& prop : mpObj->getProperties())
        {
            if (const auto* entry = prop.value.getDynamicObject())
            {
                const juce::String oscField = entry->getProperty("osc_messages").toString();
                if (oscField.isEmpty())
                    continue;
                PresetOscTargets targets;
                extractStagePlayerOscTargets(oscField, targets.names, targets.ids);
                if (!targets.names.isEmpty() || !targets.ids.empty())
                    presetOscMap[prop.name.toString()] = std::move(targets);
            }
        }
    }

    // 3. Songs einlesen inkl. verknüpfter StagePlayer-OSC-Presets
    std::unordered_map<juce::String, BandHelperSongInfo> songMap;
    if (const auto* sTable = rootObj->getProperty("song").getDynamicObject())
    {
        for (const auto& prop : sTable->getProperties())
        {
            if (const auto* entry = prop.value.getDynamicObject())
            {
                BandHelperSongInfo info;
                info.id = prop.name.toString();
                info.name = entry->getProperty("name").toString().trim();
                info.artist = entry->getProperty("artist").toString().trim();

                const juce::String midiPresetsRaw = entry->getProperty("midi_presets").toString();
                if (midiPresetsRaw.isNotEmpty())
                {
                    const auto presetIds = juce::StringArray::fromTokens(midiPresetsRaw, ",", {});
                    for (const auto& pidRaw : presetIds)
                    {
                        const juce::String pid = pidRaw.trim();
                        const auto it = presetOscMap.find(pid);
                        if (it != presetOscMap.end())
                        {
                            for (const auto& n : it->second.names)
                                appendUniqueString(info.oscSongTargets, n);
                            for (int oscId : it->second.ids)
                                appendUniqueInt(info.oscSongIds, oscId);
                        }
                    }
                }

                songMap[info.id] = std::move(info);
            }
        }
    }

    // 4. Normalisierte Schlüssel für die lokale StagePlayer-Bibliothek einmalig vorberechnen
    std::vector<PrecomputedLibraryEntry> libEntries;
    const auto& rawLib = library.getLibraryItems();
    libEntries.reserve(rawLib.size());
    for (const auto& item : rawLib)
    {
        PrecomputedLibraryEntry pe;
        pe.item = &item;
        pe.normTitle = normalizeMatchKey(item.title);
        pe.normFolder = normalizeMatchKey(item.folderName);
        const juce::String strippedTitle = stripParentheticalGroups(item.title);
        const juce::String strippedFolder = stripParentheticalGroups(item.folderName);
        if (strippedTitle.isNotEmpty())
            pe.normTitleNoParens = normalizeMatchKey(strippedTitle);
        if (strippedFolder.isNotEmpty())
            pe.normFolderNoParens = normalizeMatchKey(strippedFolder);
        libEntries.push_back(std::move(pe));
    }

    auto matchSong = [&](const BandHelperSongInfo& bhSong,
                         const SongLibraryItem*& outMatched,
                         BandHelperMatchSource& outSource)
    {
        outMatched = nullptr;
        outSource = BandHelperMatchSource::Unmatched;

        // Priorität 1: Verknüpftes StagePlayer-OSC-Preset (/stageplayer/song*)
        for (const auto& oscName : bhSong.oscSongTargets)
        {
            if (const auto* found = library.findByNameOrFolder(oscName))
            {
                outMatched = found;
                outSource = BandHelperMatchSource::OscPreset;
                return;
            }
            const juce::String normOsc = normalizeMatchKey(oscName);
            if (const auto* foundNorm = findByNormalizedKey(libEntries, normOsc, true))
            {
                outMatched = foundNorm;
                outSource = BandHelperMatchSource::OscPreset;
                return;
            }
        }
        for (int oscId : bhSong.oscSongIds)
        {
            if (const auto* found = library.getByLibraryNumber(oscId))
            {
                outMatched = found;
                outSource = BandHelperMatchSource::OscPreset;
                return;
            }
        }

        if (bhSong.name.isEmpty())
            return;

        // Priorität 2: Exakter Name / Ordnername
        if (const auto* found = library.findByNameOrFolder(bhSong.name))
        {
            outMatched = found;
            outSource = BandHelperMatchSource::ExactName;
            return;
        }

        // Priorität 3: Normalisierter Name (Umlaute, Akzente, Apostrophe, Satzzeichen, Klammerzusätze)
        const juce::String normName = normalizeMatchKey(bhSong.name);
        if (const auto* found = findByNormalizedKey(libEntries, normName, false))
        {
            outMatched = found;
            outSource = BandHelperMatchSource::NormalizedName;
            return;
        }

        const juce::String stripped = stripParentheticalGroups(bhSong.name);
        if (stripped.isNotEmpty() && stripped != bhSong.name)
        {
            const juce::String normStripped = normalizeMatchKey(stripped);
            if (const auto* found = findByNormalizedKey(libEntries, normStripped, true))
            {
                outMatched = found;
                outSource = BandHelperMatchSource::NormalizedName;
                return;
            }
        }
    };

    // 5. Alle Setlisten parsen
    for (const auto& prop : setListTable->getProperties())
    {
        const auto* slObj = prop.value.getDynamicObject();
        if (slObj == nullptr)
            continue;

        BandHelperSetlist sl;
        sl.id = prop.name.toString();
        sl.name = slObj->getProperty("name").toString().trim();
        if (sl.name.isEmpty())
            sl.name = "BandHelper Setlist " + sl.id;
        sl.notes = slObj->getProperty("notes").toString().trim();
        sl.dateUpdated = slObj->getProperty("date_updated").toString().trim();
        sl.favorite = isTruthyBandHelperFlag(slObj->getProperty("favorite"));

        const juce::String songsRaw = slObj->getProperty("songs").toString();
        const auto tokenStrings = juce::StringArray::fromTokens(songsRaw, ",", {});
        sl.tokens.reserve(static_cast<size_t>(tokenStrings.size()));

        for (const auto& rawTok : tokenStrings)
        {
            const juce::String tok = rawTok.trim();
            if (tok.isEmpty() || tok == "/" || tok == "+" || tok == "*")
                continue;

            BandHelperSetlistToken entry;
            if (tok == "-")
            {
                entry.kind = BandHelperSetlistToken::Kind::SetBreak;
                entry.rawId = {};
                entry.label = {};
                ++sl.setBreakCount;
                sl.tokens.push_back(std::move(entry));
            }
            else if (tok.startsWithChar('-'))
            {
                entry.kind = BandHelperSetlistToken::Kind::SetBreak;
                entry.rawId = tok.substring(1).trim();
                const auto it = setNames.find(entry.rawId);
                entry.label = (it != setNames.end()) ? it->second : juce::String();
                ++sl.setBreakCount;
                sl.tokens.push_back(std::move(entry));
            }
            else if (tok == "~")
            {
                entry.kind = BandHelperSetlistToken::Kind::Pause;
                entry.rawId = {};
                entry.label = "Pause";
                sl.tokens.push_back(std::move(entry));
            }
            else if (tok.startsWithChar('~'))
            {
                entry.kind = BandHelperSetlistToken::Kind::Pause;
                entry.rawId = tok.substring(1).trim();
                const auto it = pauseNames.find(entry.rawId);
                entry.label = (it != pauseNames.end() && it->second.isNotEmpty()) ? it->second : juce::String("Pause");
                sl.tokens.push_back(std::move(entry));
            }
            else
            {
                entry.kind = BandHelperSetlistToken::Kind::Song;
                entry.rawId = tok;
                ++sl.totalSongs;

                const auto sIt = songMap.find(tok);
                if (sIt != songMap.end())
                {
                    entry.label = sIt->second.name.isNotEmpty() ? sIt->second.name : tok;
                    entry.artist = sIt->second.artist;
                    const SongLibraryItem* matched = nullptr;
                    BandHelperMatchSource source = BandHelperMatchSource::Unmatched;
                    matchSong(sIt->second, matched, source);
                    entry.matchSource = source;
                    if (matched != nullptr)
                    {
                        entry.matchedFolderName = matched->folderName;
                        entry.matchedTitle = matched->title;
                        ++sl.matchedSongs;
                    }
                }
                else
                {
                    entry.label = tok;
                    entry.matchSource = BandHelperMatchSource::Unmatched;
                }

                sl.tokens.push_back(std::move(entry));
            }
        }

        result.setlists.push_back(std::move(sl));
    }

    // Sortierung: Favoriten zuerst, dann neuestes date_updated absteigend, dann Name natürlich aufsteigend
    std::sort(result.setlists.begin(),
              result.setlists.end(),
              [](const BandHelperSetlist& a, const BandHelperSetlist& b)
              {
                  if (a.favorite != b.favorite)
                      return a.favorite && !b.favorite;
                  if (a.dateUpdated != b.dateUpdated)
                      return a.dateUpdated > b.dateUpdated;
                  return a.name.compareNatural(b.name) < 0;
              });

    result.ok = true;
    return result;
}

PlaylistData BandHelperImporter::buildPlaylistData(const BandHelperSetlist& setlist,
                                                   const BandHelperImportOptions& options)
{
    PlaylistData pl;
    pl.name = setlist.name.trim().isNotEmpty() ? setlist.name.trim() : juce::String("BandHelper Setlist");

    int totalSetBreaks = 0;
    int totalPauses = 0;
    bool onlySetBreakIsUnnamed = false;
    for (const auto& t : setlist.tokens)
    {
        if (t.kind == BandHelperSetlistToken::Kind::SetBreak)
        {
            ++totalSetBreaks;
            onlySetBreakIsUnnamed = t.label.isEmpty();
        }
        else if (t.kind == BandHelperSetlistToken::Kind::Pause)
        {
            ++totalPauses;
        }
    }

    const bool suppressLoneUnnamedLeadSet =
        (totalSetBreaks == 1 && onlySetBreakIsUnnamed && (!options.includePauses || totalPauses == 0));

    int unnamedRoundIdx = 0;
    for (const auto& t : setlist.tokens)
    {
        if (t.kind == BandHelperSetlistToken::Kind::SetBreak)
        {
            if (options.includeRounds && !suppressLoneUnnamedLeadSet)
            {
                const juce::String roundTitle = t.label.isNotEmpty()
                    ? t.label
                    : ("Runde " + juce::String(++unnamedRoundIdx));
                pl.entries.push_back(PlaylistEntry::makeRound(roundTitle));
            }
        }
        else if (t.kind == BandHelperSetlistToken::Kind::Pause)
        {
            if (options.includeRounds && options.includePauses)
            {
                const juce::String pauseTitle = t.label.isNotEmpty() ? t.label : juce::String("Pause");
                pl.entries.push_back(PlaylistEntry::makeRound(pauseTitle));
            }
        }
        else if (t.kind == BandHelperSetlistToken::Kind::Song)
        {
            if (t.matchedFolderName.isNotEmpty())
                pl.entries.push_back(PlaylistEntry::makeSong(t.matchedFolderName));
        }
    }

    if (options.skipEmptyRounds && !pl.entries.empty())
    {
        std::vector<PlaylistEntry> filtered;
        filtered.reserve(pl.entries.size());
        for (size_t i = 0; i < pl.entries.size(); ++i)
        {
            if (!pl.entries[i].isRoundMarker)
            {
                filtered.push_back(std::move(pl.entries[i]));
                continue;
            }

            bool hasSongBeforeNextRound = false;
            for (size_t j = i + 1; j < pl.entries.size(); ++j)
            {
                if (pl.entries[j].isRoundMarker)
                    break;
                hasSongBeforeNextRound = true;
                break;
            }
            if (hasSongBeforeNextRound)
                filtered.push_back(std::move(pl.entries[i]));
        }
        pl.entries = std::move(filtered);
    }

    return pl;
}

} // namespace stage
