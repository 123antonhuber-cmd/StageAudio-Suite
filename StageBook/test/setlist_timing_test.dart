import 'package:flutter_test/flutter_test.dart';
import 'package:stagebook/models/stagebook_models.dart';
import 'package:stagebook/utils/setlist_timing.dart';

void main() {
  test('calculates remaining set and setlist duration with live override', () {
    final songs = {
      's1': Song(id: 's1', title: 'Song 1', durationSec: 200),
      's2': Song(id: 's2', title: 'Song 2', durationSec: 180),
      's3': Song(id: 's3', title: 'Song 3', durationSec: 240),
    };
    final entries = [
      SetlistEntry(id: 'm1', entryType: SetlistEntryType.setBreak, label: 'Set 1'),
      SetlistEntry(id: 'e1', entryType: SetlistEntryType.song, songId: 's1'),
      SetlistEntry(id: 'e2', entryType: SetlistEntryType.song, songId: 's2'),
      SetlistEntry(id: 'm2', entryType: SetlistEntryType.pause, label: 'Pause'),
      SetlistEntry(id: 'm3', entryType: SetlistEntryType.setBreak, label: 'Set 2'),
      SetlistEntry(id: 'e3', entryType: SetlistEntryType.song, songId: 's3'),
    ];

    final summary = calculateSetlistTiming(
      entries: entries,
      songsById: songs,
      currentEntryId: 'e1',
      currentSongId: 's1',
      activeSongLiveRemainingSec: 100.0,
    );

    expect(summary.currentSetName, 'Set 1');
    expect(summary.setRemainingSec, 280); // 100 + 180
    expect(summary.setlistRemainingSec, 520); // 100 + 180 + 240
    expect(summary.remainingSongsInSet, 2);
    expect(summary.remainingSongsInSetlist, 3);
    expect(formatDurationClock(520), '08:40');
    expect(formatDurationClock(3725), '1:02:05');
  });

  test('falls back to defaultSongDurationSec (3:15) when song duration is missing', () {
    final songs = {
      's1': Song(id: 's1', title: 'Mit Dauer', durationSec: 200),
      's2': Song(id: 's2', title: 'Ohne Dauer', durationSec: 0),
      's3': Song(id: 's3', title: 'Set 2 Song', durationSec: 0),
    };
    final entries = [
      SetlistEntry(id: 'm1', entryType: SetlistEntryType.setBreak, label: 'Set 1'),
      SetlistEntry(id: 'e1', entryType: SetlistEntryType.song, songId: 's1'),
      SetlistEntry(id: 'e2', entryType: SetlistEntryType.song, songId: 's2'),
      SetlistEntry(id: 'm2', entryType: SetlistEntryType.pause, label: 'Pause'),
      SetlistEntry(id: 'm3', entryType: SetlistEntryType.setBreak, label: 'Set 2'),
      SetlistEntry(id: 'e3', entryType: SetlistEntryType.song, songId: 's3'),
    ];

    final summary = calculateSetlistTiming(
      entries: entries,
      songsById: songs,
      currentEntryId: 'e1',
      currentSongId: 's1',
      defaultSongDurationSec: 195,
    );

    expect(summary.setRemainingSec, 395); // 200 + 195
    expect(summary.setlistRemainingSec, 590); // 200 + 195 + 195

    final set1Dur = calculateSetDurationSec(
      entries: entries,
      setHeaderIndex: 0,
      songsById: songs,
      defaultSongDurationSec: 195,
    );
    final set2Dur = calculateSetDurationSec(
      entries: entries,
      setHeaderIndex: 4,
      songsById: songs,
      defaultSongDurationSec: 195,
    );
    expect(set1Dur, 395);
    expect(set2Dur, 195);
    expect(formatDurationClock(set2Dur), '03:15');
  });
}
