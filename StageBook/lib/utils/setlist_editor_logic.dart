import '../models/stagebook_models.dart';
import 'setlist_timing.dart';

class SetlistSectionInfo {
  const SetlistSectionInfo({
    required this.entryId,
    required this.headerIndex,
    required this.label,
    required this.isPause,
    required this.songCount,
    required this.durationSec,
  });

  final String entryId;
  final int headerIndex;
  final String label;
  final bool isPause;
  final int songCount;
  final int durationSec;
}

/// Scans [entries] for every `setBreak` / `pause` marker and computes song count
/// and total duration (using [defaultSongDurationSec] when a song lacks a duration).
List<SetlistSectionInfo> extractSetSections(
  List<SetlistEntry> entries,
  Map<String, Song> songsById, {
  int defaultSongDurationSec = kDefaultSongDurationSec,
}) {
  final result = <SetlistSectionInfo>[];
  for (var i = 0; i < entries.length; i++) {
    final e = entries[i];
    if (e.entryType != SetlistEntryType.setBreak &&
        e.entryType != SetlistEntryType.pause) {
      continue;
    }
    final isPause = e.entryType == SetlistEntryType.pause;
    var songCount = 0;
    if (!isPause) {
      for (var j = i + 1; j < entries.length; j++) {
        final next = entries[j];
        if (next.entryType == SetlistEntryType.setBreak ||
            next.entryType == SetlistEntryType.pause) {
          break;
        }
        if (next.entryType == SetlistEntryType.song) {
          final song = songsById[next.songId];
          if (song != null && !song.isDeleted) songCount++;
        }
      }
    }
    final durationSec = isPause
        ? 0
        : calculateSetDurationSec(
            entries: entries,
            setHeaderIndex: i,
            songsById: songsById,
            defaultSongDurationSec: defaultSongDurationSec,
          );
    result.add(SetlistSectionInfo(
      entryId: e.id,
      headerIndex: i,
      label: e.label,
      isPause: isPause,
      songCount: songCount,
      durationSec: durationSec,
    ));
  }
  return result;
}

/// Returns the real indices into [entries] that should be rendered.
/// All `setBreak` and `pause` headers are always visible; songs belonging to
/// a collapsed `setBreak` are hidden.
List<int> buildVisibleEntryIndices(
  List<SetlistEntry> entries,
  Set<String> collapsedSetIds,
) {
  final visible = <int>[];
  String? currentSetId;
  for (var i = 0; i < entries.length; i++) {
    final e = entries[i];
    if (e.entryType == SetlistEntryType.setBreak) {
      currentSetId = e.id;
      visible.add(i);
    } else if (e.entryType == SetlistEntryType.pause) {
      currentSetId = null;
      visible.add(i);
    } else {
      if (currentSetId != null && collapsedSetIds.contains(currentSetId)) {
        continue;
      }
      visible.add(i);
    }
  }
  return visible;
}

/// Pure reorder helper matching Flutter `ReorderableListView` semantics
/// (`newVisibleIndex` is the raw callback index before decrementing).
/// Moving a `setBreak` moves the entire set block (header + following songs
/// up to the next `setBreak` or `pause`).
List<SetlistEntry> reorderSetlistEntries({
  required List<SetlistEntry> entries,
  required List<int> visibleIndices,
  required int oldVisibleIndex,
  required int newVisibleIndex,
}) {
  final result = List<SetlistEntry>.from(entries);
  if (oldVisibleIndex < 0 || oldVisibleIndex >= visibleIndices.length) {
    return result;
  }

  final sourceRealIdx = visibleIndices[oldVisibleIndex];
  final sourceEntry = result[sourceRealIdx];

  var blockEnd = sourceRealIdx + 1;
  if (sourceEntry.entryType == SetlistEntryType.setBreak) {
    while (blockEnd < result.length &&
        result[blockEnd].entryType != SetlistEntryType.setBreak &&
        result[blockEnd].entryType != SetlistEntryType.pause) {
      blockEnd++;
    }
  }

  var targetRealIdx = newVisibleIndex >= visibleIndices.length
      ? result.length
      : visibleIndices[newVisibleIndex];

  if (targetRealIdx >= sourceRealIdx && targetRealIdx <= blockEnd) {
    return result;
  }

  final block = result.sublist(sourceRealIdx, blockEnd);
  result.removeRange(sourceRealIdx, blockEnd);
  if (targetRealIdx > sourceRealIdx) {
    targetRealIdx -= block.length;
  }
  targetRealIdx = targetRealIdx.clamp(0, result.length);
  result.insertAll(targetRealIdx, block);
  return result;
}

