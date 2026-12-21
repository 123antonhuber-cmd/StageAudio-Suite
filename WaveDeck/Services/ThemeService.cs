using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Effects;

namespace WaveDeck.Services;

public sealed class ThemeDefinition
{
    public string Key { get; init; } = "Cyan";
    public string DisplayName { get; init; } = "Studio Cyan";
    public bool IsNeonGlow { get; init; }
    public Color GlowColor { get; init; }
    public Color Swatch { get; init; }
    public Color BgPrimary { get; init; }
    public Color BgPanel { get; init; }
    public Color BgHeader { get; init; }
    public Color BgInset { get; init; }
    public Color Border { get; init; }
    public Color Accent { get; init; }
    public Color AccentDark { get; init; }
    public Color AccentSoft { get; init; }
    public Color Accent2 { get; init; }
    public Color WavePlayed { get; init; }
    public Color WaveCore { get; init; }

    public SolidColorBrush SwatchBrush => Freeze(new SolidColorBrush(Swatch));

    public override string ToString() => DisplayName;

    private static SolidColorBrush Freeze(SolidColorBrush b) { b.Freeze(); return b; }
}

public static class ThemeService
{
    public static readonly IReadOnlyList<ThemeDefinition> Themes =
    [
        new ThemeDefinition
        {
            Key = "Cyan",
            DisplayName = "Studio Cyan (Blau)",
            Swatch = Color.FromRgb(56, 189, 248),
            BgPrimary = Color.FromRgb(13, 17, 24),
            BgPanel = Color.FromRgb(20, 25, 36),
            BgHeader = Color.FromRgb(26, 33, 49),
            BgInset = Color.FromRgb(12, 16, 24),
            Border = Color.FromRgb(38, 52, 74),
            Accent = Color.FromRgb(56, 189, 248),
            AccentDark = Color.FromRgb(2, 132, 199),
            AccentSoft = Color.FromRgb(20, 56, 88),
            Accent2 = Color.FromRgb(45, 212, 191),
            WavePlayed = Color.FromRgb(56, 189, 248),
            WaveCore = Color.FromRgb(125, 211, 252)
        },
        new ThemeDefinition
        {
            Key = "Emerald",
            DisplayName = "Studio Grün (Smaragd)",
            Swatch = Color.FromRgb(16, 185, 129),
            BgPrimary = Color.FromRgb(11, 20, 18),
            BgPanel = Color.FromRgb(17, 30, 27),
            BgHeader = Color.FromRgb(22, 42, 37),
            BgInset = Color.FromRgb(10, 18, 16),
            Border = Color.FromRgb(32, 74, 62),
            Accent = Color.FromRgb(52, 211, 153),
            AccentDark = Color.FromRgb(5, 150, 105),
            AccentSoft = Color.FromRgb(15, 64, 50),
            Accent2 = Color.FromRgb(163, 230, 53),
            WavePlayed = Color.FromRgb(16, 185, 129),
            WaveCore = Color.FromRgb(110, 231, 183)
        },
        new ThemeDefinition
        {
            Key = "Amber",
            DisplayName = "Studio Orange (Amber)",
            Swatch = Color.FromRgb(245, 158, 11),
            BgPrimary = Color.FromRgb(21, 16, 12),
            BgPanel = Color.FromRgb(31, 24, 18),
            BgHeader = Color.FromRgb(44, 33, 22),
            BgInset = Color.FromRgb(17, 13, 10),
            Border = Color.FromRgb(82, 58, 30),
            Accent = Color.FromRgb(251, 191, 36),
            AccentDark = Color.FromRgb(217, 119, 6),
            AccentSoft = Color.FromRgb(74, 46, 14),
            Accent2 = Color.FromRgb(251, 146, 60),
            WavePlayed = Color.FromRgb(245, 158, 11),
            WaveCore = Color.FromRgb(253, 224, 71)
        },
        new ThemeDefinition
        {
            Key = "Crimson",
            DisplayName = "Studio Rot (Karmesin)",
            Swatch = Color.FromRgb(244, 63, 94),
            BgPrimary = Color.FromRgb(22, 13, 17),
            BgPanel = Color.FromRgb(34, 19, 25),
            BgHeader = Color.FromRgb(48, 25, 34),
            BgInset = Color.FromRgb(18, 10, 14),
            Border = Color.FromRgb(88, 38, 54),
            Accent = Color.FromRgb(251, 113, 133),
            AccentDark = Color.FromRgb(225, 29, 72),
            AccentSoft = Color.FromRgb(82, 22, 42),
            Accent2 = Color.FromRgb(244, 114, 182),
            WavePlayed = Color.FromRgb(244, 63, 94),
            WaveCore = Color.FromRgb(253, 164, 175)
        },
        new ThemeDefinition
        {
            Key = "Violet",
            DisplayName = "Studio Violett (Lila)",
            Swatch = Color.FromRgb(168, 85, 247),
            BgPrimary = Color.FromRgb(17, 14, 26),
            BgPanel = Color.FromRgb(26, 21, 40),
            BgHeader = Color.FromRgb(36, 28, 56),
            BgInset = Color.FromRgb(14, 11, 22),
            Border = Color.FromRgb(66, 48, 98),
            Accent = Color.FromRgb(192, 132, 252),
            AccentDark = Color.FromRgb(147, 51, 234),
            AccentSoft = Color.FromRgb(58, 28, 94),
            Accent2 = Color.FromRgb(56, 189, 248),
            WavePlayed = Color.FromRgb(168, 85, 247),
            WaveCore = Color.FromRgb(216, 180, 254)
        },
        new ThemeDefinition
        {
            Key = "Cobalt",
            DisplayName = "Studio Silber / Eisblau",
            Swatch = Color.FromRgb(148, 163, 184),
            BgPrimary = Color.FromRgb(18, 20, 24),
            BgPanel = Color.FromRgb(28, 31, 38),
            BgHeader = Color.FromRgb(38, 42, 52),
            BgInset = Color.FromRgb(14, 16, 20),
            Border = Color.FromRgb(71, 79, 94),
            Accent = Color.FromRgb(203, 213, 225),
            AccentDark = Color.FromRgb(71, 85, 105),
            AccentSoft = Color.FromRgb(51, 61, 77),
            Accent2 = Color.FromRgb(96, 165, 250),
            WavePlayed = Color.FromRgb(148, 163, 184),
            WaveCore = Color.FromRgb(226, 232, 240)
        },
        new ThemeDefinition
        {
            Key = "NeonCyan",
            DisplayName = "⚡ Neon Glow Cyan (Laser-Blau)",
            IsNeonGlow = true,
            GlowColor = Color.FromRgb(0, 245, 255),
            Swatch = Color.FromRgb(0, 245, 255),
            BgPrimary = Color.FromRgb(6, 9, 17),
            BgPanel = Color.FromRgb(10, 15, 28),
            BgHeader = Color.FromRgb(13, 24, 42),
            BgInset = Color.FromRgb(5, 8, 15),
            Border = Color.FromRgb(0, 184, 212),
            Accent = Color.FromRgb(0, 245, 255),
            AccentDark = Color.FromRgb(0, 153, 184),
            AccentSoft = Color.FromRgb(7, 52, 69),
            Accent2 = Color.FromRgb(123, 97, 255),
            WavePlayed = Color.FromRgb(0, 245, 255),
            WaveCore = Color.FromRgb(186, 252, 255)
        },
        new ThemeDefinition
        {
            Key = "NeonMagenta",
            DisplayName = "⚡ Neon Glow Pink (Cyber-Magenta)",
            IsNeonGlow = true,
            GlowColor = Color.FromRgb(255, 46, 245),
            Swatch = Color.FromRgb(255, 46, 245),
            BgPrimary = Color.FromRgb(12, 6, 17),
            BgPanel = Color.FromRgb(20, 10, 28),
            BgHeader = Color.FromRgb(32, 13, 44),
            BgInset = Color.FromRgb(9, 4, 14),
            Border = Color.FromRgb(214, 31, 207),
            Accent = Color.FromRgb(255, 46, 245),
            AccentDark = Color.FromRgb(192, 0, 184),
            AccentSoft = Color.FromRgb(59, 10, 62),
            Accent2 = Color.FromRgb(0, 229, 255),
            WavePlayed = Color.FromRgb(255, 46, 245),
            WaveCore = Color.FromRgb(255, 194, 252)
        },
        new ThemeDefinition
        {
            Key = "NeonLime",
            DisplayName = "⚡ Neon Glow Grün (Matrix-Lime)",
            IsNeonGlow = true,
            GlowColor = Color.FromRgb(57, 255, 20),
            Swatch = Color.FromRgb(57, 255, 20),
            BgPrimary = Color.FromRgb(6, 13, 8),
            BgPanel = Color.FromRgb(10, 20, 13),
            BgHeader = Color.FromRgb(14, 32, 18),
            BgInset = Color.FromRgb(5, 10, 6),
            Border = Color.FromRgb(34, 197, 27),
            Accent = Color.FromRgb(57, 255, 20),
            AccentDark = Color.FromRgb(22, 163, 16),
            AccentSoft = Color.FromRgb(12, 56, 14),
            Accent2 = Color.FromRgb(0, 255, 200),
            WavePlayed = Color.FromRgb(57, 255, 20),
            WaveCore = Color.FromRgb(198, 255, 184)
        },
        new ThemeDefinition
        {
            Key = "NeonOrange",
            DisplayName = "⚡ Neon Glow Orange (Laser-Amber)",
            IsNeonGlow = true,
            GlowColor = Color.FromRgb(255, 136, 0),
            Swatch = Color.FromRgb(255, 136, 0),
            BgPrimary = Color.FromRgb(15, 9, 5),
            BgPanel = Color.FromRgb(24, 14, 8),
            BgHeader = Color.FromRgb(36, 20, 10),
            BgInset = Color.FromRgb(12, 7, 4),
            Border = Color.FromRgb(230, 106, 0),
            Accent = Color.FromRgb(255, 136, 0),
            AccentDark = Color.FromRgb(200, 80, 0),
            AccentSoft = Color.FromRgb(63, 28, 5),
            Accent2 = Color.FromRgb(255, 230, 0),
            WavePlayed = Color.FromRgb(255, 136, 0),
            WaveCore = Color.FromRgb(255, 214, 153)
        },
        new ThemeDefinition
        {
            Key = "NeonViolet",
            DisplayName = "⚡ Neon Glow Violett (Ultraviolett)",
            IsNeonGlow = true,
            GlowColor = Color.FromRgb(191, 64, 255),
            Swatch = Color.FromRgb(191, 64, 255),
            BgPrimary = Color.FromRgb(10, 6, 18),
            BgPanel = Color.FromRgb(16, 10, 29),
            BgHeader = Color.FromRgb(26, 14, 46),
            BgInset = Color.FromRgb(8, 4, 15),
            Border = Color.FromRgb(157, 53, 232),
            Accent = Color.FromRgb(191, 64, 255),
            AccentDark = Color.FromRgb(126, 34, 206),
            AccentSoft = Color.FromRgb(45, 14, 74),
            Accent2 = Color.FromRgb(255, 60, 172),
            WavePlayed = Color.FromRgb(191, 64, 255),
            WaveCore = Color.FromRgb(233, 186, 255)
        },
        new ThemeDefinition
        {
            Key = "NeonRed",
            DisplayName = "⚡ Neon Glow Rot (Laser-Crimson)",
            IsNeonGlow = true,
            GlowColor = Color.FromRgb(255, 30, 77),
            Swatch = Color.FromRgb(255, 30, 77),
            BgPrimary = Color.FromRgb(16, 6, 9),
            BgPanel = Color.FromRgb(25, 10, 14),
            BgHeader = Color.FromRgb(38, 12, 20),
            BgInset = Color.FromRgb(12, 4, 7),
            Border = Color.FromRgb(217, 20, 62),
            Accent = Color.FromRgb(255, 30, 77),
            AccentDark = Color.FromRgb(185, 0, 40),
            AccentSoft = Color.FromRgb(66, 8, 22),
            Accent2 = Color.FromRgb(255, 122, 0),
            WavePlayed = Color.FromRgb(255, 30, 77),
            WaveCore = Color.FromRgb(255, 179, 196)
        }
    ];

