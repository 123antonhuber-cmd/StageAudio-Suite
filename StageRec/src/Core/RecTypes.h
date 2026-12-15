#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <vector>

namespace stagerec
{

inline juce::String utf8(const char* literal)
{
    return juce::String::fromUTF8(literal);
}

constexpr int kMaxUsbChannels = 48;
constexpr int kMaxWingChannels = 40;

enum class AudioSourceMode
{
    StagePlayerBridge = 0,
    DirectAsio        = 1
};

enum class RecOutputFormat
{
    Wav24Split     = 0,
    Wav16Split     = 1,
    Flac24Split    = 2,
    PolyWav24Rf64  = 3
};

enum class StereoPairMode
{
    StereoFile    = 0,
    DualMonoFiles = 1
};

enum class RecTriggerMode
{
    ContinuousShow = 0,
    SongSync       = 1,
    Manual         = 2
};

struct RecTrackDef
{
    juce::String id;
    juce::String name;
    bool isStereo { false };
    int recInputChannel { 0 };     // 0-basiert (bei Stereo: ch und ch+1)
    int vscOutputChannel { -1 };   // -1 = Aus beim VSC; sonst 0-basiert
    int wingChannelNumber { 0 };   // 0 = kein ALT-Switch; 1..40 = /ch/{n}/in/set/altsrc
    bool armed { true };

    bool vscMuted { false };
    bool vscSolo { false };
    float vscGainDb { 0.0f };
};

struct RecProfile
{
    juce::String id;
    juce::String name;
    bool locked { false };

    std::vector<RecTrackDef> tracks;

    AudioSourceMode audioSourceMode { AudioSourceMode::StagePlayerBridge };
    juce::String directAudioDeviceStateXml;

    RecOutputFormat outputFormat { RecOutputFormat::Wav24Split };
    StereoPairMode stereoPairMode { StereoPairMode::StereoFile };
    juce::String recordingRootDir { "C:\\Daten\\Recordings" };

    RecTriggerMode recTriggerMode { RecTriggerMode::SongSync };
    int preRollSeconds { 3 };   // 0..10
    int postRollSeconds { 3 };  // 0..15

    bool wingOscEnabled { true };
    juce::String wingHost { "192.168.1.50" };
    int wingPort { 2223 };
    int vscSafetyTimeoutMinutes { 10 }; // 0..60 (0 = Aus)
};

inline juce::String sanitizeFilename(const juce::String& input)
{
    juce::String s = input.trim();
    if (s.isEmpty())
        return "Unbenannt";

    const juce::String forbidden = "\\/:*?\"<>|";
    juce::String out;
    bool lastUnderscore = false;
    for (int i = 0; i < s.length(); ++i)
    {
        const auto c = s[i];
        if (forbidden.containsChar(c) || c == '\r' || c == '\n' || c == '\t')
        {
            if (!lastUnderscore)
            {
                out << '_';
                lastUnderscore = true;
            }
        }
        else if (c == ' ')
        {
            if (!lastUnderscore)
            {
                out << '_';
                lastUnderscore = true;
            }
        }
        else
        {
            out << c;
            lastUnderscore = false;
        }
    }
    while (out.endsWithChar('_') || out.endsWithChar('.'))
        out = out.dropLastCharacters(1);
    return out.isNotEmpty() ? out : juce::String("Unbenannt");
}

inline RecProfile createSoundCelebrationWingDefaultProfile()
{
    RecProfile p;
    p.id = "sound_celebration_wing_default";
    p.name = utf8("Sound Celebration – WING (27ch)");
    p.locked = false;
    p.audioSourceMode = AudioSourceMode::StagePlayerBridge;
    p.outputFormat = RecOutputFormat::Wav24Split;
    p.stereoPairMode = StereoPairMode::StereoFile;
    p.recordingRootDir = "C:\\Daten\\Recordings";
    p.recTriggerMode = RecTriggerMode::SongSync;
    p.preRollSeconds = 3;
    p.postRollSeconds = 3;
    p.wingOscEnabled = true;
    p.wingHost = "192.168.1.50";
    p.wingPort = 2223;
    p.vscSafetyTimeoutMinutes = 10;

    auto addTrack = [&p](const char* id, const char* name, bool stereo, int rec0, int vsc0, int wingCh)
    {
        RecTrackDef t;
        t.id = id;
        t.name = utf8(name);
        t.isStereo = stereo;
        t.recInputChannel = rec0;
        t.vscOutputChannel = vsc0;
        t.wingChannelNumber = wingCh;
        t.armed = true;
        p.tracks.push_back(std::move(t));
    };

    // 19 Spuren = 27 Direct-Tap USB Recording-Kanaele (ohne Havarie, Ext.Player, Klick, Focusrite-Backup)
    addTrack("mic_joerg",     "MIC Joerg",         false, 0,  10, 1);
    addTrack("mic_wolfi",     "MIC Wolfi",         false, 1,  11, 2);
    addTrack("mic_toni",      "MIC Toni",          false, 2,  12, 3);
    addTrack("mic_kessy",     "MIC Kessy",         false, 3,  13, 4);
    addTrack("mic_bianca",    "MIC Bianca",        false, 4,  14, 5);
    addTrack("akkordeon",     "Akkordeon",         false, 5,  15, 9);
    addTrack("keys_oben",     "Keys oben",         true,  6,  16, 6);
    addTrack("keys_unten",    "Keys unten",        true,  8,  18, 7);
    addTrack("keys_expander", "Keys Expander",     true,  10, 20, 8);
    addTrack("helix_gitarre", "Helix (Gitarre)",   true,  12, 22, 10);
    addTrack("acoustik",      "Acoustik",          false, 14, 24, 11);
    addTrack("kick",          "Kick",              false, 15, 25, 12);
    addTrack("snare",         "Snare",             false, 16, 26, 13);
    addTrack("hihat",         "HiHat",             false, 17, 27, 14);
    addTrack("drums_td",      "Drums TD",          true,  18, 28, 15);
    addTrack("spd",           "SPD",               true,  20, 30, 16);
    addTrack("backing_track", "Backing Track",     true,  22, 32, 18);
    addTrack("bass",          "Bass",              false, 24, 34, 17);
    addTrack("main_1_pa",     "Main 1 (PA Summe)", true,  25, -1, 0);

    return p;
}

inline juce::String formatOutputFormatName(RecOutputFormat fmt)
{
    switch (fmt)
    {
        case RecOutputFormat::Wav24Split:    return "WAV 24-Bit (Einzelspuren)";
        case RecOutputFormat::Wav16Split:    return "WAV 16-Bit (Einzelspuren)";
        case RecOutputFormat::Flac24Split:   return "FLAC 24-Bit (Verlustfrei, Einzelspuren)";
        case RecOutputFormat::PolyWav24Rf64: return "Poly-WAV 24-Bit RF64 (Multitrack-Datei)";
        default:                             return "WAV 24-Bit";
    }
}

inline juce::String formatUsbChannelLabel(int zeroBasedChannel, bool isStereo)
{
    if (zeroBasedChannel < 0)
        return "Aus";
    if (isStereo)
        return "USB " + juce::String(zeroBasedChannel + 1) + "-" + juce::String(zeroBasedChannel + 2);
    return "USB " + juce::String(zeroBasedChannel + 1);
}

} // namespace stagerec