/// Returns a new list with [newEntry] inserted at the end of the set identified
/// by [targetSetEntryId], or appended to the end if `null` / not found.
List<SetlistEntry> insertSongIntoSet({
  required List<SetlistEntry> entries,
  required SetlistEntry newEntry,
  required String? targetSetEntryId,
}) {
  final result = List<SetlistEntry>.from(entries);
  if (targetSetEntryId == null || targetSetEntryId.isEmpty) {
    result.add(newEntry);
    return result;
  }

  final headerIdx = result.indexWhere(
    (e) => e.entryType == SetlistEntryType.setBreak && e.id == targetSetEntryId,
  );
  if (headerIdx < 0) {
    result.add(newEntry);
    return result;
  }

  var insertIdx = headerIdx + 1;
  while (insertIdx < result.length &&
      result[insertIdx].entryType != SetlistEntryType.setBreak &&
      result[insertIdx].entryType != SetlistEntryType.pause) {
    insertIdx++;
  }
  result.insert(insertIdx, newEntry);
  return result;
}

/// Removes the entry at [fromIndex] and inserts it at the end of the set
/// identified by [targetSetEntryId] (or at the end if `null`).
List<SetlistEntry> moveEntryToSet({
  required List<SetlistEntry> entries,
  required int fromIndex,
  required String? targetSetEntryId,
}) {
  if (fromIndex < 0 || fromIndex >= entries.length) {
    return List<SetlistEntry>.from(entries);
  }
  final working = List<SetlistEntry>.from(entries);
  final moved = working.removeAt(fromIndex);
  return insertSongIntoSet(
    entries: working,
    newEntry: moved,
    targetSetEntryId: targetSetEntryId,
  );
}

/// Counts how many times each `songId` appears in [entries].
Map<String, int> countSongsInSetlist(List<SetlistEntry> entries) {
  final counts = <String, int>{};
  for (final e in entries) {
    if (e.entryType != SetlistEntryType.song) continue;
    final id = e.songId;
    if (id == null || id.isEmpty) continue;
    counts[id] = (counts[id] ?? 0) + 1;
  }
  return counts;
}

/// Maps each `songId` to the ordered list of set labels where it appears.
/// Songs before the first set header or after a pause are labeled `'Ohne Set'`.
Map<String, List<String>> songSetNamesMap(List<SetlistEntry> entries) {
  final map = <String, List<String>>{};
  var currentSetLabel = 'Ohne Set';
  for (final e in entries) {
    if (e.entryType == SetlistEntryType.setBreak) {
      currentSetLabel = e.label.trim().isNotEmpty ? e.label.trim() : 'Set';
    } else if (e.entryType == SetlistEntryType.pause) {
      currentSetLabel = 'Ohne Set';
    } else if (e.entryType == SetlistEntryType.song) {
      final id = e.songId;
      if (id == null || id.isEmpty) continue;
      map.putIfAbsent(id, () => <String>[]).add(currentSetLabel);
    }
  }
  return map;
}

enum PlanningWarningKind {
  singerStreak,
  guitarSwitch,
  missingOsc,
}

class EntryPlanningWarning {
  const EntryPlanningWarning({
    required this.kind,
    required this.message,
  });

  final PlanningWarningKind kind;
  final String message;
}

String _normalizePrimarySinger(String raw) {
  final cleaned = raw.trim().toLowerCase();
  if (cleaned.isEmpty) return '';
  return cleaned.split(RegExp(r'[/,]')).first.trim();
}

/// Analyzes the setlist for live-planning hints:
/// - 3+ consecutive songs with the same primary singer inside a set
/// - Guitar change compared to the immediately previous song with a Guitar field
/// - Missing StagePlayer Pro OSC link
Map<String, List<EntryPlanningWarning>> analyzeSetlistWarnings(
  List<SetlistEntry> entries,
  Map<String, Song> songsById,
) {
  final warnings = <String, List<EntryPlanningWarning>>{};
  var lastSingerNorm = '';
  var singerStreak = 0;
  var prevGuitar = '';

  for (final e in entries) {
    if (e.entryType == SetlistEntryType.setBreak ||
        e.entryType == SetlistEntryType.pause) {
      lastSingerNorm = '';
      singerStreak = 0;
      prevGuitar = '';
      continue;
    }

    final song = songsById[e.songId];
    if (song == null || song.isDeleted) continue;

    final list = <EntryPlanningWarning>[];

    // 1. Singer streak (3+)
    final singerNorm = _normalizePrimarySinger(song.primarySinger);
    if (singerNorm.isNotEmpty) {
      if (singerNorm == lastSingerNorm) {
        singerStreak++;
      } else {
        lastSingerNorm = singerNorm;
        singerStreak = 1;
      }
      if (singerStreak >= 3) {
        list.add(EntryPlanningWarning(
          kind: PlanningWarningKind.singerStreak,
          message: '$singerStreak× ${song.primarySinger} hintereinander',
        ));
      }
    } else {
      lastSingerNorm = '';
      singerStreak = 0;
    }

    // 2. Guitar switch
    final currGuitar = song.customFields['Gitarre']?.trim() ?? '';
    if (currGuitar.isNotEmpty) {
      if (prevGuitar.isNotEmpty &&
          currGuitar.toLowerCase() != prevGuitar.toLowerCase()) {
        list.add(EntryPlanningWarning(
          kind: PlanningWarningKind.guitarSwitch,
          message: 'Gitarre: $prevGuitar → $currGuitar',
        ));
      }
      prevGuitar = currGuitar;
    }

    // 3. Missing StagePlayer OSC link
    if (song.stagePlayerSongName.trim().isEmpty &&
        (song.stagePlayerSongId == null || song.stagePlayerSongId! <= 0)) {
      list.add(const EntryPlanningWarning(
        kind: PlanningWarningKind.missingOsc,
        message: 'Kein StagePlayer-OSC',
      ));
    }

    if (list.isNotEmpty) {
      warnings[e.id] = list;
    }
  }

  return warnings;
}

