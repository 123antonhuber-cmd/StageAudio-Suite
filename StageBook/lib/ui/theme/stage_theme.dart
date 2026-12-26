import 'package:flutter/material.dart';

import '../../models/stagebook_models.dart';

class StageColors {
  StageColors._();

  static const Color bgMain = Color(0xFF12151C);
  static const Color bgSurface = Color(0xFF1B202B);
  static const Color bgElevated = Color(0xFF232A38);
  static const Color border = Color(0xFF2E3748);
  static const Color textPrimary = Color(0xFFF1F5F9);
  static const Color textMuted = Color(0xFF94A3B8);

  static const Color cyan = Color(0xFF22D3EE);
  static const Color green = Color(0xFF22C55E);
  static const Color amber = Color(0xFFF59E0B);
  static const Color red = Color(0xFFEF4444);
  static const Color purple = Color(0xFFA78BFA);
  static const Color pink = Color(0xFFEC4899);
}

class SingerColorEntry {
  const SingerColorEntry(this.label, this.color);
  final String label;
  final Color color;
}

const List<SingerColorEntry> kSingerColorLegend = [
  SingerColorEntry('Frau / Sängerin', Color(0xFFEC4899)),
  SingerColorEntry('Toni', Color(0xFF38BDF8)),
  SingerColorEntry('Jörg / Fuegi', Color(0xFFF59E0B)),
  SingerColorEntry('Wolfi', Color(0xFF22C55E)),
  SingerColorEntry('Frank', Color(0xFFA78BFA)),
  SingerColorEntry('Instrumental', Color(0xFF94A3B8)),
];

/// Returns a consistent, stage-readable highlight color for the song's singer.
Color? singerColorFor(String singerRaw) {
  final cleaned = singerRaw.trim().toLowerCase();
  if (cleaned.isEmpty) return null;
  final primary = cleaned.split(RegExp(r'[/,]')).first.trim();
  if (primary.contains('frau') ||
      primary.contains('sängerin') ||
      primary.contains('saengerin') ||
      primary.contains('bianca') ||
      primary.contains('kessy')) {
    return const Color(0xFFEC4899); // Magenta/Pink
  }
  if (primary.contains('toni')) {
    return const Color(0xFF38BDF8); // Cyan/Sky
  }
  if (primary.contains('jörg') ||
      primary.contains('joerg') ||
      primary.contains('fuegi')) {
    return const Color(0xFFF59E0B); // Amber/Orange
  }
  if (primary.contains('wolfi')) {
    return const Color(0xFF22C55E); // Emerald Green
  }
  if (primary.contains('frank')) {
    return const Color(0xFFA78BFA); // Violet
  }
  if (primary.contains('instrumental') || primary.contains('intrumental')) {
    return const Color(0xFF94A3B8); // Slate Silver
  }
  return const Color(0xFF64748B);
}

const List<SingerColorEntry> kGuitarColorLegend = [
  SingerColorEntry('Acoustik', Color(0xFFF59E0B)),
  SingerColorEntry('12er', Color(0xFFFF7A1A)),
  SingerColorEntry('Tele', Color(0xFF38BDF8)),
  SingerColorEntry('Strat', Color(0xFFF87171)),
  SingerColorEntry('Cort', Color(0xFF2DD4BF)),
  SingerColorEntry('Godin', Color(0xFFC084FC)),
];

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
  if (cleaned.contains('acoust') ||
      cleaned.contains('akust') ||
      cleaned.contains('akoust')) {
    return const Color(0xFFF59E0B); // Warm Amber/Gold
  }
  if (cleaned.contains('12')) {
    return const Color(0xFFFF7A1A); // Vibrant Orange
  }
  if (cleaned.contains('tele')) {
    return const Color(0xFF38BDF8); // Sky Blue
  }
  if (cleaned.contains('strat')) {
    return const Color(0xFFF87171); // Fiesta Red/Coral
  }
  if (cleaned.contains('cort')) {
    return const Color(0xFF2DD4BF); // Emerald Teal
  }
  if (cleaned.contains('godin')) {
    return const Color(0xFFC084FC); // Violet
  }
  var hash = 0;
  for (final code in cleaned.codeUnits) {
    hash = (hash * 31 + code) & 0x7FFFFFFF;
  }
  return _guitarFallbackPalette[hash % _guitarFallbackPalette.length];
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

ThemeData buildStageDarkTheme() {
  const colorScheme = ColorScheme.dark(
    primary: StageColors.cyan,
    secondary: StageColors.amber,
    surface: StageColors.bgSurface,
    error: StageColors.red,
    onPrimary: Color(0xFF06131A),
    onSecondary: Color(0xFF1A1002),
    onSurface: StageColors.textPrimary,
    onError: Colors.white,
  );

  return ThemeData(
    useMaterial3: true,
    brightness: Brightness.dark,
    colorScheme: colorScheme,
    scaffoldBackgroundColor: StageColors.bgMain,
    cardColor: StageColors.bgSurface,
    dividerColor: StageColors.border,
    dialogTheme: const DialogThemeData(
      backgroundColor: StageColors.bgSurface,
      surfaceTintColor: Colors.transparent,
    ),
    appBarTheme: const AppBarTheme(
      backgroundColor: StageColors.bgSurface,
      foregroundColor: StageColors.textPrimary,
      elevation: 0,
    ),
    inputDecorationTheme: InputDecorationTheme(
      filled: true,
      fillColor: StageColors.bgMain,
      border: OutlineInputBorder(
        borderRadius: BorderRadius.circular(8),
        borderSide: const BorderSide(color: StageColors.border),
      ),
      enabledBorder: OutlineInputBorder(
        borderRadius: BorderRadius.circular(8),
        borderSide: const BorderSide(color: StageColors.border),
      ),
      focusedBorder: OutlineInputBorder(
        borderRadius: BorderRadius.circular(8),
        borderSide: const BorderSide(color: StageColors.cyan, width: 1.5),
      ),
      contentPadding: const EdgeInsets.symmetric(horizontal: 12, vertical: 10),
      isDense: true,
    ),
    chipTheme: ChipThemeData(
      backgroundColor: StageColors.bgElevated,
      selectedColor: StageColors.cyan.withValues(alpha: 0.22),
      side: const BorderSide(color: StageColors.border),
      labelStyle: const TextStyle(color: StageColors.textPrimary, fontSize: 12),
    ),
  );
}
