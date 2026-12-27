import 'package:flutter/material.dart';

import '../../models/stagebook_models.dart';

/// Complete visual design specification for StageBook.
class StageDesignTheme {
  const StageDesignTheme({
    required this.preset,
    required this.name,
    required this.subtitle,
    required this.brightness,
    required this.bgMain,
    required this.bgSurface,
    required this.bgElevated,
    required this.border,
    required this.textPrimary,
    required this.textMuted,
    required this.cyan,
    required this.green,
    required this.amber,
    required this.red,
    required this.purple,
    required this.pink,
    required this.setHeaderBg,
    required this.setHeaderBorder,
    required this.setHeaderBadgeBg,
    required this.setHeaderBadgeFg,
    required this.selectedRowTint,
    required this.rowDivider,
    this.cardRadius = 8.0,
  });

  final StageThemePreset preset;
  final String name;
  final String subtitle;
  final Brightness brightness;
  final Color bgMain;
  final Color bgSurface;
  final Color bgElevated;
  final Color border;
  final Color textPrimary;
  final Color textMuted;
  final Color cyan; // primary accent
  final Color green;
  final Color amber;
  final Color red;
  final Color purple;
  final Color pink;
  final Color setHeaderBg;
  final Color setHeaderBorder;
  final Color setHeaderBadgeBg;
  final Color setHeaderBadgeFg;
  final Color selectedRowTint;
  final Color rowDivider;
  final double cardRadius;

  bool get isLight => brightness == Brightness.light;
}

const List<StageDesignTheme> kStageDesignThemes = [
  StageDesignTheme(
    preset: StageThemePreset.stageDark,
    name: 'Stage Dark (Cyan)',
    subtitle: 'Ausgewogenes dunkles Bühnen-Design mit Cyan-Akzenten',
    brightness: Brightness.dark,
    bgMain: Color(0xFF12151C),
    bgSurface: Color(0xFF1B202B),
    bgElevated: Color(0xFF232A38),
    border: Color(0xFF2E3748),
    textPrimary: Color(0xFFF1F5F9),
    textMuted: Color(0xFF94A3B8),
    cyan: Color(0xFF22D3EE),
    green: Color(0xFF22C55E),
    amber: Color(0xFFF59E0B),
    red: Color(0xFFEF4444),
    purple: Color(0xFFA78BFA),
    pink: Color(0xFFEC4899),
    setHeaderBg: Color(0xFF1C2536),
    setHeaderBorder: Color(0xFF334155),
    setHeaderBadgeBg: Color(0xFF0F172A),
    setHeaderBadgeFg: Color(0xFF93C5FD),
    selectedRowTint: Color(0xFF1D3557),
    rowDivider: Color(0x45E2E8F0),
    cardRadius: 8.0,
  ),
  StageDesignTheme(
    preset: StageThemePreset.oledBlack,
    name: 'OLED Bühnen-Schwarz',
    subtitle: 'Tiefschwarzer Hintergrund & warme Amber-Akzente ohne Blenden',
    brightness: Brightness.dark,
    bgMain: Color(0xFF000000),
    bgSurface: Color(0xFF0B0C10),
    bgElevated: Color(0xFF16181F),
    border: Color(0xFF2B2F3A),
    textPrimary: Color(0xFFFFFFFF),
    textMuted: Color(0xFFA1A1AA),
    cyan: Color(0xFFF59E0B),
    green: Color(0xFF4ADE80),
    amber: Color(0xFFFACC15),
    red: Color(0xFFF87171),
    purple: Color(0xFFC084FC),
    pink: Color(0xFFF472B6),
    setHeaderBg: Color(0xFF141108),
    setHeaderBorder: Color(0xFF423210),
    setHeaderBadgeBg: Color(0xFF000000),
    setHeaderBadgeFg: Color(0xFFFCD34D),
    selectedRowTint: Color(0xFF2C2208),
    rowDivider: Color(0x3DF4F4F5),
    cardRadius: 6.0,
  ),
  StageDesignTheme(
    preset: StageThemePreset.studioWarm,
    name: 'Studio Warm (Kupfer)',
    subtitle: 'Warme Anthrazit-Töne mit Gold- und Kupfer-Kontrasten',
    brightness: Brightness.dark,
    bgMain: Color(0xFF171412),
    bgSurface: Color(0xFF221D1A),
    bgElevated: Color(0xFF2D2622),
    border: Color(0xFF443933),
    textPrimary: Color(0xFFFAF5F0),
    textMuted: Color(0xFFB8A99E),
    cyan: Color(0xFFF97316),
    green: Color(0xFF34D399),
    amber: Color(0xFFFBBF24),
    red: Color(0xFFFB7185),
    purple: Color(0xFFD8B4FE),
    pink: Color(0xFFF472B6),
    setHeaderBg: Color(0xFF2B221B),
    setHeaderBorder: Color(0xFF574436),
    setHeaderBadgeBg: Color(0xFF18130F),
    setHeaderBadgeFg: Color(0xFFFDBA74),
    selectedRowTint: Color(0xFF3B2414),
    rowDivider: Color(0x40F5E6D8),
    cardRadius: 10.0,
  ),
  StageDesignTheme(
    preset: StageThemePreset.midnightBlue,
    name: 'Midnight Indigo',
    subtitle: 'Tiefes Nachtblau mit klaren Sky- und Violett-Akzenten',
    brightness: Brightness.dark,
    bgMain: Color(0xFF0A1022),
    bgSurface: Color(0xFF111B36),
    bgElevated: Color(0xFF1A274A),
    border: Color(0xFF2C3F6E),
    textPrimary: Color(0xFFF0F6FF),
    textMuted: Color(0xFF9AB0D4),
    cyan: Color(0xFF38BDF8),
    green: Color(0xFF2DD4BF),
    amber: Color(0xFFFBBF24),
    red: Color(0xFFF87171),
    purple: Color(0xFF818CF8),
    pink: Color(0xFFF472B6),
    setHeaderBg: Color(0xFF16254A),
    setHeaderBorder: Color(0xFF36508A),
    setHeaderBadgeBg: Color(0xFF0A1022),
    setHeaderBadgeFg: Color(0xFF7DD3FC),
    selectedRowTint: Color(0xFF1E3A6E),
    rowDivider: Color(0x45CFE2FF),
    cardRadius: 10.0,
  ),
  StageDesignTheme(
    preset: StageThemePreset.daylightContrast,
    name: 'Open-Air Tageslicht',
    subtitle: 'Kontrastreiches helles Design für Sonnenlicht & Nachmittags-Gigs',
    brightness: Brightness.light,
    bgMain: Color(0xFFEFF3F8),
    bgSurface: Color(0xFFFFFFFF),
    bgElevated: Color(0xFFF4F7FB),
    border: Color(0xFFCBD5E1),
    textPrimary: Color(0xFF0F172A),
    textMuted: Color(0xFF475569),
    cyan: Color(0xFF0284C7),
    green: Color(0xFF15803D),
    amber: Color(0xFFB45309),
    red: Color(0xFFDC2626),
    purple: Color(0xFF7C3AED),
    pink: Color(0xFFDB2777),
    setHeaderBg: Color(0xFFE2E8F0),
    setHeaderBorder: Color(0xFF94A3B8),
    setHeaderBadgeBg: Color(0xFFFFFFFF),
    setHeaderBadgeFg: Color(0xFF0369A1),
    selectedRowTint: Color(0xFFDBEAFE),
    rowDivider: Color(0x4564748B),
    cardRadius: 8.0,
  ),
];