/// Counts primary singers in the set starting after [setHeaderIndex]
/// until the next `setBreak` or `pause`.
Map<String, int> singerDistributionForSet({
  required List<SetlistEntry> entries,
  required int setHeaderIndex,
  required Map<String, Song> songsById,
}) {
  final dist = <String, int>{};
  for (var i = setHeaderIndex + 1; i < entries.length; i++) {
    final e = entries[i];
    if (e.entryType == SetlistEntryType.setBreak ||
        e.entryType == SetlistEntryType.pause) {
      break;
    }
    if (e.entryType != SetlistEntryType.song) continue;
    final song = songsById[e.songId];
    if (song == null || song.isDeleted) continue;
    final key =
        song.primarySinger.isNotEmpty ? song.primarySinger : 'Ohne Sänger';
    dist[key] = (dist[key] ?? 0) + 1;
  }
  return dist;
}

/// Inserts [newEntries] at [index] (clamped to valid list bounds).
List<SetlistEntry> insertEntriesAtIndex({
  required List<SetlistEntry> entries,
  required List<SetlistEntry> newEntries,
  required int index,
}) {
  final result = List<SetlistEntry>.from(entries);
  final safeIndex = index.clamp(0, result.length);
  result.insertAll(safeIndex, newEntries);
  return result;
}

/// Inserts [newEntries] at the end of the set identified by [targetSetEntryId],
/// or appends them to the end of the setlist when `null` / not found.
List<SetlistEntry> insertMultipleSongsIntoSet({
  required List<SetlistEntry> entries,
  required List<SetlistEntry> newEntries,
  required String? targetSetEntryId,
}) {
  final result = List<SetlistEntry>.from(entries);
  if (newEntries.isEmpty) return result;
  if (targetSetEntryId == null || targetSetEntryId.isEmpty) {
    result.addAll(newEntries);
    return result;
  }

  final headerIdx = result.indexWhere(
    (e) => e.entryType == SetlistEntryType.setBreak && e.id == targetSetEntryId,
  );
  if (headerIdx < 0) {
    result.addAll(newEntries);
    return result;
  }

  var insertIdx = headerIdx + 1;
  while (insertIdx < result.length &&
      result[insertIdx].entryType != SetlistEntryType.setBreak &&
      result[insertIdx].entryType != SetlistEntryType.pause) {
    insertIdx++;
  }
  result.insertAll(insertIdx, newEntries);
  return result;
}

/// Moves all song entries whose IDs are in [entryIds] (preserving relative order)
/// to the end of [targetSetEntryId] (or end of list if `null`).
List<SetlistEntry> moveMultipleEntriesToSet({
  required List<SetlistEntry> entries,
  required Set<String> entryIds,
  required String? targetSetEntryId,
}) {
  if (entryIds.isEmpty) return List<SetlistEntry>.from(entries);
  final moved = <SetlistEntry>[];
  final remaining = <SetlistEntry>[];
  for (final e in entries) {
    if (e.entryType == SetlistEntryType.song && entryIds.contains(e.id)) {
      moved.add(e);
    } else {
      remaining.add(e);
    }
  }
  if (moved.isEmpty) return List<SetlistEntry>.from(entries);
  return insertMultipleSongsIntoSet(
    entries: remaining,
    newEntries: moved,
    targetSetEntryId: targetSetEntryId,
  );
}

