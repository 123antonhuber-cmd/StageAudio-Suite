#pragma once

#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>
#include <array>

namespace wavedeck
{

// Safe UTF-8 literal helper to prevent MSVC/GCC codepage mojibake on Linux & Windows
inline juce::String u8(const char* utf8Literal)
{
    return juce::String::fromUTF8(utf8Literal);
}

struct ThemeDefinition
{
    const char* key;
    const char* displayName;
    bool isNeonGlow;
    uint32_t bgPrimary;
    uint32_t bgPanel;
    uint32_t bgHeader;
    uint32_t bgInset;
    uint32_t border;
    uint32_t accent;
    uint32_t accentDark;
    uint32_t accentSoft;
    uint32_t accent2;
    uint32_t wavePlayed;
    uint32_t waveCore;

    juce::Colour getBgPrimary() const noexcept   { return juce::Colour(bgPrimary); }
    juce::Colour getBgPanel() const noexcept     { return juce::Colour(bgPanel); }
    juce::Colour getBgHeader() const noexcept    { return juce::Colour(bgHeader); }
    juce::Colour getBgInset() const noexcept     { return juce::Colour(bgInset); }
    juce::Colour getBorder() const noexcept      { return juce::Colour(border); }
    juce::Colour getAccent() const noexcept      { return juce::Colour(accent); }
    juce::Colour getAccentDark() const noexcept  { return juce::Colour(accentDark); }
    juce::Colour getAccentSoft() const noexcept  { return juce::Colour(accentSoft); }
    juce::Colour getAccent2() const noexcept     { return juce::Colour(accent2); }
    juce::Colour getAccent2Soft() const noexcept { return juce::Colour(bgInset).interpolatedWith(juce::Colour(accent2), 0.24f); }
    juce::Colour getWavePlayed() const noexcept  { return juce::Colour(wavePlayed); }
    juce::Colour getWaveCore() const noexcept    { return juce::Colour(waveCore); }
};

inline const std::array<ThemeDefinition, 12>& getAllThemes()
{
    static const std::array<ThemeDefinition, 12> kThemes = {{
        { "Cyan",        "Studio Cyan (Blau)",      false, 0xff0d1118, 0xff141924, 0xff1a2131, 0xff0c1018, 0xff26344a, 0xff38bdf8, 0xff0284c7, 0xff143858, 0xff2dd4bf, 0xff38bdf8, 0xff7dd3fc },
        { "Emerald",     "Studio Gruen (Smaragd)",  false, 0xff0b1412, 0xff111e1b, 0xff162a25, 0xff0a1210, 0xff204a3e, 0xff34d399, 0xff059669, 0xff0f4032, 0xffa3e635, 0xff10b981, 0xff6ee7b7 },
        { "Amber",       "Studio Orange (Amber)",   false, 0xff15100c, 0xff1f1812, 0xff2c2116, 0xff110d0a, 0xff523a1e, 0xfffbbf24, 0xffd97706, 0xff4a2e0e, 0xfffb923c, 0xfff59e0b, 0xfffde047 },
        { "Crimson",     "Studio Rot (Karmesin)",   false, 0xff160d11, 0xff221319, 0xff301922, 0xff120a0e, 0xff582636, 0xfffb7185, 0xffe11d48, 0xff52162a, 0xfff472b6, 0xfff43f5e, 0xfffda4af },
        { "Violet",      "Studio Violett (Lila)",   false, 0xff110e1a, 0xff1a1528, 0xff241c38, 0xff0e0b16, 0xff423062, 0xffc084fc, 0xff9333ea, 0xff3a1c5e, 0xff38bdf8, 0xffa855f7, 0xffd8b4fe },
        { "Cobalt",      "Studio Graphit (Silber)", false, 0xff121419, 0xff181b22, 0xff21252f, 0xff0e1014, 0xff474f5e, 0xffcbd5e1, 0xff475569, 0xff333d4d, 0xff60a5fa, 0xff94a3b8, 0xffe2e8f0 },
        { "NeonCyan",    "Neon Cyan",               true,  0xff060b14, 0xff0a1220, 0xff0e1b2f, 0xff04080f, 0xff0088a8, 0xff00f5ff, 0xff0099b8, 0xff073445, 0xff7b61ff, 0xff00e5ff, 0xff99faff },
        { "NeonMagenta", "Neon Magenta",            true,  0xff0e0614, 0xff160b20, 0xff221030, 0xff09040e, 0xffa01ca8, 0xffff2ef5, 0xffc000b8, 0xff3b0a3e, 0xff00e5ff, 0xffff2ef5, 0xffffa6fb },
        { "NeonLime",    "Neon Lime",               true,  0xff060f08, 0xff0a170e, 0xff102415, 0xff040a06, 0xff1fa819, 0xff39ff14, 0xff16a310, 0xff0c380e, 0xff00ffc8, 0xff39ff14, 0xffb3ffa6 },
        { "NeonOrange",  "Neon Orange",             true,  0xff120a05, 0xff1a1008, 0xff28180c, 0xff0c0603, 0xffc46000, 0xffff8800, 0xffc85000, 0xff3f1c05, 0xffffe600, 0xffff8800, 0xffffd199 },
        { "NeonViolet",  "Neon Violett",            true,  0xff0b0614, 0xff120b22, 0xff1c1133, 0xff08040e, 0xff7c26c2, 0xffbf40ff, 0xff7e22ce, 0xff2d0e4a, 0xffff3cac, 0xffbf40ff, 0xffe4b3ff },
        { "NeonRed",     "Neon Rot",                true,  0xff140609, 0xff1d0a0e, 0xff2c1016, 0xff0e0406, 0xffb51232, 0xffff1e4d, 0xffb90028, 0xff420816, 0xffff7a00, 0xffff1e4d, 0xffff9cb1 }
    }};
    return kThemes;
}

inline const ThemeDefinition& findThemeByKey(const juce::String& key)
{
    const auto& themes = getAllThemes();
    for (const auto& t : themes)
    {
        if (key.equalsIgnoreCase(t.key))
            return t;
    }
    return themes[0];
}

inline juce::String getThemeDisplayName(const ThemeDefinition& t)
{
    if (juce::String(t.key) == "Emerald") return u8("Studio Gr\xc3\xbcn (Smaragd)");
    return juce::String(t.displayName);
}

} // namespace wavedeck
