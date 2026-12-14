#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace stage
{

inline juce::String utf8(const char* text)
{
    return juce::String::fromUTF8(text);
}

enum class BuiltInAudioTrack : size_t
{
    Click   = 0,
    Bass    = 1,
    Backing = 2,
    Havarie = 3,
    Count   = 4
};

enum class BuiltInMidiTrack : size_t
{
    Tempo = 0,
    Fx    = 1,
    Light = 2,
    Count = 3
};

// Rückwärtskompatible Aliase
using AudioTrackId = BuiltInAudioTrack;
using MidiTrackId  = BuiltInMidiTrack;

inline constexpr size_t kDefaultAudioTracks = 4;
inline constexpr size_t kDefaultMidiTracks  = 3;

// Feste Echtzeit-Obergrenzen für 100 % allokationsfreien Audio-Callback
inline constexpr size_t kMaxAudioTrackSlots = 24;
inline constexpr size_t kMaxMidiTrackSlots  = 12;
inline constexpr int    kMaxPhysicalOutputs = 64;

/**
 * Frei erweiterbare Definition einer Audiospur (Standard-Spuren + eigene Zusatzspuren).
 */
struct AudioTrackDefinition
{
    juce::String id;                   // Eindeutige Kennung (z. B. "click", "keys")
    juce::String displayName;          // Anzeigename in UI (z. B. "Click", "Keys")
    juce::String description;          // Kurzbeschreibung
    juce::StringArray matchStems;      // Erkannte Dateinamen-Stämme/Aliase (z. B. {"havarie", "playback"})
    bool isStereo { true };            // false = Mono-Ausgang, true = Stereo-Ausgangspaar
    int defaultFirstOutputCh { 0 };    // 0-basiert: 0=Out1, 1=Out2, 2=Out3/4 ...
    bool isBuiltIn { false };          // Standardspur (nicht versehentlich löschbar)
};

/**
 * Frei erweiterbare Definition einer MIDI-Spur (Standard-Spuren + eigene Zusatzspuren).
 */
struct MidiTrackDefinition
{
    juce::String id;                   // Eindeutige Kennung (z. B. "tempo", "kemper")
    juce::String displayName;          // Anzeigename in UI (z. B. "Tempo", "Kemper")
    juce::String description;          // Kurzbeschreibung
    juce::StringArray matchStems;      // Erkannte Dateinamen-Stämme/Aliase (z. B. {"fx", "x32"})
    bool isBuiltIn { false };
};

inline std::vector<AudioTrackDefinition> createDefaultAudioTrackDefinitions()
{
    return {
        { "click",   utf8("Click/Cue"), utf8("Click & Cue (Stereo)"),
          { "click_cue", "clickcue", "klick_cue", "klickcue", "click", "klick", "cue", "cues" }, true, 0, true },
        { "bass",    utf8("Bass"),      utf8("Bass-Spur (Stereo)"),          { "bass" },                true, 2, true },
        { "backing", utf8("Backing"),   utf8("Backing-Tracks (Stereo)"),     { "backing" },             true, 4, true },
        { "havarie", utf8("Havarie"),   utf8("Havarie / Playback (Stereo)"), { "havarie", "playback" }, true, 6, true }
    };
}

inline std::vector<MidiTrackDefinition> createDefaultMidiTrackDefinitions()
{
    return {
        { "tempo", utf8("Tempo"), utf8("Tap-Tempo (Delay & Licht)"),     { "tempo" },          true },
        { "fx",    utf8("FX"),    utf8("Effekt-Schaltung (FX / X32)"),   { "fx", "x32" },      true },
        { "light", utf8("Licht"), utf8("Lichtszenen (Light / Licht)"),   { "light", "licht" }, true }
    };
}

} // namespace stage
