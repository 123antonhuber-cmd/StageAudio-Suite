import 'package:flutter/material.dart';

import '../../models/stagebook_models.dart';
import '../../utils/setlist_editor_logic.dart';
import '../../utils/setlist_timing.dart';
import '../theme/stage_theme.dart';

/// Drag payload when dragging one or more songs from the right Song-Pool.
class SongPickerDragPayload {
  const SongPickerDragPayload(this.songs);
  final List<Song> songs;
}

/// Drag payload when dragging an existing song tile inside the Board View.
class BoardEntryDragPayload {
  const BoardEntryDragPayload({
    required this.entryId,
    required this.title,
    this.accentColor,
  });

  final String entryId;
  final String title;
  final Color? accentColor;
}

/// Slim proportional horizontal bar visualizing primary singer distribution in a set.
class SingerDistributionBar extends StatelessWidget {
  const SingerDistributionBar({
    super.key,
    required this.distribution,
    this.height = 4.5,
  });

  final Map<String, int> distribution;
  final double height;

  @override
  Widget build(BuildContext context) {
    if (distribution.isEmpty) return const SizedBox.shrink();
    final sorted = distribution.entries.toList()
      ..sort((a, b) => b.value.compareTo(a.value));
    final tooltipText =
        sorted.map((e) => '${e.key}: ${e.value}').join('  •  ');

    return Tooltip(
      message: 'Sänger-Verteilung: $tooltipText',
      child: ClipRRect(
        borderRadius: BorderRadius.circular(height),
        child: SizedBox(
          height: height,
          child: Row(
            children: [
              for (final item in sorted)
                Expanded(
                  flex: item.value,
                  child: Container(
                    color: singerColorFor(item.key) ?? const Color(0xFF475569),
                  ),
                ),
            ],
          ),
        ),
      ),
    );
  }
}

/// Slim progress bar showing set duration against an optional minute target.
class SetDurationProgressBar extends StatelessWidget {
  const SetDurationProgressBar({
    super.key,
    required this.durationSec,
    required this.targetDurationMin,
    this.height = 3.5,
  });

  final int durationSec;
  final int targetDurationMin;
  final double height;

  @override
  Widget build(BuildContext context) {
    if (targetDurationMin <= 0) return const SizedBox.shrink();
    final targetSec = targetDurationMin * 60;
    final ratio = durationSec / targetSec;
    final clamped = ratio.clamp(0.0, 1.0);
    final diffSec = durationSec - targetSec;

    final Color barColor;
    if (ratio < 0.90) {
      barColor = StageColors.green;
    } else if (ratio <= 1.05) {
      barColor = StageColors.cyan;
    } else if (ratio <= 1.15) {
      barColor = StageColors.amber;
    } else {
      barColor = StageColors.red;
    }

    final diffText = diffSec > 0
        ? '+${formatDurationClock(diffSec)} über Ziel'
        : '-${formatDurationClock(-diffSec)} bis Ziel';

    return Tooltip(
      message:
          '${formatDurationClock(durationSec)} / $targetDurationMin:00 ($diffText)',
      child: ClipRRect(
        borderRadius: BorderRadius.circular(height),
        child: Container(
          height: height,
          width: double.infinity,
          color: const Color(0xFF0F172A),
          alignment: Alignment.centerLeft,
          child: FractionallySizedBox(
            widthFactor: clamped,
            child: Container(
              height: height,
              color: barColor,
            ),
          ),
        ),
      ),
    );
  }
}

/// Responsive multi-column board displaying all sets side-by-side as compact
/// drag-and-drop song tiles for fast distribution planning.
class SetlistBoardView extends StatelessWidget {
  const SetlistBoardView({
    super.key,
    required this.entries,
    required this.songsById,
    required this.columns,
    required this.songCounts,
    required this.warningsByEntryId,
    required this.showWarnings,
    required this.targetSetEntryId,
    required this.targetSetDurationMin,
    required this.onSelectTargetSet,
    required this.onRenameSet,
    required this.onDeleteSet,
    required this.onAddSet,
    required this.onRemoveEntryAt,
    required this.onMoveEntryBefore,
    required this.onMoveEntryToSet,
    required this.onInsertSongsBefore,
    required this.onInsertSongsIntoSet,
  });

