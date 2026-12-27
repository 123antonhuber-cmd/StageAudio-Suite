import 'dart:io';

import 'package:flutter_test/flutter_test.dart';
import 'package:stagebook/data/stagebook_repository.dart';
import 'package:stagebook/models/stagebook_models.dart';
import 'package:stagebook/services/bandhelper_importer.dart';

void main() {
  group('BandHelperImporter', () {
    test(
      'imports personal_lyrics_<User> with HTML, unified MSB/LSB/PC, notes for toni, and set placeholders',
      () {
        final sampleJson = <String, dynamic>{
          'custom_field': {
            'cf1': {'name': 'Sänger'},
            'cf2': {'name': 'Gitarre'},
            'cf3': {'name': 'Notiz'},
          },
          'tag': {
            't1': {'name': 'Rock'},
          },
          'midi_device': {
            'devFm9': {
              'name': 'FM9',
              'channel': '7',
              'numbering': '1',
              'port': 'FM9_Widi Bluetooth',
              'users': 'toni',
              'active': '1',
            },
            'devMotif': {
              'name': 'Motif Rack',
              'channel': '1',
              'numbering': '1',
              'users': 'Wolfi',
              'active': '1',
            },
            'devSp': {
              'name': 'StagePlayer',
              'channel': '13',
              'numbering': '1',
              'users': 'toni,Wolfi,Fuegi',
              'active': '1',
            },
          },
          'midi_preset': {
            'pFm9': {
              'name': 'Hallo Klaus 028 FM9',
              'users': 'toni',
              'midi_programs': 'devFm9||0|28',
              'midi_controllers': 'devFm9|20|0',
              'osc_messages': '',
              'active': '1',
            },
            'pMotif': {
              'name': 'XS Jump',
              'users': 'Wolfi',
              'midi_programs': 'devMotif|63|68|93',
              'midi_controllers': '',
              'osc_messages': '',
              'active': '1',
            },
            'pOsc': {
              'name': 'Hallo Klaus OSC',
              'users': 'toni,Fuegi,Wolfi',
              'midi_programs': '',
              'midi_controllers': '',
              'osc_messages': 'devSp|/stageplayer/song|Hallo Klaus(s)',
              'active': '1',
            },
          },
          'document': {
            'd1': {
              'name': 'Hallo Klaus',
              'format': 'pdf',
              'users': 'toni,Bianca',
              'active': '1',
            },
            'dUnassigned': {
              'name': 'Unassigned',
              'format': 'pdf',
              'users': '',
              'active': '1',
            },
          },
          'song': {
            's1': {
              'name': 'Hallo Klaus',
              'artist': 'Nickerbocker',
              'key': 'G',
              'tempo': '128',
              'duration': '210',
              'tags': 't1',
              'custom_cf1': 'Bianca',
              'custom_cf2': 'Tele',
              'custom_cf3': 'Auftakt 3!',
              'documents': 'd1,dUnassigned',
              'midi_presets': 'pFm9,pMotif,pOsc',
              'personal_lyrics_Fuegi':
                  '<p><span style="color: #51D43E;"><strong>4vor Wolfi</strong></span></p>',
              'personal_lyrics_Wolfi': '<p>Synth Pad C</p>',
              'notes': '<p>Ansage Rock!</p>',
              'active': '1',
            },
          },
          'set_list_set_name': {
            'set1': {'name': 'Party 1'},
          },
          'set_list_pause_name': {
            'pau1': {'name': 'Pause'},
          },
          'set_list': {
            'sl1': {
              'name': 'Stadtfest',
              'users': 'toni,Fuegi,Wolfi,Bianca,Kessy',
              'songs': '-set1,s1,-,s1,~,-pau1',
              'active': '1',
            },
          },
        };

        final bundle = parseBandHelperJson(sampleJson);
        final db = bundle.database;

        final song = db.songs['s1']!;
        expect(song.sharedLyrics, isEmpty);
        expect(song.sharedNotes, isEmpty);
        expect(song.genreSummary, 'Rock');
        expect(db.genres.any((g) => g.name == 'Rock'), isTrue);

        // personal_lyrics_Fuegi preserved with HTML formatting!
        final fuegiUss = db.userSongSettings['Fuegi::s1']!;
        expect(fuegiUss.reflowLyricsText, contains('#51D43E'));
        expect(fuegiUss.reflowLyricsText, contains('4vor Wolfi'));
        expect(fuegiUss.personalNotes, isEmpty);

        // personal_lyrics_Wolfi assigned ONLY to Wolfi!
        final wolfiUss = db.userSongSettings['Wolfi::s1']!;
        expect(wolfiUss.reflowLyricsText, '<p>Synth Pad C</p>');
        expect(wolfiUss.personalNotes, isEmpty);

        // Notes strictly for toni
        final toniUss = db.userSongSettings['toni::s1']!;
        expect(toniUss.reflowLyricsText, isEmpty);
        expect(toniUss.personalNotes, contains('Ansage Rock!'));
        expect(toniUss.personalNotes, contains('Auftakt 3!'));

        // Unified MSB/LSB/PC step for FM9 (3 steps total: PC+LSB, Delay 40ms, CC#20)
        final fm9Preset = db.midiPresets['pFm9']!;
        expect(fm9Preset.steps.length, 3);
        expect(fm9Preset.steps[0].type, MidiStepType.programChange);
        expect(fm9Preset.steps[0].bankMsb, isNull);
        expect(fm9Preset.steps[0].bankLsb, 0);
        expect(fm9Preset.steps[0].number, 28);
        expect(
          fm9Preset.steps[0].toReadableString(),
          'FM9 • Ch7 • LSB:0 / PC:28',
        );
        expect(fm9Preset.steps[1].type, MidiStepType.delayMs);
        expect(fm9Preset.steps[1].delayMs, 40);
        expect(fm9Preset.steps[2].type, MidiStepType.controlChange);

        // Unified MSB/LSB/PC step for Motif Rack (1 step total!)
        final motifPreset = db.midiPresets['pMotif']!;
        expect(motifPreset.steps.length, 1);
        expect(motifPreset.steps[0].bankMsb, 63);
        expect(motifPreset.steps[0].bankLsb, 68);
        expect(motifPreset.steps[0].number, 93);
        expect(
          motifPreset.steps[0].toReadableString(),
          'Motif Rack • Ch1 • MSB:63 / LSB:68 / PC:93',
        );
      },
    );

    test('normalizes filenames with extra spaces around underscore and before dot', () {
      expect(
        normalizeDocumentKey('Aber bitte mit Sahne _BiancaVersion.pdf'),
        normalizeDocumentKey('Aber bitte mit Sahne_BiancaVersion.pdf'),
      );
      expect(
        normalizeDocumentKey('Narcotic .pdf'),
        normalizeDocumentKey('Narcotic.pdf'),
      );
      expect(
        normalizeDocumentKey('Dream a little dream .jpg'),
        normalizeDocumentKey('Dream a little dream.jpg'),
      );
    });

    test('dry-run reads real BandHelper backup with Fuegi formatted lyrics', () async {
      final envPath = Platform.environment['STAGEBOOK_REAL_BACKUP_DIR'];
      final realDir = Directory(
        (envPath != null && envPath.trim().isNotEmpty)
            ? envPath.trim()
            : r'c:\Users\123an\Documents\Bandhelper Sicherung\24.12.2026',
      );
      if (!await realDir.exists()) return;

      final tmpDir = await Directory.systemTemp.createTemp('stagebook_real_');
      try {
        final repo = StageBookRepository(customRootDir: tmpDir);
        await repo.initialize();

        final report = await BandHelperImporter.importFromDirectory(
          realDir,
          repo,
          copyAssetsToCache: false,
        );

        expect(report.usersImported, 5);
        expect(report.songsImported, 256);
        expect(report.setlistsImported, 28);
        expect(report.documentsMatched, greaterThanOrEqualTo(545));
        expect(report.personalLyricsForFuegi, greaterThanOrEqualTo(140));
        expect(report.personalLyricsForOtherUsers, greaterThan(10));
        expect(report.personalNotesForToni, greaterThan(80));

        // Verify Narcotic .pdf matched MTHfBo (toni)
        expect(repo.db.documents['MTHfBo']?.originalFilename, 'Narcotic .pdf');

        // Verify Bella Napoli HTML formatting for Fuegi
        final bella = repo.db.songs.values.firstWhere(
          (s) => s.title.toLowerCase().contains('bella napoli'),
        );
        final fuegiBella = repo.getUserSongSettings('Fuegi', bella.id);
        expect(fuegiBella.reflowLyricsText, contains('4vor Wolfi'));
        expect(fuegiBella.reflowLyricsText, contains('#51D43E'));

        // Verify Wolfi received NO notes from toni
        final wolfiNotesCount = repo.db.userSongSettings.values
            .where((u) => u.userId == 'Wolfi' && u.personalNotes.isNotEmpty)
            .length;
        expect(wolfiNotesCount, 0);
      } finally {
        if (await tmpDir.exists()) {
          await tmpDir.delete(recursive: true);
        }
      }
    });

    test('imports from parent folder containing a dated backup subfolder', () async {
      final parentDir = await Directory.systemTemp.createTemp('stagebook_nested_');
      final repoDir = await Directory.systemTemp.createTemp('stagebook_nested_repo_');
      try {
        final datedSub = Directory('${parentDir.path}/24.12.2026');
        final docsSub = Directory('${datedSub.path}/documents_1');
        await docsSub.create(recursive: true);

        final jsonFile = File('${datedSub.path}/Sound Celebration 1.json');
        await jsonFile.writeAsString('''
{
  "song": {
    "s1": {
      "name": "Nested Song",
      "artist": "Band",
      "active": "1",
      "documents": "d1"
    }
  },
  "document": {
    "d1": {
      "name": "Nested Song",
      "format": "pdf",
      "users": "toni",
      "active": "1"
    }
  }
}
''');
        await File('${docsSub.path}/Nested Song.pdf').writeAsBytes([1, 2, 3, 4]);

        final repo = StageBookRepository(customRootDir: repoDir);
        await repo.initialize();

        final report = await BandHelperImporter.importFromDirectory(
          parentDir,
          repo,
          copyAssetsToCache: true,
        );

        expect(report.songsImported, 1);
        expect(report.documentsMatched, 1);
        expect(repo.db.songs['s1']?.title, 'Nested Song');
      } finally {
        if (await parentDir.exists()) {
          await parentDir.delete(recursive: true);
        }
        if (await repoDir.exists()) {
          await repoDir.delete(recursive: true);
        }
      }
    });
  });
}
