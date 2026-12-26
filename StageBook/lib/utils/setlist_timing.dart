import '../models/stagebook_models.dart';

class SetlistTimingSummary {
  const SetlistTimingSummary({
    required this.setRemainingSec,
    required this.setlistRemainingSec,
    required this.currentSetName,
    required this.remainingSongsInSet,
    required this.remainingSongsInSetlist,
  });

  final int setRemainingSec;
  final int setlistRemainingSec;
  final String currentSetName;
  final int remainingSongsInSet;
  final int remainingSongsInSetlist;
}

/// Calculates remaining duration of the current set and the entire setlist,
/// optionally substituting [activeSongLiveRemainingSec] from StagePlayer Pro.
/// Songs without a stored duration use [defaultSongDurationSec] (default 3:15).
SetlistTimingSummary calculateSetlistTiming({
  required List<SetlistEntry> entries,
  required Map<String, Song> songsById,
  required String? currentEntryId,
  required String? currentSongId,
  double? activeSongLiveRemainingSec,
  int defaultSongDurationSec = kDefaultSongDurationSec,
}) {
  if (entries.isEmpty) {
    return const SetlistTimingSummary(
      setRemainingSec: 0,
      setlistRemainingSec: 0,
      currentSetName: '',
      remainingSongsInSet: 0,
      remainingSongsInSetlist: 0,
    );
  }

  // Locate active entry index
  var activeIdx = -1;
  if (currentEntryId != null && currentEntryId.isNotEmpty) {
    activeIdx = entries.indexWhere((e) => e.id == currentEntryId);
  }
  if (activeIdx < 0 && currentSongId != null && currentSongId.isNotEmpty) {
    activeIdx = entries.indexWhere(
      (e) => e.entryType == SetlistEntryType.song && e.songId == currentSongId,
    );
  }
  if (activeIdx < 0) {
    activeIdx = 0;
  }

  // Walk backward to find the enclosing set name
  var currentSetName = '';
  for (var i = activeIdx; i >= 0; i--) {
    if (entries[i].entryType == SetlistEntryType.setBreak) {
      currentSetName = entries[i].label;
      break;
    }
  }

  var setRemainingSec = 0;
  var setlistRemainingSec = 0;
  var remainingSongsInSet = 0;
  var remainingSongsInSetlist = 0;
  var hitSetBoundary = false;

  for (var i = activeIdx; i < entries.length; i++) {
    final entry = entries[i];
    if (i > activeIdx &&
        (entry.entryType == SetlistEntryType.setBreak ||
            entry.entryType == SetlistEntryType.pause)) {
      hitSetBoundary = true;
      continue;
    }
    if (entry.entryType != SetlistEntryType.song) continue;
    final song = songsById[entry.songId];
    if (song == null || song.isDeleted) continue;

    final int dur;
    if (i == activeIdx &&
        activeSongLiveRemainingSec != null &&
        activeSongLiveRemainingSec.isFinite &&
        activeSongLiveRemainingSec > 0) {
      dur = activeSongLiveRemainingSec.round();
    } else {
      dur = song.durationSec > 0 ? song.durationSec : defaultSongDurationSec;
    }

    setlistRemainingSec += dur;
    remainingSongsInSetlist++;
    if (!hitSetBoundary) {
      setRemainingSec += dur;
      remainingSongsInSet++;
    }
  }

  return SetlistTimingSummary(
    setRemainingSec: setRemainingSec,
    setlistRemainingSec: setlistRemainingSec,
    currentSetName: currentSetName,
    remainingSongsInSet: remainingSongsInSet,
    remainingSongsInSetlist: remainingSongsInSetlist,
  );
}

/// Calculates total duration of a single set starting right after [setHeaderIndex]
/// until the next setBreak/pause marker or end of list.
int calculateSetDurationSec({
  required List<SetlistEntry> entries,
  required int setHeaderIndex,
  required Map<String, Song> songsById,
  int defaultSongDurationSec = kDefaultSongDurationSec,
}) {
  var total = 0;
  for (var i = setHeaderIndex + 1; i < entries.length; i++) {
    final e = entries[i];
    if (e.entryType == SetlistEntryType.setBreak ||
        e.entryType == SetlistEntryType.pause) {
      break;
    }
    if (e.entryType != SetlistEntryType.song) continue;
    final song = songsById[e.songId];
    if (song == null || song.isDeleted) continue;
    total += song.durationSec > 0 ? song.durationSec : defaultSongDurationSec;
  }
  return total;
}

/// Formats seconds as `H:mm:ss` when >= 1 hour, otherwise `mm:ss`.
String formatDurationClock(int totalSeconds) {
  final safe = totalSeconds > 0 ? totalSeconds : 0;
  final h = safe ~/ 3600;
  final m = (safe % 3600) ~/ 60;
  final s = safe % 60;
  if (h > 0) {
    return '$h:${m.toString().padLeft(2, '0')}:${s.toString().padLeft(2, '0')}';
  }
  return '${m.toString().padLeft(2, '0')}:${s.toString().padLeft(2, '0')}';
}