  final List<SetlistEntry> entries;
  final Map<String, Song> songsById;
  final List<BoardColumnData> columns;
  final Map<String, int> songCounts;
  final Map<String, List<EntryPlanningWarning>> warningsByEntryId;
  final bool showWarnings;
  final String? targetSetEntryId;
  final int targetSetDurationMin;
  final ValueChanged<String?> onSelectTargetSet;
  final ValueChanged<String> onRenameSet;
  final ValueChanged<int> onDeleteSet;
  final VoidCallback onAddSet;
  final ValueChanged<int> onRemoveEntryAt;
  final void Function(String sourceEntryId, String targetEntryId)
      onMoveEntryBefore;
  final void Function(String sourceEntryId, String? targetSetHeaderId)
      onMoveEntryToSet;
  final void Function(List<Song> songs, int realIndex) onInsertSongsBefore;
  final void Function(List<Song> songs, String? targetSetHeaderId)
      onInsertSongsIntoSet;

  @override
  Widget build(BuildContext context) {
    if (columns.isEmpty) {
      return Center(
        child: Padding(
          padding: const EdgeInsets.all(24),
          child: Column(
            mainAxisSize: MainAxisSize.min,
            children: [
              const Icon(
                Icons.dashboard_outlined,
                size: 46,
                color: StageColors.textMuted,
              ),
              const SizedBox(height: 10),
              const Text(
                'Noch keine Sets angelegt.',
                style: TextStyle(fontSize: 15, fontWeight: FontWeight.w700),
              ),
              const SizedBox(height: 8),
              FilledButton.tonalIcon(
                onPressed: onAddSet,
                icon: const Icon(Icons.add),
                label: const Text('Erstes Set anlegen'),
              ),
            ],
          ),
        ),
      );
    }

    return LayoutBuilder(
      builder: (context, constraints) {
        const spacing = 10.0;
        const pad = 10.0;
        final availW = (constraints.maxWidth - pad * 2).clamp(240.0, 2000.0);

        final int colCount;
        if (availW >= 1040) {
          colCount = 4;
        } else if (availW >= 720) {
          colCount = 3;
        } else if (availW >= 440) {
          colCount = 2;
        } else {
          colCount = 1;
        }

        final colW = (availW - spacing * (colCount - 1)) / colCount;

        return SingleChildScrollView(
          padding: const EdgeInsets.all(pad),
          child: Wrap(
            spacing: spacing,
            runSpacing: spacing,
            alignment: WrapAlignment.start,
            children: [
              for (final col in columns)
                SizedBox(
                  width: colW,
                  child: _BoardColumnCard(
                    column: col,
                    entries: entries,
                    songsById: songsById,
                    songCounts: songCounts,
                    warningsByEntryId: warningsByEntryId,
                    showWarnings: showWarnings,
                    isTarget: col.headerEntryId != null &&
                        col.headerEntryId == targetSetEntryId,
                    targetSetDurationMin: targetSetDurationMin,
                    onSelectTarget: col.headerEntryId != null
                        ? () => onSelectTargetSet(col.headerEntryId)
                        : null,
                    onRename: col.headerEntryId != null
                        ? () => onRenameSet(col.headerEntryId!)
                        : null,
                    onDelete: col.headerIndex != null
                        ? () => onDeleteSet(col.headerIndex!)
                        : null,
                    onRemoveEntryAt: onRemoveEntryAt,
                    onMoveEntryBefore: onMoveEntryBefore,
                    onMoveEntryToSet: onMoveEntryToSet,
                    onInsertSongsBefore: onInsertSongsBefore,
                    onInsertSongsIntoSet: onInsertSongsIntoSet,
                  ),
                ),
            ],
          ),
        );
      },
    );
  }
}

