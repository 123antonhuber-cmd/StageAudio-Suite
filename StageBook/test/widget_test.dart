import 'dart:io';

import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:stagebook/data/stagebook_repository.dart';
import 'package:stagebook/main.dart';
import 'package:stagebook/models/stagebook_models.dart';
import 'package:stagebook/ui/dialogs/setlist_editor_dialog.dart';
import 'package:stagebook/ui/theme/stage_theme.dart';
import 'package:stagebook/ui/widgets/ipad_preview_frame.dart';

void main() {
  testWidgets('StageBookApp renders welcome screen when empty', (tester) async {
    tester.view.physicalSize = const Size(1280, 800);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);
    addTearDown(tester.view.resetDevicePixelRatio);

    late Directory tmpDir;
    late StageBookRepository repo;
    await tester.runAsync(() async {
      tmpDir = await Directory.systemTemp.createTemp('stagebook_widget_');
      repo = StageBookRepository(customRootDir: tmpDir);
      await repo.initialize();
    });

    try {
      await tester.pumpWidget(
        StageBookApp(repository: repo, enableNetworking: false),
      );
      await tester.pump();

      expect(find.text('StageBook'), findsOneWidget);
      expect(find.text('Willkommen bei StageBook'), findsOneWidget);
      expect(find.text('BandHelper-Backup importieren'), findsOneWidget);
    } finally {
      await tester.runAsync(() async {
        if (await tmpDir.exists()) {
          await tmpDir.delete(recursive: true);
        }
      });
    }
  });

  testWidgets('IpadPreviewFrame renders 10-inch landscape, portrait, and narrow sidebar without overflow',
      (tester) async {
    tester.view.physicalSize = const Size(1400, 1000);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);
    addTearDown(tester.view.resetDevicePixelRatio);

    late Directory tmpDir;
    late StageBookRepository repo;
    await tester.runAsync(() async {
      tmpDir = await Directory.systemTemp.createTemp('stagebook_ipad_');
      repo = StageBookRepository(customRootDir: tmpDir);
      await repo.initialize();
      repo.db.settings.sidebarWidth = 160.0;
      repo.db.settings.startAsMaster = true;
      final song = Song(
        id: 's1',
        title: 'Gianna',
        artist: 'Pietro Basile',
        musicalKey: 'A',
        durationSec: 218,
        customFields: {'Sänger': 'Wolfi'},
      );
      final songNoSinger = Song(
        id: 's2',
        title: 'Ohne Sänger',
        artist: 'Band',
        durationSec: 0,
      );
      await repo.upsertSong(song);
      await repo.upsertSong(songNoSinger);
      await repo.upsertSetlist(Setlist(
        id: 'sl1',
        name: 'Fasching 2026',
        isFavorite: true,
        entries: [
          SetlistEntry(
            id: 'm1',
            entryType: SetlistEntryType.setBreak,
            label: 'Set 1',
          ),
          SetlistEntry(
            id: 'e1',
            entryType: SetlistEntryType.song,
            songId: 's1',
          ),
          SetlistEntry(
            id: 'e2',
            entryType: SetlistEntryType.song,
            songId: 's2',
          ),
        ],
      ));
    });

    try {
      await tester.pumpWidget(
        StageBookApp(
          repository: repo,
          enableNetworking: false,
          initialPreviewMode: IpadPreviewMode.landscape10,
        ),
      );
      await tester.pump();
      expect(find.text('iPad 10" Querformat (1080×810)'), findsOneWidget);
      expect(find.text('Drehen'), findsOneWidget);
      expect(find.text('MASTER'), findsOneWidget);
      expect(find.text('START'), findsOneWidget);
      expect(find.text('HAVARIE'), findsOneWidget);
      // Top-bar shows both Title and Artist
      expect(find.text('Gianna'), findsWidgets);
      expect(find.text('Pietro Basile'), findsOneWidget);
      // Set 1 duration: 218s (Gianna) + 195s default (Ohne Sänger) = 413s = 06:53
      expect(find.text('06:53'), findsWidgets);

      // Verify Setlist.isFavorite JSON round-trip
      final restoredSl = Setlist.fromJson(repo.db.setlists.first.toJson());
      expect(restoredSl.isFavorite, isTrue);

      // Rotate to Portrait 10" (810×1080) with narrow scaled sidebar (160px) and Master controls
      await tester.tap(find.text('Drehen'));
      await tester.pump();
      expect(find.text('iPad 10" Hochformat (810×1080)'), findsOneWidget);
      expect(find.text('Pietro Basile'), findsOneWidget);
    } finally {
      await tester.runAsync(() async {
        if (await tmpDir.exists()) {
          await tmpDir.delete(recursive: true);
        }
      });
    }
  });

  testWidgets('SetlistEditorDialog renders durations, usage badges, Mini-Ansicht and unassigned filter at desktop and iPad portrait',
      (tester) async {
    tester.view.physicalSize = const Size(1280, 800);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);
    addTearDown(tester.view.resetDevicePixelRatio);

    final s1 = Song(
      id: 's1',
      title: 'Gianna',
      artist: 'Pietro Basile',
      durationSec: 218,
      customFields: {'Sänger': 'Wolfi', 'Gitarre': 'Acoustik'},
    );
    final s2 = Song(
      id: 's2',
      title: 'Ohne Dauer',
      artist: 'Band',
      durationSec: 0,
      customFields: {'Gitarre': 'Tele'},
    );
    final s3 = Song(
      id: 's3',
      title: 'Freier Song',
      artist: 'Artist 3',
      durationSec: 200,
      customFields: {'Sänger': 'Toni'},
    );
    final songsList = [s1, s2, s3];
    final songsById = {for (final s in songsList) s.id: s};
    final setlist = Setlist(
      id: 'sl1',
      name: 'Sommerfest',
      entries: [
        SetlistEntry(id: 'set1', entryType: SetlistEntryType.setBreak, label: 'Set 1'),
        SetlistEntry(id: 'e1', entryType: SetlistEntryType.song, songId: 's1'),
        SetlistEntry(id: 'e2', entryType: SetlistEntryType.song, songId: 's2'),
        SetlistEntry(id: 'set2', entryType: SetlistEntryType.setBreak, label: 'Set 2'),
        SetlistEntry(id: 'e3', entryType: SetlistEntryType.song, songId: 's1'),
      ],
    );

    await tester.pumpWidget(
      MaterialApp(
        theme: buildStageDarkTheme(),
        home: Scaffold(
          body: SetlistEditorDialog(
            existingSetlist: setlist,
            allSongs: songsList,
            songsById: songsById,
            defaultSongDurationSec: 195,
            onSave: (_) async {},
          ),
        ),
      ),
    );
    await tester.pump();

    // Set 1 total = 218 + 195 = 413s = 06:53; Set 2 total = 218s = 03:38
    expect(find.text('2 Songs • 06:53'), findsOneWidget);
    expect(find.text('1 Songs • 03:38'), findsOneWidget);
    // Per-set numbering: "1." appears in BOTH Set 1 and Set 2
    expect(find.text('1.'), findsNWidgets(2));
    // Colored guitar badges render in editor and pool
    expect(find.text('Acoustik'), findsWidgets);
    expect(find.text('Tele'), findsWidgets);
    // Duplicate badge 2× for Gianna and 1× for Ohne Dauer
    expect(find.text('2×'), findsWidgets);
    expect(find.text('1×'), findsOneWidget);

    // Toggle Mini-Ansicht -> songs inside Set 1 & Set 2 collapse, headers remain
    await tester.tap(find.text('Mini-Ansicht'));
    await tester.pump();
    expect(find.text('Alle auf'), findsOneWidget);
    expect(find.text('SET 1'), findsOneWidget);
    expect(find.text('SET 2'), findsOneWidget);

    // Tap "Nur unverteilte (1)" -> only "Freier Song" should remain in right picker
    await tester.tap(find.text('Nur unverteilte (1)'));
    await tester.pump();
    expect(find.text('Freier Song'), findsOneWidget);
    // Gianna & Ohne Dauer are hidden from both collapsed left sets AND filtered right picker
    expect(find.text('Gianna'), findsNothing);
    expect(find.text('Ohne Dauer'), findsNothing);

    // Verify iPad Portrait (810×1080) renders without overflow in List view
    tester.view.physicalSize = const Size(810, 1080);
    await tester.pump();
    expect(find.text('SET 1'), findsOneWidget);
    expect(find.text('Freier Song'), findsOneWidget);
    expect(find.text('Set importieren'), findsOneWidget);
    // Guitar switch warning (Acoustik -> Tele) is detected automatically
    expect(find.text('Hinweise (1)'), findsOneWidget);

    // Switch to multi-column Board view at iPad Portrait (810×1080)
    await tester.tap(find.text('Board'));
    await tester.pump();
    expect(find.text('SET 1'), findsOneWidget);
    expect(find.text('SET 2'), findsOneWidget);
    expect(find.text('Song-Pool'), findsOneWidget);
    expect(find.text('2 • 06:53'), findsOneWidget);
    expect(find.text('1 • 03:38'), findsOneWidget);

    // Toggle Song-Pool off in Board view for full-width multi-column grid
    await tester.tap(find.text('Song-Pool'));
    await tester.pump();
    expect(find.text('SET 1'), findsOneWidget);
    expect(find.text('Freier Song'), findsNothing);

    // Verify Desktop (1280×800) Board view with Song-Pool back on
    tester.view.physicalSize = const Size(1280, 800);
    await tester.tap(find.text('Song-Pool'));
    await tester.pump();
    expect(find.text('SET 1'), findsOneWidget);
    expect(find.text('Freier Song'), findsOneWidget);
  });
}
