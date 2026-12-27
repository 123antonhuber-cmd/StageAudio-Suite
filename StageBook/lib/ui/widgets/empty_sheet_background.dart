import 'package:flutter/material.dart';

import '../../models/stagebook_models.dart';
import '../theme/stage_theme.dart';

String emptyBackgroundModeLabel(EmptySheetBackgroundMode mode) {
  switch (mode) {
    case EmptySheetBackgroundMode.editPrompt:
      return 'Bearbeiten wie bisher';
    case EmptySheetBackgroundMode.none:
      return 'Kein Hintergrund';
    case EmptySheetBackgroundMode.stageBookLogo:
      return 'StageBook-Logo (gedeckt)';
    case EmptySheetBackgroundMode.soundCelebrationLogo:
      return 'Sound Celebration Logo (gedeckt)';
    case EmptySheetBackgroundMode.songTitle:
      return 'Songtitel';
  }
}

/// Renders the configured empty-sheet background when a song has no assigned
/// document or personal lyrics for the active user.
class EmptySheetBackground extends StatelessWidget {
  const EmptySheetBackground({
    super.key,
    required this.mode,
    required this.song,
    required this.editContent,
    this.foregroundColor,
  });

  final EmptySheetBackgroundMode mode;
  final Song song;
  final Widget editContent;
  final Color? foregroundColor;

  @override
  Widget build(BuildContext context) {
    final fg = foregroundColor ?? StageColors.textMuted;

    switch (mode) {
      case EmptySheetBackgroundMode.editPrompt:
        return editContent;

      case EmptySheetBackgroundMode.none:
        return const SizedBox.expand();

      case EmptySheetBackgroundMode.stageBookLogo:
        return Center(
          child: Opacity(
            opacity: 0.22,
            child: Padding(
              padding: const EdgeInsets.all(32),
              child: Column(
                mainAxisSize: MainAxisSize.min,
                children: [
                  Icon(
                    Icons.library_music_rounded,
                    size: 92,
                    color: fg,
                  ),
                  const SizedBox(height: 14),
                  Text(
                    'StageBook',
                    textAlign: TextAlign.center,
                    style: TextStyle(
                      fontSize: 42,
                      fontWeight: FontWeight.w800,
                      letterSpacing: 1.5,
                      color: fg,
                    ),
                  ),
                ],
              ),
            ),
          ),
        );

      case EmptySheetBackgroundMode.soundCelebrationLogo:
        return Center(
          child: Opacity(
            opacity: 0.24,
            child: Padding(
              padding: const EdgeInsets.all(36),
              child: ConstrainedBox(
                constraints: const BoxConstraints(maxWidth: 460),
                child: Image.asset(
                  'assets/images/sound_celebration_logo.png',
                  fit: BoxFit.contain,
                  filterQuality: FilterQuality.medium,
                  errorBuilder: (_, _, _) => Text(
                    'Sound Celebration',
                    textAlign: TextAlign.center,
                    style: TextStyle(
                      fontSize: 38,
                      fontWeight: FontWeight.w800,
                      letterSpacing: 1.2,
                      color: fg,
                    ),
                  ),
                ),
              ),
            ),
          ),
        );

      case EmptySheetBackgroundMode.songTitle:
        final singerCol = song.primarySinger.isNotEmpty
            ? (singerColorFor(song.primarySinger) ?? fg)
            : fg;
        return Center(
          child: Padding(
            padding: const EdgeInsets.all(36),
            child: Column(
              mainAxisSize: MainAxisSize.min,
              children: [
                Text(
                  song.title,
                  textAlign: TextAlign.center,
                  style: TextStyle(
                    fontSize: 44,
                    fontWeight: FontWeight.w800,
                    height: 1.15,
                    color: fg.withValues(alpha: 0.42),
                  ),
                ),
                if (song.artist.trim().isNotEmpty) ...[
                  const SizedBox(height: 10),
                  Text(
                    song.artist.trim(),
                    textAlign: TextAlign.center,
                    style: TextStyle(
                      fontSize: 22,
                      fontWeight: FontWeight.w600,
                      color: fg.withValues(alpha: 0.30),
                    ),
                  ),
                ],
                const SizedBox(height: 18),
                Container(
                  width: 96,
                  height: 3,
                  decoration: BoxDecoration(
                    color: singerCol.withValues(alpha: 0.35),
                    borderRadius: BorderRadius.circular(2),
                  ),
                ),
              ],
            ),
          ),
        );
    }
  }
}