class _BoardColumnCard extends StatelessWidget {
  const _BoardColumnCard({
    required this.column,
    required this.entries,
    required this.songsById,
    required this.songCounts,
    required this.warningsByEntryId,
    required this.showWarnings,
    required this.isTarget,
    required this.targetSetDurationMin,
    required this.onSelectTarget,
    required this.onRename,
    required this.onDelete,
    required this.onRemoveEntryAt,
    required this.onMoveEntryBefore,
    required this.onMoveEntryToSet,
    required this.onInsertSongsBefore,
    required this.onInsertSongsIntoSet,
  });

  final BoardColumnData column;
  final List<SetlistEntry> entries;
  final Map<String, Song> songsById;
  final Map<String, int> songCounts;
  final Map<String, List<EntryPlanningWarning>> warningsByEntryId;
  final bool showWarnings;
  final bool isTarget;
  final int targetSetDurationMin;
  final VoidCallback? onSelectTarget;
  final VoidCallback? onRename;
  final VoidCallback? onDelete;
  final ValueChanged<int> onRemoveEntryAt;
  final void Function(String sourceEntryId, String targetEntryId)
      onMoveEntryBefore;
  final void Function(String sourceEntryId, String? targetSetHeaderId)
      onMoveEntryToSet;
  final void Function(List<Song> songs, int realIndex) onInsertSongsBefore;
  final void Function(List<Song> songs, String? targetSetHeaderId)
      onInsertSongsIntoSet;