StageDesignTheme designThemeFor(StageThemePreset preset) {
  return kStageDesignThemes.firstWhere(
    (t) => t.preset == preset,
    orElse: () => kStageDesignThemes.first,
  );
}

String displayDensityLabel(StageDisplayDensity density) {
  switch (density) {
    case StageDisplayDensity.compact:
      return 'Kompakt';
    case StageDisplayDensity.standard:
      return 'Standard';
    case StageDisplayDensity.stageLarge:
      return 'Bühne Groß';
  }
}

/// Active theme tokens — dynamically updated whenever the user switches design.
class StageColors {
  StageColors._();

  static StageDesignTheme _active = kStageDesignThemes.first;

  static StageDesignTheme get activeTheme => _active;
  static bool get isLight => _active.isLight;

  static void applyPreset(StageThemePreset preset) {
    _active = designThemeFor(preset);
  }

  static Color get bgMain => _active.bgMain;
  static Color get bgSurface => _active.bgSurface;
  static Color get bgElevated => _active.bgElevated;
  static Color get border => _active.border;
  static Color get textPrimary => _active.textPrimary;
  static Color get textMuted => _active.textMuted;

  static Color get cyan => _active.cyan;
  static Color get green => _active.green;
  static Color get amber => _active.amber;
  static Color get red => _active.red;
  static Color get purple => _active.purple;
  static Color get pink => _active.pink;