/// Moves the single entry with [sourceEntryId] so it sits immediately before
/// [targetEntryId]. No-op if identical or either ID is not found.
List<SetlistEntry> moveEntryBeforeEntry({
  required List<SetlistEntry> entries,
  required String sourceEntryId,
  required String targetEntryId,
}) {
  if (sourceEntryId == targetEntryId) {
    return List<SetlistEntry>.from(entries);
  }
  final sourceIdx = entries.indexWhere((e) => e.id == sourceEntryId);
  final targetExists = entries.any((e) => e.id == targetEntryId);
  if (sourceIdx < 0 || !targetExists) {
    return List<SetlistEntry>.from(entries);
  }
  final result = List<SetlistEntry>.from(entries);
  final moved = result.removeAt(sourceIdx);
  final newTargetIdx = result.indexWhere((e) => e.id == targetEntryId);
  result.insert(newTargetIdx, moved);
  return result;
}

/// Clones a set block (`setBreak` at [setHeaderIndex] + all following songs up
/// to the next `setBreak` / `pause`) using fresh IDs from [idGenerator].
List<SetlistEntry> extractSetBlockEntries({
  required List<SetlistEntry> entries,
  required int setHeaderIndex,
  required String Function() idGenerator,
}) {
  if (setHeaderIndex < 0 ||
      setHeaderIndex >= entries.length ||
      entries[setHeaderIndex].entryType != SetlistEntryType.setBreak) {
    return <SetlistEntry>[];
  }
  final header = entries[setHeaderIndex];
  final cloned = <SetlistEntry>[
    SetlistEntry(
      id: idGenerator(),
      entryType: SetlistEntryType.setBreak,
      label: header.label,
    ),
  ];
  for (var i = setHeaderIndex + 1; i < entries.length; i++) {
    final e = entries[i];
    if (e.entryType == SetlistEntryType.setBreak ||
        e.entryType == SetlistEntryType.pause) {
      break;
    }
    if (e.entryType == SetlistEntryType.song) {
      cloned.add(SetlistEntry(
        id: idGenerator(),
        entryType: SetlistEntryType.song,
        songId: e.songId,
      ));
    }
  }
  return cloned;
}

class BoardColumnData {
  const BoardColumnData({
    required this.headerEntryId,
    required this.headerIndex,
    required this.label,
    required this.songRealIndices,
    required this.durationSec,
    required this.singerDistribution,
  });

  final String? headerEntryId; // null => "Ohne Set"
  final int? headerIndex;
  final String label;
  final List<int> songRealIndices;
  final int durationSec;
  final Map<String, int> singerDistribution;
}

/// Builds multi-column board data: one column per `setBreak`, plus an
/// `'Ohne Set'` column ONLY if loose songs exist outside any `setBreak`.
List<BoardColumnData> buildBoardColumns(
  List<SetlistEntry> entries,
  Map<String, Song> songsById, {
  int defaultSongDurationSec = kDefaultSongDurationSec,
}) {
  final columns = <BoardColumnData>[];
  final looseIndices = <int>[];
  var looseDur = 0;
  final looseDist = <String, int>{};

  var inSet = false;
  for (var i = 0; i < entries.length; i++) {
    final e = entries[i];
    if (e.entryType == SetlistEntryType.setBreak) {
      inSet = true;
      final songIndices = <int>[];
      for (var j = i + 1; j < entries.length; j++) {
        final next = entries[j];
        if (next.entryType == SetlistEntryType.setBreak ||
            next.entryType == SetlistEntryType.pause) {
          break;
        }
        if (next.entryType == SetlistEntryType.song) {
          songIndices.add(j);
        }
      }
      columns.add(BoardColumnData(
        headerEntryId: e.id,
        headerIndex: i,
        label: e.label,
        songRealIndices: songIndices,
        durationSec: calculateSetDurationSec(
          entries: entries,
          setHeaderIndex: i,
          songsById: songsById,
          defaultSongDurationSec: defaultSongDurationSec,
        ),
        singerDistribution: singerDistributionForSet(
          entries: entries,
          setHeaderIndex: i,
          songsById: songsById,
        ),
      ));
    } else if (e.entryType == SetlistEntryType.pause) {
      inSet = false;
    } else if (e.entryType == SetlistEntryType.song && !inSet) {
      looseIndices.add(i);
      final song = songsById[e.songId];
      if (song != null && !song.isDeleted) {
        looseDur +=
            song.durationSec > 0 ? song.durationSec : defaultSongDurationSec;
        final key =
            song.primarySinger.isNotEmpty ? song.primarySinger : 'Ohne Sänger';
        looseDist[key] = (looseDist[key] ?? 0) + 1;
      }
    }
  }

  if (looseIndices.isNotEmpty) {
    columns.insert(
      0,
      BoardColumnData(
        headerEntryId: null,
        headerIndex: null,
        label: 'Ohne Set',
        songRealIndices: looseIndices,
        durationSec: looseDur,
        singerDistribution: looseDist,
      ),
    );
  }

  return columns;
}