  @override
  Widget build(BuildContext context) {
    final isLoose = column.headerEntryId == null;

    return DragTarget<Object>(
      onWillAcceptWithDetails: (details) =>
          details.data is BoardEntryDragPayload ||
          details.data is SongPickerDragPayload,
      onAcceptWithDetails: (details) {
        final data = details.data;
        if (data is BoardEntryDragPayload) {
          onMoveEntryToSet(data.entryId, column.headerEntryId);
        } else if (data is SongPickerDragPayload) {
          onInsertSongsIntoSet(data.songs, column.headerEntryId);
        }
      },
      builder: (context, candidateData, rejectedData) {
        final isHovered = candidateData.isNotEmpty;

        return Container(
          decoration: BoxDecoration(
            color: isHovered
                ? const Color(0xFF17283D)
                : const Color(0xFF151B26),
            borderRadius: BorderRadius.circular(10),
            border: Border.all(
              color: isHovered
                  ? StageColors.cyan
                  : (isTarget
                      ? StageColors.cyan.withValues(alpha: 0.9)
                      : (isLoose
                          ? StageColors.amber.withValues(alpha: 0.5)
                          : const Color(0xFF334155))),
              width: (isHovered || isTarget) ? 1.8 : 1.0,
            ),
          ),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.stretch,
            mainAxisSize: MainAxisSize.min,
            children: [
              // Column header
              Container(
                padding: const EdgeInsets.fromLTRB(8, 7, 4, 6),
                decoration: BoxDecoration(
                  color: isLoose
                      ? const Color(0xFF2B210B)
                      : const Color(0xFF1D2C44),
                  borderRadius: const BorderRadius.vertical(
                    top: Radius.circular(9),
                  ),
                ),
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.stretch,
                  mainAxisSize: MainAxisSize.min,
                  children: [
                    Row(
                      children: [
                        Expanded(
                          child: InkWell(
                            onTap: onRename,
                            borderRadius: BorderRadius.circular(4),
                            child: Text(
                              column.label.toUpperCase(),
                              maxLines: 1,
                              overflow: TextOverflow.ellipsis,
                              style: TextStyle(
                                fontSize: 12,
                                fontWeight: FontWeight.w900,
                                letterSpacing: 0.7,
                                color: isLoose
                                    ? const Color(0xFFFCD34D)
                                    : Colors.white,
                              ),
                            ),
                          ),
                        ),
                        Container(
                          padding: const EdgeInsets.symmetric(
                            horizontal: 5,
                            vertical: 1.5,
                          ),
                          decoration: BoxDecoration(
                            color: const Color(0xFF0F172A),
                            borderRadius: BorderRadius.circular(8),
                            border: Border.all(
                              color: const Color(0xFF475569),
                              width: 0.7,
                            ),
                          ),
                          child: Text(
                            '${column.songRealIndices.length} • ${formatDurationClock(column.durationSec)}',
                            style: const TextStyle(
                              fontSize: 10,
                              fontWeight: FontWeight.w700,
                              color: Color(0xFF93C5FD),
                              fontFeatures: [FontFeature.tabularFigures()],
                            ),
                          ),
                        ),
                        if (onSelectTarget != null)
                          IconButton(
                            tooltip: isTarget
                                ? 'Aktives Ziel-Set'
                                : 'Als Ziel-Set wählen',
                            visualDensity: VisualDensity.compact,
                            padding: EdgeInsets.zero,
                            constraints: const BoxConstraints(
                              minWidth: 26,
                              minHeight: 26,
                            ),
                            icon: Icon(
                              Icons.my_location,
                              size: 14,
                              color: isTarget
                                  ? StageColors.cyan
                                  : StageColors.textMuted,
                            ),
                            onPressed: onSelectTarget,
                          ),
                        if (onDelete != null)
                          IconButton(
                            tooltip: 'Set-Marker entfernen',
                            visualDensity: VisualDensity.compact,
                            padding: EdgeInsets.zero,
                            constraints: const BoxConstraints(
                              minWidth: 24,
                              minHeight: 26,
                            ),
                            icon: Icon(
                              Icons.delete_outline,
                              size: 14,
                              color: StageColors.red.withValues(alpha: 0.85),
                            ),
                            onPressed: onDelete,
                          ),
                      ],
                    ),
                    if (!isLoose && targetSetDurationMin > 0) ...[
                      const SizedBox(height: 5),
                      SetDurationProgressBar(
                        durationSec: column.durationSec,
                        targetDurationMin: targetSetDurationMin,
                      ),
                    ],
                    if (column.singerDistribution.isNotEmpty) ...[
                      const SizedBox(height: 4),
                      SingerDistributionBar(
                        distribution: column.singerDistribution,
                      ),
                    ],
                  ],
                ),
              ),

              // Song button tiles
              Padding(
                padding: const EdgeInsets.all(6),
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.stretch,
                  mainAxisSize: MainAxisSize.min,
                  children: [
                    if (column.songRealIndices.isEmpty)
                      Container(
                        padding: const EdgeInsets.symmetric(
                          vertical: 16,
                          horizontal: 8,
                        ),
                        decoration: BoxDecoration(
                          borderRadius: BorderRadius.circular(6),
                          border: Border.all(
                            color: isHovered
                                ? StageColors.cyan
                                : const Color(0xFF2B3548),
                          ),
                        ),
                        child: Text(
                          'Song hierher ziehen',
                          textAlign: TextAlign.center,
                          style: TextStyle(
                            fontSize: 11,
                            color: isHovered
                                ? StageColors.cyan
                                : StageColors.textMuted,
                          ),
                        ),
                      )
                    else
                      for (var pos = 0;
                          pos < column.songRealIndices.length;
                          pos++)
                        _BoardSongTile(
                          realIndex: column.songRealIndices[pos],
                          ordinalInSet: pos + 1,
                          entry: entries[column.songRealIndices[pos]],
                          song: songsById[
                              entries[column.songRealIndices[pos]].songId],
                          dupCount: songCounts[entries[
                                  column.songRealIndices[pos]]
                              .songId] ?? 0,
                          warnings: warningsByEntryId[
                                  entries[column.songRealIndices[pos]].id] ??
                              const <EntryPlanningWarning>[],
                          showWarnings: showWarnings,
                          onRemove: () =>
                              onRemoveEntryAt(column.songRealIndices[pos]),
                          onMoveEntryBefore: onMoveEntryBefore,
                          onInsertSongsBefore: onInsertSongsBefore,
                        ),
                  ],
                ),
              ),
            ],
          ),
        );
      },
    );
  }
}