  static Color get setHeaderBg => _active.setHeaderBg;
  static Color get setHeaderBorder => _active.setHeaderBorder;
  static Color get setHeaderBadgeBg => _active.setHeaderBadgeBg;
  static Color get setHeaderBadgeFg => _active.setHeaderBadgeFg;
  static Color get selectedRowTint => _active.selectedRowTint;
  static Color get rowDivider => _active.rowDivider;
}

class SingerColorEntry {
  const SingerColorEntry(this.label, this.color);
  final String label;
  final Color color;
}

/// Standard selectable swatch palette for custom singers, guitars, keys, etc.
const List<Color> kConfigurableColorSwatches = [
  Color(0xFFEC4899), // Pink
  Color(0xFF38BDF8), // Sky
  Color(0xFFF59E0B), // Amber
  Color(0xFF22C55E), // Green
  Color(0xFFA78BFA), // Violet
  Color(0xFF94A3B8), // Slate
  Color(0xFFFF7A1A), // Orange
  Color(0xFFF87171), // Coral Red
  Color(0xFF2DD4BF), // Teal
  Color(0xFFC084FC), // Purple
  Color(0xFFFACC15), // Yellow
  Color(0xFF22D3EE), // Cyan
  Color(0xFF4ADE80), // Mint
  Color(0xFF818CF8), // Indigo
  Color(0xFFF472B6), // Rose
  Color(0xFFE2E8F0), // Light Slate
];

/// Holds active user-configurable master-data palettes (updated by repository).
class StageParameterRegistry {
  StageParameterRegistry._();

  static List<NamedColorOption> _singers = defaultSingerOptions();
  static List<NamedColorOption> _guitars = defaultGuitarOptions();
  static List<NamedColorOption> _keys = defaultKeysOptions();
  static List<NamedColorOption> _genres = defaultGenreOptions();

  static List<NamedColorOption> get singers => List.unmodifiable(_singers);
  static List<NamedColorOption> get guitars => List.unmodifiable(_guitars);
  static List<NamedColorOption> get keys => List.unmodifiable(_keys);
  static List<NamedColorOption> get genres => List.unmodifiable(_genres);

  static void update({
    List<NamedColorOption>? singers,
    List<NamedColorOption>? guitars,
    List<NamedColorOption>? keys,
    List<NamedColorOption>? genres,
  }) {
    if (singers != null && singers.isNotEmpty) {
      _singers = singers.map((e) => e.copy()).toList();
    }
    if (guitars != null && guitars.isNotEmpty) {
      _guitars = guitars.map((e) => e.copy()).toList();
    }
    if (keys != null && keys.isNotEmpty) {
      _keys = keys.map((e) => e.copy()).toList();
    }
    if (genres != null && genres.isNotEmpty) {
      _genres = genres.map((e) => e.copy()).toList();
    }
  }

  static void resetDefaults() {
    _singers = defaultSingerOptions();
    _guitars = defaultGuitarOptions();
    _keys = defaultKeysOptions();
    _genres = defaultGenreOptions();
  }
}

List<SingerColorEntry> get kSingerColorLegend => StageParameterRegistry.singers
    .map((e) => SingerColorEntry(e.name, Color(e.colorValue)))
    .toList();

List<SingerColorEntry> get kGuitarColorLegend => StageParameterRegistry.guitars
    .map((e) => SingerColorEntry(e.name, Color(e.colorValue)))
    .toList();

List<SingerColorEntry> get kKeysColorLegend => StageParameterRegistry.keys
    .map((e) => SingerColorEntry(e.name, Color(e.colorValue)))
    .toList();

/// Returns a consistent, stage-readable highlight color for the song's singer.
Color? singerColorFor(String singerRaw) {
  final cleaned = singerRaw.trim().toLowerCase();
  if (cleaned.isEmpty) return null;
  for (final opt in StageParameterRegistry.singers) {
    if (opt.matches(singerRaw)) {
      return Color(opt.colorValue);
    }
  }
  return const Color(0xFF64748B);
}

const List<Color> _guitarFallbackPalette = [
  Color(0xFF4ADE80),
  Color(0xFFF472B6),
  Color(0xFF818CF8),
  Color(0xFFFACC15),
  Color(0xFF22D3EE),
];

/// Returns a consistent, stage-readable color for a guitar name.
Color? guitarColorFor(String guitarRaw) {
  final cleaned = guitarRaw.trim().toLowerCase();
  if (cleaned.isEmpty) return null;
  for (final opt in StageParameterRegistry.guitars) {
    if (opt.matches(guitarRaw)) {
      return Color(opt.colorValue);
    }
  }
  var hash = 0;
  for (final code in cleaned.codeUnits) {
    hash = (hash * 31 + code) & 0x7FFFFFFF;
  }
  return _guitarFallbackPalette[hash % _guitarFallbackPalette.length];
}

