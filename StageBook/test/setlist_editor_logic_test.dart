import 'package:flutter_test/flutter_test.dart';
import 'package:stagebook/models/stagebook_models.dart';
import 'package:stagebook/utils/setlist_editor_logic.dart';

void main() {
  final songs = {
    's1': Song(id: 's1', title: 'Song 1', durationSec: 218),
    's2': Song(id: 's2', title: 'Song 2', durationSec: 0), // fallback 195s
    's3': Song(id: 's3', title: 'Song 3', durationSec: 180),
    's4': Song(id: 's4', title: 'Song 4', durationSec: 240),
  };

  List<SetlistEntry> sampleEntries() => [
        SetlistEntry(id: 'set1', entryType: SetlistEntryType.setBreak, label: 'Set 1'),
        SetlistEntry(id: 'e1', entryType: SetlistEntryType.song, songId: 's1'),
        SetlistEntry(id: 'e2', entryType: SetlistEntryType.song, songId: 's2'),
        SetlistEntry(id: 'p1', entryType: SetlistEntryType.pause, label: 'Pause'),
        SetlistEntry(id: 'set2', entryType: SetlistEntryType.setBreak, label: 'Set 2'),
        SetlistEntry(id: 'e3', entryType: SetlistEntryType.song, songId: 's3'),
        SetlistEntry(id: 'e4', entryType: SetlistEntryType.song, songId: 's1'),
      ];

  test('extractSetSections calculates song counts and default 3:15 duration fallback', () {
    final sections = extractSetSections(
      sampleEntries(),
      songs,
      defaultSongDurationSec: 195,
    );
    expect(sections.length, 3);
    expect(sections[0].label, 'Set 1');
    expect(sections[0].songCount, 2);
    expect(sections[0].durationSec, 413); // 218 + 195
    expect(sections[1].isPause, isTrue);
    expect(sections[2].label, 'Set 2');
    expect(sections[2].songCount, 2);
    expect(sections[2].durationSec, 398); // 180 + 218
  });

  test('buildVisibleEntryIndices hides songs in collapsed sets while keeping headers and pause songs', () {
    final entries = [
      SetlistEntry(id: 'pre', entryType: SetlistEntryType.song, songId: 's4'),
      ...sampleEntries(),
    ];

    final collapsedSet1 = buildVisibleEntryIndices(entries, {'set1'});
    // pre (0), set1 (1), p1 (4), set2 (5), e3 (6), e4 (7)
    expect(collapsedSet1, [0, 1, 4, 5, 6, 7]);

    final collapsedBoth = buildVisibleEntryIndices(entries, {'set1', 'set2'});
    expect(collapsedBoth, [0, 1, 4, 5]);
  });

  test('reorderSetlistEntries moves single song within and across sets', () {
    final entries = sampleEntries();
    final visible = buildVisibleEntryIndices(entries, {});

    // Swap e1 (vis 1) down past e2 (vis 2) -> raw newVisibleIndex = 3
    final within = reorderSetlistEntries(
      entries: entries,
      visibleIndices: visible,
      oldVisibleIndex: 1,
      newVisibleIndex: 3,
    );
    expect(within.map((e) => e.id).toList(), [
      'set1',
      'e2',
      'e1',
      'p1',
      'set2',
      'e3',
      'e4',
    ]);

    // Move e1 (vis 1) into Set 2 right before e4 (vis 6)
    final across = reorderSetlistEntries(
      entries: entries,
      visibleIndices: visible,
      oldVisibleIndex: 1,
      newVisibleIndex: 6,
    );
    expect(across.map((e) => e.id).toList(), [
      'set1',
      'e2',
      'p1',
      'set2',
      'e3',
      'e1',
      'e4',
    ]);
  });

  test('reorderSetlistEntries moves collapsed and expanded set blocks safely', () {
    final entries = sampleEntries();

    // Collapsed: visible = [set1(0), p1(3), set2(4)]
    final collapsedVis = buildVisibleEntryIndices(entries, {'set1', 'set2'});
    expect(collapsedVis, [0, 3, 4]);

    // Move Set 1 (vis 0) to end (raw newVisibleIndex = 3)
    final movedDown = reorderSetlistEntries(
      entries: entries,
      visibleIndices: collapsedVis,
      oldVisibleIndex: 0,
      newVisibleIndex: 3,
    );
    expect(movedDown.map((e) => e.id).toList(), [
      'p1',
      'set2',
      'e3',
      'e4',
      'set1',
      'e1',
      'e2',
    ]);

    // Move Set 2 (vis 2) before Set 1 (raw newVisibleIndex = 0)
    final movedUp = reorderSetlistEntries(
      entries: entries,
      visibleIndices: collapsedVis,
      oldVisibleIndex: 2,
      newVisibleIndex: 0,
    );
    expect(movedUp.map((e) => e.id).toList(), [
      'set2',
      'e3',
      'e4',
      'set1',
      'e1',
      'e2',
      'p1',
    ]);

    // Expanded: dropping Set 1 onto its own song e2 (vis 2) is a no-op
    final expandedVis = buildVisibleEntryIndices(entries, {});
    final noop = reorderSetlistEntries(
      entries: entries,
      visibleIndices: expandedVis,
      oldVisibleIndex: 0,
      newVisibleIndex: 2,
    );
    expect(noop.map((e) => e.id).toList(), entries.map((e) => e.id).toList());
  });

  test('insertSongIntoSet and moveEntryToSet place songs into targeted set or end', () {
    final entries = sampleEntries();
    final inserted = insertSongIntoSet(
      entries: entries,
      newEntry: SetlistEntry(id: 'new1', entryType: SetlistEntryType.song, songId: 's4'),
      targetSetEntryId: 'set1',
    );
    expect(inserted.map((e) => e.id).toList(), [
      'set1',
      'e1',
      'e2',
      'new1',
      'p1',
      'set2',
      'e3',
      'e4',
    ]);

    final appended = insertSongIntoSet(
      entries: entries,
      newEntry: SetlistEntry(id: 'new2', entryType: SetlistEntryType.song, songId: 's4'),
      targetSetEntryId: null,
    );
    expect(appended.last.id, 'new2');

    // Move e1 (index 1) into Set 2
    final moved = moveEntryToSet(
      entries: entries,
      fromIndex: 1,
      targetSetEntryId: 'set2',
    );
    expect(moved.map((e) => e.id).toList(), [
      'set1',
      'e2',
      'p1',
      'set2',
      'e3',
      'e4',
      'e1',
    ]);
  });

  test('countSongsInSetlist and songSetNamesMap track duplicates and set names', () {
    final entries = [
      SetlistEntry(id: 'intro', entryType: SetlistEntryType.song, songId: 's4'),
      ...sampleEntries(),
    ];
    final counts = countSongsInSetlist(entries);
    expect(counts['s1'], 2);
    expect(counts['s2'], 1);
    expect(counts['s4'], 1);

    final names = songSetNamesMap(entries);
    expect(names['s1'], ['Set 1', 'Set 2']);
    expect(names['s4'], ['Ohne Set']);
  });

  test('analyzeSetlistWarnings detects 3+ singer streaks, guitar switches, and missing OSC', () {
    final wSongs = {
      'a': Song(
        id: 'a',
        title: 'A',
        stagePlayerSongName: 'A',
        customFields: {'Sänger': 'Toni', 'Gitarre': 'Tele'},
      ),
      'b': Song(
        id: 'b',
        title: 'B',
        stagePlayerSongName: 'B',
        customFields: {'Sänger': 'Toni / Frau', 'Gitarre': 'Tele'},
      ),
      'c': Song(
        id: 'c',
        title: 'C',
        customFields: {'Sänger': 'Toni', 'Gitarre': 'Acoustik'},
      ),
      'd': Song(
        id: 'd',
        title: 'D',
        stagePlayerSongName: 'D',
        customFields: {'Sänger': 'Toni', 'Gitarre': 'Acoustik'},
      ),
    };
    final wEntries = [
      SetlistEntry(id: 'set1', entryType: SetlistEntryType.setBreak, label: 'Set 1'),
      SetlistEntry(id: 'e1', entryType: SetlistEntryType.song, songId: 'a'),
      SetlistEntry(id: 'e2', entryType: SetlistEntryType.song, songId: 'b'),
      SetlistEntry(id: 'e3', entryType: SetlistEntryType.song, songId: 'c'),
      SetlistEntry(id: 'p1', entryType: SetlistEntryType.pause, label: 'Pause'),
      SetlistEntry(id: 'set2', entryType: SetlistEntryType.setBreak, label: 'Set 2'),
      SetlistEntry(id: 'e4', entryType: SetlistEntryType.song, songId: 'd'),
    ];

    final warnings = analyzeSetlistWarnings(wEntries, wSongs);
    expect(warnings['e1'], isNull);
    expect(warnings['e2'], isNull);
    final cWarn = warnings['e3']!;
    expect(cWarn.any((w) => w.kind == PlanningWarningKind.singerStreak), isTrue);
    expect(cWarn.any((w) => w.kind == PlanningWarningKind.guitarSwitch), isTrue);
    expect(cWarn.any((w) => w.kind == PlanningWarningKind.missingOsc), isTrue);
    // Reset after pause/setBreak -> no streak on e4
    expect(warnings['e4'], isNull);
  });

  test('singerDistributionForSet counts songs by primary singer within a set', () {
    final dSongs = {
      'a': Song(id: 'a', title: 'A', customFields: {'Sänger': 'Frau'}),
      'b': Song(id: 'b', title: 'B', customFields: {'Sänger': 'Frau'}),
      'c': Song(id: 'c', title: 'C', customFields: {'Sänger': 'Toni'}),
      'd': Song(id: 'd', title: 'D'),
    };
    final dEntries = [
      SetlistEntry(id: 'set1', entryType: SetlistEntryType.setBreak, label: 'Set 1'),
      SetlistEntry(id: 'e1', entryType: SetlistEntryType.song, songId: 'a'),
      SetlistEntry(id: 'e2', entryType: SetlistEntryType.song, songId: 'b'),
      SetlistEntry(id: 'e3', entryType: SetlistEntryType.song, songId: 'c'),
      SetlistEntry(id: 'e4', entryType: SetlistEntryType.song, songId: 'd'),
      SetlistEntry(id: 'set2', entryType: SetlistEntryType.setBreak, label: 'Set 2'),
      SetlistEntry(id: 'e5', entryType: SetlistEntryType.song, songId: 'a'),
    ];

    final dist = singerDistributionForSet(
      entries: dEntries,
      setHeaderIndex: 0,
      songsById: dSongs,
    );
    expect(dist['Frau'], 2);
    expect(dist['Toni'], 1);
    expect(dist['Ohne Sänger'], 1);
  });

  test('batch insert, move, moveEntryBeforeEntry, and set block cloning work cleanly', () {
    final entries = sampleEntries();

    final insertedAt = insertEntriesAtIndex(
      entries: entries,
      newEntries: [
        SetlistEntry(id: 'x1', entryType: SetlistEntryType.song, songId: 's4'),
        SetlistEntry(id: 'x2', entryType: SetlistEntryType.song, songId: 's3'),
      ],
      index: 2,
    );
    expect(insertedAt.sublist(0, 5).map((e) => e.id).toList(), [
      'set1',
      'e1',
      'x1',
      'x2',
      'e2',
    ]);

    final batchMoved = moveMultipleEntriesToSet(
      entries: entries,
      entryIds: {'e1', 'e3'},
      targetSetEntryId: 'set1',
    );
    // Remaining set1 has e2, then moved e1, e3 in original relative order
    expect(batchMoved.sublist(0, 4).map((e) => e.id).toList(), [
      'set1',
      'e2',
      'e1',
      'e3',
    ]);

    final movedBefore = moveEntryBeforeEntry(
      entries: entries,
      sourceEntryId: 'e4',
      targetEntryId: 'e1',
    );
    expect(movedBefore.sublist(0, 4).map((e) => e.id).toList(), [
      'set1',
      'e4',
      'e1',
      'e2',
    ]);

    var counter = 0;
    final cloned = extractSetBlockEntries(
      entries: entries,
      setHeaderIndex: 0,
      idGenerator: () => 'clone_${++counter}',
    );
    expect(cloned.length, 3); // set1 + e1 + e2
    expect(cloned.first.entryType, SetlistEntryType.setBreak);
    expect(cloned.first.id, 'clone_1');
    expect(cloned.first.label, 'Set 1');
    expect(cloned[1].songId, 's1');
    expect(cloned[2].songId, 's2');
  });

  test('buildBoardColumns creates set columns plus Ohne Set only when loose songs exist', () {
    final withoutLoose = buildBoardColumns(
      sampleEntries(),
      songs,
      defaultSongDurationSec: 195,
    );
    expect(withoutLoose.length, 2);
    expect(withoutLoose[0].label, 'Set 1');
    expect(withoutLoose[0].songRealIndices, [1, 2]);
    expect(withoutLoose[0].durationSec, 413);
    expect(withoutLoose[1].label, 'Set 2');
    expect(withoutLoose[1].songRealIndices, [5, 6]);

    final withLoose = buildBoardColumns(
      [
        SetlistEntry(id: 'loose1', entryType: SetlistEntryType.song, songId: 's4'),
        ...sampleEntries(),
      ],
      songs,
      defaultSongDurationSec: 195,
    );
    expect(withLoose.length, 3);
    expect(withLoose.first.headerEntryId, isNull);
    expect(withLoose.first.label, 'Ohne Set');
    expect(withLoose.first.songRealIndices, [0]);
    expect(withLoose.first.durationSec, 240);
  });
}
