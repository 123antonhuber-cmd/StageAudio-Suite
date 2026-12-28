import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';

import 'package:flutter_test/flutter_test.dart';
import 'package:http/http.dart' as http;
import 'package:stagebook/data/stagebook_repository.dart';
import 'package:stagebook/models/stagebook_models.dart';
import 'package:stagebook/network/lan_setlist_sync.dart';

void main() {
  late Directory masterDir;
  late Directory slaveDir;
  late StageBookRepository masterRepo;
  late StageBookRepository slaveRepo;
  late LanSetlistSyncService masterSync;
  late LanSetlistSyncService slaveSync;

  setUp(() async {
    masterDir = await Directory.systemTemp.createTemp('sb_lan_master_');
    slaveDir = await Directory.systemTemp.createTemp('sb_lan_slave_');
    masterRepo = StageBookRepository(customRootDir: masterDir);
    slaveRepo = StageBookRepository(customRootDir: slaveDir);
    await masterRepo.initialize();
    await slaveRepo.initialize();
    masterSync = LanSetlistSyncService();
    slaveSync = LanSetlistSyncService();
  });

  tearDown(() async {
    masterSync.dispose();
    slaveSync.dispose();
    if (await masterDir.exists()) await masterDir.delete(recursive: true);
    if (await slaveDir.exists()) await slaveDir.delete(recursive: true);
  });

  test('Master pushes setlist, songs, MIDI preset and PDF asset to Slave over localhost HTTP', () async {
    final pdfBytes = Uint8List.fromList(utf8.encode('%PDF-1.4 Live Setlist Chart'));
    final srcPdf = File('${masterDir.path}/chart.pdf');
    await srcPdf.writeAsBytes(pdfBytes);

    final song = Song(
      id: 'song_lan_1',
      title: 'Tage wie diese',
      artist: 'Die Toten Hosen',
      tempo: '124',
      tags: ['Rock'],
    );
    await masterRepo.upsertSong(song);
    final doc = await masterRepo.attachDocumentToSong(
      song: song,
      sourceFile: srcPdf,
      displayName: 'Tage Lead',
      users: ['toni'],
    );
    final preset = MidiPreset(
      id: 'mp_lan_1',
      name: 'Rock Crunch',
      deviceId: 'usb_wolfi_keys',
      deviceName: 'Keys (USB-MIDI)',
      users: ['Wolfi'],
    );
    await masterRepo.upsertMidiPresetForSong(song, preset);
    final setlist = Setlist(
      id: 'sl_lan_1',
      name: 'Stadtfest',
      entries: [
        SetlistEntry(
          id: 'e1',
          entryType: SetlistEntryType.song,
          songId: song.id,
        ),
      ],
    );
    await masterRepo.upsertSetlist(setlist);

    // Slave already has personal notes for this song
    await slaveRepo.setActiveUser('Fuegi');
    await slaveRepo.upsertUserSongSettings(UserSongSettings(
      userId: 'Fuegi',
      songId: song.id,
      personalNotes: 'Einzähler 4/4 Rimshot',
      reflowLyricsText: 'Ich wart seit Wochen...',
    ));

    final push = await masterSync.startHostingSetlist(
      repository: masterRepo,
      setlist: setlist,
      bindAddress: InternetAddress.loopbackIPv4,
    );

    // Wrong token must return 403
    final denied = await http.get(Uri.http(
      '127.0.0.1:${push.httpPort}',
      '/stagebook/lan-setlist',
      {'token': 'wrong'},
    ));
    expect(denied.statusCode, 403);

    final report = await slaveSync.fetchAndMergeOffer(
      repository: slaveRepo,
      host: '127.0.0.1',
      port: push.httpPort,
      token: push.token,
    );

    expect(report.setlistId, 'sl_lan_1');
    expect(report.mergeResult.songsInserted, 1);
    expect(report.mergeResult.setlistsInserted, 1);
    expect(report.downloadedAssets, 1);
    expect(report.failedAssets, 0);

    expect(slaveRepo.getSongById('song_lan_1')?.title, 'Tage wie diese');
    expect(slaveRepo.db.midiPresets.containsKey('mp_lan_1'), isTrue);

    final slaveDoc = slaveRepo.db.documents[doc.id]!;
    final slaveFile = slaveRepo.resolveAssetFile(slaveDoc);
    expect(slaveFile, isNotNull);
    expect(await slaveFile!.readAsBytes(), pdfBytes);

    // Personal settings stay untouched!
    final slaveUss = slaveRepo.getUserSongSettings('Fuegi', song.id);
    expect(slaveUss.personalNotes, 'Einzähler 4/4 Rimshot');
    expect(slaveUss.reflowLyricsText, 'Ich wart seit Wochen...');
  });
}