/// Returns a consistent color for a Keys patch / instrument name.
Color? keysColorFor(String keysRaw) {
  final cleaned = keysRaw.trim().toLowerCase();
  if (cleaned.isEmpty) return null;
  for (final opt in StageParameterRegistry.keys) {
    if (opt.matches(keysRaw)) {
      return Color(opt.colorValue);
    }
  }
  var hash = 0;
  for (final code in cleaned.codeUnits) {
    hash = (hash * 31 + code) & 0x7FFFFFFF;
  }
  return _guitarFallbackPalette[hash % _guitarFallbackPalette.length];
}

/// Returns a consistent, stage-readable color for a Genre / music style tag.
Color? genreColorFor(String genreRaw) {
  final cleaned = genreRaw.trim().toLowerCase();
  if (cleaned.isEmpty) return null;
  for (final opt in StageParameterRegistry.genres) {
    if (opt.name.trim().toLowerCase() == cleaned || opt.matches(genreRaw)) {
      return Color(opt.colorValue);
    }
  }
  var hash = 0;
  for (final code in cleaned.codeUnits) {
    hash = (hash * 31 + code) & 0x7FFFFFFF;
  }
  return kConfigurableColorSwatches[hash % kConfigurableColorSwatches.length];
}

class ContrastThemeColors {
  const ContrastThemeColors({
    required this.label,
    required this.background,
    required this.foreground,
    required this.accent,
  });

  final String label;
  final Color background;
  final Color foreground;
  final Color accent;
}

ContrastThemeColors contrastColorsFor(ContrastPreset preset) {
  switch (preset) {
    case ContrastPreset.yellowOnBlack:
      return const ContrastThemeColors(
        label: 'Gelb/Schwarz',
        background: Color(0xFF000000),
        foreground: Color(0xFFFFEA00),
        accent: Color(0xFF38BDF8),
      );
    case ContrastPreset.whiteOnBlack:
      return const ContrastThemeColors(
        label: 'Weiß/Schwarz',
        background: Color(0xFF000000),
        foreground: Color(0xFFFFFFFF),
        accent: Color(0xFF22D3EE),
      );
    case ContrastPreset.greenOnBlack:
      return const ContrastThemeColors(
        label: 'Grün/Schwarz',
        background: Color(0xFF000000),
        foreground: Color(0xFF4ADE80),
        accent: Color(0xFFFDE047),
      );
    case ContrastPreset.blackOnWhite:
      return const ContrastThemeColors(
        label: 'Schwarz/Weiß',
        background: Color(0xFFFFFFFF),
        foreground: Color(0xFF000000),
        accent: Color(0xFF0284C7),
      );
  }
}

class PersonalNotesPalette {
  const PersonalNotesPalette({
    required this.label,
    required this.background,
    required this.border,
    required this.icon,
    required this.text,
  });

  final String label;
  final Color background;
  final Color border;
  final Color icon;
  final Color text;
}

