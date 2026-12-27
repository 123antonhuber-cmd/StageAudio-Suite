import 'dart:io';

import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:stagebook/data/stagebook_repository.dart';
import 'package:stagebook/main.dart';
import 'package:stagebook/models/stagebook_models.dart';
import 'package:stagebook/ui/dialogs/midi_osc_catalog_dialog.dart';
import 'package:stagebook/ui/dialogs/setlist_editor_dialog.dart';
import 'package:stagebook/ui/dialogs/song_catalog_dialog.dart';
import 'package:stagebook/ui/theme/stage_theme.dart';
import 'package:stagebook/ui/widgets/ipad_preview_frame.dart';
import 'package:stagebook/ui/widgets/setlist_sidebar.dart';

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
      expect(find.text('HAVARIE'), findsNothing);
      // Top-bar shows both Title and Artist on one line
      expect(find.textContaining('Gianna'), findsWidgets);
      expect(find.textContaining('Pietro Basile'), findsOneWidget);
      // Permanent active user pill in footer; MIDI preview removed
      expect(find.text('toni'), findsOneWidget);
      expect(find.text('Keine MIDI-Befehle'), findsNothing);
      expect(find.text('MIDI-/OSC-Vorschau'), findsNothing);
      // Set 1 duration: 218s (Gianna) + 195s default (Ohne Sänger) = 413s = 06:53
      expect(find.text('06:53'), findsWidgets);

      // Verify Setlist.isFavorite JSON round-trip
      final restoredSl = Setlist.fromJson(repo.db.setlists.first.toJson());
      expect(restoredSl.isFavorite, isTrue);

      // Rotate to Portrait 10" (810×1080) with narrow scaled sidebar (160px) and Master controls
      await tester.tap(find.text('Drehen'));
      await tester.pump();
      expect(find.text('iPad 10" Hochformat (810×1080)'), findsOneWidget);
      expect(find.textContaining('Pietro Basile'), findsOneWidget);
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

  testWidgets('LiveStageScreen renders cleanly on iPhone size (390×844) without overflow',
      (tester) async {
    tester.view.physicalSize = const Size(390, 844);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);
    addTearDown(tester.view.resetDevicePixelRatio);

    late Directory tmpDir;
    late StageBookRepository repo;
    await tester.runAsync(() async {
      tmpDir = await Directory.systemTemp.createTemp('stagebook_iphone_');
      repo = StageBookRepository(customRootDir: tmpDir);
      await repo.initialize();
      repo.db.settings.startAsMaster = true;
      await repo.upsertSong(Song(
        id: 's1',
        title: 'Very Long Live Song Title',
        artist: 'Sound Celebration',
        customFields: {'Sänger': 'Toni'},
      ));
    });

    try {
      await tester.pumpWidget(
        StageBookApp(repository: repo, enableNetworking: false),
      );
      await tester.pump();

      expect(find.textContaining('Very Long Live Song Title'), findsOneWidget);
      expect(find.text('toni'), findsOneWidget);
      expect(find.text('Keine MIDI-Befehle'), findsNothing);
      expect(tester.takeException(), isNull);
    } finally {
      await tester.runAsync(() async {
        if (await tmpDir.exists()) {
          await tmpDir.delete(recursive: true);
        }
      });
    }
  });

  testWidgets('SetlistSidebar auto-scrolls to the active song on open',
      (tester) async {
    tester.view.physicalSize = const Size(810, 600);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);
    addTearDown(tester.view.resetDevicePixelRatio);

    final songs = [
      for (var i = 1; i <= 40; i++)
        Song(id: 's$i', title: 'Song Nummer $i', artist: 'Band'),
    ];
    final songsById = {for (final s in songs) s.id: s};
    final setlist = Setlist(
      id: 'sl1',
      name: 'AutoScroll Test',
      entries: [
        for (var i = 1; i <= 40; i++)
          SetlistEntry(
            id: 'e$i',
            entryType: SetlistEntryType.song,
            songId: 's$i',
          ),
      ],
    );

    await tester.pumpWidget(
      MaterialApp(
        theme: buildStageDarkTheme(),
        home: Scaffold(
          body: SetlistSidebar(
            width: 270,
            setlists: [setlist],
            activeSetlistId: 'sl1',
            allSongs: songs,
            songsById: songsById,
            selectedSongId: 's30',
            selectedEntryId: 'e30',
            activeUserName: 'toni',
            visibleFields: const ['singer', 'key', 'tempo', 'duration'],
            defaultSongDurationSec: 195,
            onSelectSetlist: (_) {},
            onSelectSong: (_, _) {},
            onOpenSetlistCatalog: () {},
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();

    expect(find.text('Song Nummer 30'), findsOneWidget);
    expect(tester.takeException(), isNull);
  });

  testWidgets('SongCatalogBody jumps to and highlights the active song on open',
      (tester) async {
    tester.view.physicalSize = const Size(960, 620);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);
    addTearDown(tester.view.resetDevicePixelRatio);

    late Directory tmpDir;
    late StageBookRepository repo;
    await tester.runAsync(() async {
      tmpDir = await Directory.systemTemp.createTemp('stagebook_cat_scroll_');
      repo = StageBookRepository(customRootDir: tmpDir);
      await repo.initialize();
      for (var i = 1; i <= 40; i++) {
        final numStr = i.toString().padLeft(2, '0');
        await repo.upsertSong(
          Song(id: 's$numStr', title: 'Katalog Song $numStr', artist: 'Band'),
        );
      }
    });

    try {
      await tester.pumpWidget(
        MaterialApp(
          theme: buildStageDarkTheme(),
          home: Scaffold(
            body: SongCatalogBody(
              repository: repo,
              activeSongId: 's35',
              onOpenSong: (_) {},
              onCreateSong: () async {},
              onEditSong: (_) async {},
            ),
          ),
        ),
      );
      await tester.pumpAndSettle();

      expect(find.text('Katalog Song 35'), findsOneWidget);
      expect(find.text('Aktiv'), findsOneWidget);
      expect(tester.takeException(), isNull);
    } finally {
      await tester.runAsync(() async {
        if (await tmpDir.exists()) {
          await tmpDir.delete(recursive: true);
        }
      });
    }
  });

  testWidgets('MidiOscCatalogBody manages MIDI/OSC devices inline and toggles active/passive',
      (tester) async {
    tester.view.physicalSize = const Size(1024, 720);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);
    addTearDown(tester.view.resetDevicePixelRatio);

    late Directory tmpDir;
    late StageBookRepository repo;
    await tester.runAsync(() async {
      tmpDir = await Directory.systemTemp.createTemp('stagebook_midi_cat_');
      repo = StageBookRepository(customRootDir: tmpDir);
      await repo.initialize();
    });

    try {
      await tester.pumpWidget(
        MaterialApp(
          theme: buildStageDarkTheme(),
          home: Scaffold(
            body: MidiOscCatalogBody(repository: repo),
          ),
        ),
      );
      await tester.pumpAndSettle();

      // Switch inline to Geräte section
      await tester.tap(find.textContaining('Geräte ('));
      await tester.pumpAndSettle();

      expect(find.text('StagePlayer Pro'), findsOneWidget);
      expect(find.text('Keys (USB-MIDI)'), findsOneWidget);
      expect(find.text('E-Drum (USB-MIDI)'), findsOneWidget);
      expect(find.text('AKTIV'), findsNWidgets(3));

      // Toggle first device (sorted alphabetically: E-Drum (USB-MIDI)) to passive
      await tester.runAsync(() async {
        await tester.tap(find.byType(Switch).first);
        await Future<void>.delayed(const Duration(milliseconds: 50));
      });
      await tester.pumpAndSettle();

      expect(repo.db.midiDevices['usb_fuegi_edrum']?.active, isFalse);
      expect(find.text('PASSIV'), findsOneWidget);
      expect(tester.takeException(), isNull);
    } finally {
      await tester.runAsync(() async {
        if (await tmpDir.exists()) {
          await tmpDir.delete(recursive: true);
        }
      });
    }
  });

  testWidgets('SetlistSidebar displays Genre badge only when genre field is enabled',
      (tester) async {
    tester.view.physicalSize = const Size(810, 600);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);
    addTearDown(tester.view.resetDevicePixelRatio);

    final song = Song(
      id: 's1',
      title: 'Bella Napoli',
      artist: 'Band',
      tags: ['Fox'],
      customFields: {'Sänger': 'Toni'},
    );
    final sl = Setlist(
      id: 'sl1',
      name: 'Test',
      entries: [
        SetlistEntry(id: 'e1', entryType: SetlistEntryType.song, songId: 's1'),
      ],
    );

    Widget buildSidebar(List<String> fields) => MaterialApp(
          theme: buildStageDarkTheme(),
          home: Scaffold(
            body: SetlistSidebar(
              width: 280,
              setlists: [sl],
              activeSetlistId: 'sl1',
              allSongs: [song],
              songsById: {'s1': song},
              selectedSongId: 's1',
              selectedEntryId: 'e1',
              activeUserName: 'toni',
              visibleFields: fields,
              defaultSongDurationSec: 195,
              onSelectSetlist: (_) {},
              onSelectSong: (_, _) {},
              onOpenSetlistCatalog: () {},
            ),
          ),
        );

    await tester.pumpWidget(buildSidebar(const ['singer', 'genre', 'duration']));
    await tester.pumpAndSettle();
    expect(find.text('Fox'), findsOneWidget);
    expect(tester.takeException(), isNull);

    await tester.pumpWidget(buildSidebar(const ['singer', 'duration']));
    await tester.pumpAndSettle();
    expect(find.text('Fox'), findsNothing);
    expect(tester.takeException(), isNull);
  });
}