    public static ThemeDefinition CurrentTheme { get; private set; } = Themes[0];

    public static string GetDefaultThemeKeyForInstance(int instanceNumber) => instanceNumber switch
    {
        1 => "Cyan",
        2 => "Emerald",
        3 => "Amber",
        4 => "Crimson",
        5 => "Violet",
        _ => "Cobalt"
    };

    public static ThemeDefinition GetTheme(string? key)
    {
        if (!string.IsNullOrWhiteSpace(key))
        {
            var found = Themes.FirstOrDefault(t => string.Equals(t.Key, key, StringComparison.OrdinalIgnoreCase));
            if (found != null) return found;
        }
        return Themes[0];
    }

    public static ThemeDefinition ApplyTheme(string? key)
    {
        var theme = GetTheme(key);
        CurrentTheme = theme;
        var res = Application.Current?.Resources;
        if (res != null)
        {
            Color glowCol = theme.IsNeonGlow ? theme.GlowColor : theme.Accent;

            res["ThemeBgPrimary"] = Freeze(new SolidColorBrush(theme.BgPrimary));
            res["ThemeBgPanel"] = Freeze(new SolidColorBrush(theme.BgPanel));
            res["ThemeBgHeader"] = Freeze(new SolidColorBrush(theme.BgHeader));
            res["ThemeBgInset"] = Freeze(new SolidColorBrush(theme.BgInset));
            res["ThemeBorder"] = Freeze(new SolidColorBrush(theme.Border));
            res["ThemeAccent"] = Freeze(new SolidColorBrush(theme.Accent));
            res["ThemeAccentDark"] = Freeze(new SolidColorBrush(theme.AccentDark));
            res["ThemeAccentSoft"] = Freeze(new SolidColorBrush(theme.AccentSoft));

            // 4-Tier Visual Hierarchy (Player Hero -> Middle Playlist/Mixer -> Recessed Browsers -> Chrome)
            res["ThemePlayerBg"] = Freeze(new SolidColorBrush(Blend(theme.BgPanel, theme.Accent, theme.IsNeonGlow ? 0.09 : 0.05)));
            res["ThemePlayerBorder"] = Freeze(new SolidColorBrush(theme.IsNeonGlow ? theme.Accent : Blend(theme.Border, theme.Accent, 0.72)));
            res["ThemePlayerGlowEffect"] = theme.IsNeonGlow
                ? FreezeEffect(new DropShadowEffect
                {
                    ShadowDepth = 0,
                    Color = glowCol,
                    BlurRadius = 16,
                    Opacity = 0.55
                })
                : null;

            res["ThemeMidBg"] = Freeze(new SolidColorBrush(theme.BgPanel));
            res["ThemeMidHeader"] = Freeze(new SolidColorBrush(theme.BgHeader));
            res["ThemeMidBorder"] = Freeze(new SolidColorBrush(Blend(theme.BgPanel, theme.Border, theme.IsNeonGlow ? 0.54 : 0.78)));

            res["ThemeBrowserBg"] = Freeze(new SolidColorBrush(Blend(theme.BgPrimary, theme.BgInset, 0.65)));
            res["ThemeBrowserHeader"] = Freeze(new SolidColorBrush(Blend(theme.BgPrimary, theme.BgHeader, 0.55)));
            res["ThemeBrowserBorder"] = Freeze(new SolidColorBrush(Blend(theme.BgPrimary, theme.Border, theme.IsNeonGlow ? 0.28 : 0.48)));
            res["ThemeBrowserFooterBg"] = Freeze(new SolidColorBrush(theme.BgInset));

            res["ThemeChromeBg"] = Freeze(new SolidColorBrush(Blend(theme.BgPrimary, theme.BgPanel, 0.55)));
            res["ThemeChromeBorder"] = Freeze(new SolidColorBrush(Blend(theme.BgPrimary, theme.Border, theme.IsNeonGlow ? 0.34 : 0.55)));

            // Controls & Secondary Accent (harmonized with each theme!)
            res["ThemeControlBg"] = Freeze(new SolidColorBrush(Blend(theme.BgInset, theme.BgHeader, 0.72)));
            res["ThemeControlBorder"] = Freeze(new SolidColorBrush(Blend(theme.BgPanel, theme.Border, theme.IsNeonGlow ? 0.42 : 0.70)));

            res["ThemeAccent2"] = Freeze(new SolidColorBrush(theme.Accent2));
            res["ThemeAccent2Dark"] = Freeze(new SolidColorBrush(Blend(theme.BgInset, theme.Accent2, 0.58)));
            res["ThemeAccent2Soft"] = Freeze(new SolidColorBrush(Blend(theme.BgInset, theme.Accent2, 0.22)));
            res["ThemeAccent2Border"] = Freeze(new SolidColorBrush(Blend(theme.BgInset, theme.Accent2, theme.IsNeonGlow ? 0.85 : 0.70)));
            res["ThemeAccent2Text"] = Freeze(new SolidColorBrush(Blend(Colors.White, theme.Accent2, 0.28)));

            res["ThemeGlowColor"] = glowCol;
            res["ThemeGlowEffect"] = theme.IsNeonGlow
                ? FreezeEffect(new DropShadowEffect
                {
                    ShadowDepth = 0,
                    Color = glowCol,
                    BlurRadius = 14,
                    Opacity = 0.80
                })
                : null;
            res["ThemeSubtleGlowEffect"] = theme.IsNeonGlow
                ? FreezeEffect(new DropShadowEffect
                {
                    ShadowDepth = 0,
                    Color = glowCol,
                    BlurRadius = 8,
                    Opacity = 0.55
                })
                : null;
        }

        return theme;
    }

    public static Color Blend(Color a, Color b, double t)
    {
        t = Math.Clamp(t, 0.0, 1.0);
        return Color.FromRgb(
            (byte)Math.Round(a.R + (b.R - a.R) * t),
            (byte)Math.Round(a.G + (b.G - a.G) * t),
            (byte)Math.Round(a.B + (b.B - a.B) * t));
    }

    private static SolidColorBrush Freeze(SolidColorBrush b) { b.Freeze(); return b; }
    private static DropShadowEffect FreezeEffect(DropShadowEffect e) { e.Freeze(); return e; }
}