PersonalNotesPalette personalNotesPaletteFor(PersonalNotesColorScheme scheme) {
  final isLight = StageColors.isLight;
  switch (scheme) {
    case PersonalNotesColorScheme.globalTheme:
      return PersonalNotesPalette(
        label: 'Global (Design)',
        background: StageColors.cyan.withValues(alpha: isLight ? 0.12 : 0.15),
        border: StageColors.cyan.withValues(alpha: isLight ? 0.45 : 0.50),
        icon: StageColors.cyan,
        text: StageColors.textPrimary,
      );
    case PersonalNotesColorScheme.amber:
      return PersonalNotesPalette(
        label: 'Amber / Gelb',
        background: StageColors.amber.withValues(alpha: isLight ? 0.14 : 0.16),
        border: StageColors.amber.withValues(alpha: 0.50),
        icon: StageColors.amber,
        text: isLight ? const Color(0xFF451A03) : const Color(0xFFFDE68A),
      );
    case PersonalNotesColorScheme.cyan:
      return PersonalNotesPalette(
        label: 'Cyan / Blau',
        background: const Color(0xFF0EA5E9).withValues(alpha: isLight ? 0.12 : 0.16),
        border: const Color(0xFF38BDF8).withValues(alpha: 0.55),
        icon: isLight ? const Color(0xFF0284C7) : const Color(0xFF38BDF8),
        text: isLight ? const Color(0xFF0C4A6E) : const Color(0xFFE0F2FE),
      );
    case PersonalNotesColorScheme.green:
      return PersonalNotesPalette(
        label: 'Grün',
        background: StageColors.green.withValues(alpha: isLight ? 0.12 : 0.16),
        border: StageColors.green.withValues(alpha: 0.50),
        icon: StageColors.green,
        text: isLight ? const Color(0xFF14532D) : const Color(0xFFDCFCE7),
      );
    case PersonalNotesColorScheme.red:
      return PersonalNotesPalette(
        label: 'Rot / Signal',
        background: StageColors.red.withValues(alpha: isLight ? 0.12 : 0.18),
        border: StageColors.red.withValues(alpha: 0.55),
        icon: StageColors.red,
        text: isLight ? const Color(0xFF7F1D1D) : const Color(0xFFFEE2E2),
      );
    case PersonalNotesColorScheme.neutral:
      return PersonalNotesPalette(
        label: 'Neutral',
        background: StageColors.bgElevated,
        border: StageColors.border,
        icon: StageColors.textMuted,
        text: StageColors.textPrimary,
      );
    case PersonalNotesColorScheme.yellowOnBlack:
      return const PersonalNotesPalette(
        label: 'Gelb / Schwarz',
        background: Color(0xFF000000),
        border: Color(0xFFFACC15),
        icon: Color(0xFFFFEA00),
        text: Color(0xFFFFEA00),
      );
    case PersonalNotesColorScheme.whiteOnBlack:
      return const PersonalNotesPalette(
        label: 'Weiß / Schwarz',
        background: Color(0xFF000000),
        border: Color(0xFF94A3B8),
        icon: Color(0xFFFFFFFF),
        text: Color(0xFFFFFFFF),
      );
  }
}

ThemeData buildStageTheme(
  StageThemePreset preset, {
  StageDisplayDensity density = StageDisplayDensity.compact,
}) {
  final design = designThemeFor(preset);
  StageColors.applyPreset(preset);

  const visualDensity = VisualDensity.compact;

  final colorScheme = design.isLight
      ? ColorScheme.light(
          primary: design.cyan,
          secondary: design.amber,
          surface: design.bgSurface,
          error: design.red,
          onPrimary: Colors.white,
          onSecondary: Colors.white,
          onSurface: design.textPrimary,
          onError: Colors.white,
        )
      : ColorScheme.dark(
          primary: design.cyan,
          secondary: design.amber,
          surface: design.bgSurface,
          error: design.red,
          onPrimary: const Color(0xFF06131A),
          onSecondary: const Color(0xFF1A1002),
          onSurface: design.textPrimary,
          onError: Colors.white,
        );

  return ThemeData(
    useMaterial3: true,
    brightness: design.brightness,
    visualDensity: visualDensity,
    colorScheme: colorScheme,
    scaffoldBackgroundColor: design.bgMain,
    cardColor: design.bgSurface,
    dividerColor: design.border,
    dialogTheme: DialogThemeData(
      backgroundColor: design.bgSurface,
      surfaceTintColor: Colors.transparent,
      shape: RoundedRectangleBorder(
        borderRadius: BorderRadius.circular(design.cardRadius + 4),
        side: BorderSide(color: design.border),
      ),
    ),
    appBarTheme: AppBarTheme(
      backgroundColor: design.bgSurface,
      foregroundColor: design.textPrimary,
      elevation: 0,
    ),
    inputDecorationTheme: InputDecorationTheme(
      filled: true,
      fillColor: design.bgMain,
      border: OutlineInputBorder(
        borderRadius: BorderRadius.circular(design.cardRadius),
        borderSide: BorderSide(color: design.border),
      ),
      enabledBorder: OutlineInputBorder(
        borderRadius: BorderRadius.circular(design.cardRadius),
        borderSide: BorderSide(color: design.border),
      ),
      focusedBorder: OutlineInputBorder(
        borderRadius: BorderRadius.circular(design.cardRadius),
        borderSide: BorderSide(color: design.cyan, width: 1.5),
      ),
      contentPadding: const EdgeInsets.symmetric(horizontal: 12, vertical: 10),
      isDense: true,
    ),
    chipTheme: ChipThemeData(
      backgroundColor: design.bgElevated,
      selectedColor: design.cyan.withValues(alpha: design.isLight ? 0.18 : 0.22),
      side: BorderSide(color: design.border),
      labelStyle: TextStyle(color: design.textPrimary, fontSize: 12),
    ),
  );
}

ThemeData buildStageDarkTheme() => buildStageTheme(StageThemePreset.stageDark);