class _BoardSongTile extends StatelessWidget {
  const _BoardSongTile({
    required this.realIndex,
    required this.ordinalInSet,
    required this.entry,
    required this.song,
    required this.dupCount,
    required this.warnings,
    required this.showWarnings,
    required this.onRemove,
    required this.onMoveEntryBefore,
    required this.onInsertSongsBefore,
  });

  final int realIndex;
  final int ordinalInSet;
  final SetlistEntry entry;
  final Song? song;
  final int dupCount;
  final List<EntryPlanningWarning> warnings;
  final bool showWarnings;
  final VoidCallback onRemove;
  final void Function(String sourceEntryId, String targetEntryId)
      onMoveEntryBefore;
  final void Function(List<Song> songs, int realIndex) onInsertSongsBefore;

  Widget _buildTileContent({
    required Color? singerColor,
    required bool isDraggingFeedback,
  }) {
    final bg = singerColor != null
        ? Color.alphaBlend(
            singerColor.withValues(alpha: isDraggingFeedback ? 0.25 : 0.12),
            const Color(0xFF1F2736),
          )
        : const Color(0xFF1F2736);

    final hasStreak = showWarnings &&
        warnings.any((w) => w.kind == PlanningWarningKind.singerStreak);
    final hasGuitar = showWarnings &&
        warnings.any((w) => w.kind == PlanningWarningKind.guitarSwitch);
    final warningTooltip = warnings.map((w) => w.message).join('\n');
    final guitar = song?.customFields['Gitarre']?.trim() ?? '';
    final guitarColor = guitarColorFor(guitar);

    return Container(
      margin: const EdgeInsets.only(bottom: 4),
      decoration: BoxDecoration(
        color: bg,
        borderRadius: BorderRadius.circular(6),
        border: Border.all(
          color: isDraggingFeedback
              ? StageColors.cyan
              : (singerColor?.withValues(alpha: 0.4) ??
                  const Color(0xFF334155)),
          width: isDraggingFeedback ? 1.4 : 0.8,
        ),
      ),
      child: ClipRRect(
        borderRadius: BorderRadius.circular(5),
        child: IntrinsicHeight(
          child: Row(
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              Container(
                width: 3.5,
                color: singerColor ?? const Color(0xFF475569),
              ),
              Expanded(
                child: Padding(
                  padding: const EdgeInsets.fromLTRB(6, 5, 2, 5),
                  child: Row(
                    children: [
                      Text(
                        '$ordinalInSet.',
                        style: TextStyle(
                          fontSize: 10,
                          fontWeight: FontWeight.w800,
                          color: singerColor ?? StageColors.textMuted,
                          fontFeatures: const [FontFeature.tabularFigures()],
                        ),
                      ),
                      const SizedBox(width: 4),
                      Expanded(
                        child: Text(
                          song?.title ?? '(Gelöscht)',
                          maxLines: 1,
                          overflow: TextOverflow.ellipsis,
                          style: const TextStyle(
                            fontSize: 11.5,
                            fontWeight: FontWeight.w700,
                            color: StageColors.textPrimary,
                          ),
                        ),
                      ),
                      if (guitar.isNotEmpty && guitarColor != null)
                        Container(
                          constraints: const BoxConstraints(maxWidth: 54),
                          margin: const EdgeInsets.only(left: 3),
                          padding: const EdgeInsets.symmetric(
                            horizontal: 4,
                            vertical: 0.5,
                          ),
                          decoration: BoxDecoration(
                            color: guitarColor.withValues(alpha: 0.22),
                            borderRadius: BorderRadius.circular(5),
                            border: Border.all(
                              color: guitarColor.withValues(alpha: 0.72),
                              width: 0.6,
                            ),
                          ),
                          child: Text(
                            guitar,
                            maxLines: 1,
                            overflow: TextOverflow.ellipsis,
                            style: TextStyle(
                              fontSize: 8.8,
                              fontWeight: FontWeight.w700,
                              color: guitarColor,
                            ),
                          ),
                        ),
                      if (hasStreak || hasGuitar)
                        Tooltip(
                          message: warningTooltip,
                          child: Padding(
                            padding: const EdgeInsets.only(left: 2),
                            child: Icon(
                              hasStreak
                                  ? Icons.warning_amber_rounded
                                  : Icons.swap_horiz,
                              size: 13,
                              color: StageColors.amber,
                            ),
                          ),
                        ),
                      if (dupCount > 1)
                        Container(
                          margin: const EdgeInsets.only(left: 3),
                          padding: const EdgeInsets.symmetric(
                            horizontal: 4,
                            vertical: 0.5,
                          ),
                          decoration: BoxDecoration(
                            color: StageColors.amber.withValues(alpha: 0.24),
                            borderRadius: BorderRadius.circular(6),
                          ),
                          child: Text(
                            '$dupCount×',
                            style: const TextStyle(
                              fontSize: 9,
                              fontWeight: FontWeight.w800,
                              color: StageColors.amber,
                            ),
                          ),
                        ),
                      if (!isDraggingFeedback)
                        InkWell(
                          onTap: onRemove,
                          borderRadius: BorderRadius.circular(4),
                          child: Padding(
                            padding: const EdgeInsets.symmetric(
                              horizontal: 3,
                              vertical: 1,
                            ),
                            child: Icon(
                              Icons.close,
                              size: 12.5,
                              color: StageColors.textMuted.withValues(alpha: 0.8),
                            ),
                          ),
                        ),
                    ],
                  ),
                ),
              ),
            ],
          ),
        ),
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    final singerColor = singerColorFor(song?.primarySinger ?? '');
    final title = song?.title ?? '(Gelöscht)';

    return DragTarget<Object>(
      onWillAcceptWithDetails: (details) {
        final data = details.data;
        if (data is BoardEntryDragPayload) {
          return data.entryId != entry.id;
        }
        return data is SongPickerDragPayload;
      },
      onAcceptWithDetails: (details) {
        final data = details.data;
        if (data is BoardEntryDragPayload) {
          onMoveEntryBefore(data.entryId, entry.id);
        } else if (data is SongPickerDragPayload) {
          onInsertSongsBefore(data.songs, realIndex);
        }
      },
      builder: (context, candidateData, rejectedData) {
        final isHovered = candidateData.isNotEmpty;

        return Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          mainAxisSize: MainAxisSize.min,
          children: [
            if (isHovered)
              Container(
                height: 3,
                margin: const EdgeInsets.only(bottom: 3),
                decoration: BoxDecoration(
                  color: StageColors.cyan,
                  borderRadius: BorderRadius.circular(2),
                ),
              ),
            Draggable<BoardEntryDragPayload>(
              data: BoardEntryDragPayload(
                entryId: entry.id,
                title: title,
                accentColor: singerColor,
              ),
              feedback: Material(
                color: Colors.transparent,
                child: ConstrainedBox(
                  constraints: const BoxConstraints(maxWidth: 230),
                  child: _buildTileContent(
                    singerColor: singerColor,
                    isDraggingFeedback: true,
                  ),
                ),
              ),
              childWhenDragging: Opacity(
                opacity: 0.35,
                child: _buildTileContent(
                  singerColor: singerColor,
                  isDraggingFeedback: false,
                ),
              ),
              child: _buildTileContent(
                singerColor: singerColor,
                isDraggingFeedback: false,
              ),
            ),
          ],
        );
      },
    );
  }
}
