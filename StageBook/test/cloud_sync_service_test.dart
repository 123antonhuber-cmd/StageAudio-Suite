import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';

import 'package:flutter_test/flutter_test.dart';
import 'package:stagebook/data/stagebook_repository.dart';
import 'package:stagebook/models/stagebook_models.dart';
import 'package:stagebook/services/cloud_sync_service.dart';

class _InMemorySyncBackend implements SyncBackend {
  final Map<String, SyncRecord> records = <String, SyncRecord>{};
  final Map<String, Uint8List> assets = <String, Uint8List>{};
  int uploadCount = 0;
  int downloadCount = 0;

  String _recKey(String ws, String type, String id) => '$ws::$type::$id';
  String _assetKey(String ws, String file) => '$ws/$file';

  @override
  Future<SyncAuthSession> signIn({
    required String email,
    required String password,
  }) async {
    return SyncAuthSession(
      accessToken: 'token_$email',
      refreshToken: 'refresh_$email',
      email: email,
      userId: 'uid_$email',
      expiresAt: DateTime.now().toUtc().add(const Duration(hours: 1)),
    );
  }

  @override
  Future<SyncAuthSession> refreshSession(SyncAuthSession current) async =>
      current;

  @override
  Future<void> testConnection({
    required SyncAuthSession session,
    required String workspaceId,
  }) async {}

  @override
  Future<List<SyncRecord>> pullRecords({
    required SyncAuthSession session,
    required String workspaceId,
    DateTime? since,
  }) async {
    return records.values
        .where((r) =>
            r.workspaceId == workspaceId &&
            (since == null || r.updatedAt.isAfter(since)))
        .toList();
  }

  @override
  Future<void> pushRecords({
    required SyncAuthSession session,
    required List<SyncRecord> records,
  }) async {
    for (final rec in records) {
      this.records[_recKey(rec.workspaceId, rec.entityType, rec.entityId)] =
          rec;
    }
  }

  @override
  Future<bool> assetExists({
    required SyncAuthSession session,
    required String workspaceId,
    required String storageFileName,
  }) async {
    return assets.containsKey(_assetKey(workspaceId, storageFileName));
  }

  @override
  Future<void> uploadAsset({
    required SyncAuthSession session,
    required String workspaceId,
    required String storageFileName,
    required Uint8List bytes,
  }) async {
    uploadCount++;
    assets[_assetKey(workspaceId, storageFileName)] = Uint8List.fromList(bytes);
  }

  @override
  Future<Uint8List?> downloadAsset({
    required SyncAuthSession session,
    required String workspaceId,
    required String storageFileName,
  }) async {
    final data = assets[_assetKey(workspaceId, storageFileName)];
    if (data != null) downloadCount++;
    return data == null ? null : Uint8List.fromList(data);
  }
}

void main() {
  late Directory tempA;
  late Directory tempB;
  late StageBookRepository repoA;
  late StageBookRepository repoB;
  late _InMemorySyncBackend backend;

  setUp(() async {
    tempA = await Directory.systemTemp.createTemp('sb_sync_a_');
    tempB = await Directory.systemTemp.createTemp('sb_sync_b_');
    repoA = StageBookRepository(customRootDir: tempA);
    repoB = StageBookRepository(customRootDir: tempB);
    await repoA.initialize();
    await repoB.initialize();
    backend = _InMemorySyncBackend();
  });

  tearDown(() async {
    if (await tempA.exists()) await tempA.delete(recursive: true);
    if (await tempB.exists()) await tempB.delete(recursive: true);
  });

  test('Bidirectional sync transfers songs, assets (SHA-256 dedup) and preserves personal settings', () async {
    final pdfBytes = Uint8List.fromList(utf8.encode('%PDF-1.4 Test Sheet Content'));
    final tmpPdf = File('${tempA.path}/sheet.pdf');
    await tmpPdf.writeAsBytes(pdfBytes);

    final song = Song(id: 'song_1', title: 'Narcotic', artist: 'Liquido', tempo: '132');
    await repoA.upsertSong(song);
    final doc = await repoA.attachDocumentToSong(
      song: song,
      sourceFile: tmpPdf,
      displayName: 'Narcotic Lead',
      users: ['toni'],
    );
    await repoA.upsertSetlist(Setlist(
      id: 'sl_1',
      name: 'Samstag Gig',
      entries: [
        SetlistEntry(id: 'e1', entryType: SetlistEntryType.song, songId: 'song_1'),
      ],
    ));
    await repoA.upsertUserSongSettings(UserSongSettings(
      userId: 'toni',
      songId: 'song_1',
      personalNotes: 'Tonis Notiz',
    ));

    // Device B has Fuegi's personal notes already
    await repoB.setActiveUser('Fuegi');
    await repoB.upsertUserSongSettings(UserSongSettings(
      userId: 'Fuegi',
      songId: 'song_1',
      personalNotes: 'Fuegis Drum-Notiz',
    ));

    final syncA = CloudSyncService(repository: repoA, overrideBackend: backend);
    final syncB = CloudSyncService(repository: repoB, overrideBackend: backend);
    await syncA.signIn(email: 'toni@band.de', password: 'pw');
    await syncB.signIn(email: 'fuegi@band.de', password: 'pw');

    // Sync A -> Cloud (uploads asset once)
    final r1 = await syncA.syncNow();
    expect(r1.success, isTrue);
    expect(r1.uploadedAssets, 1);
    expect(backend.uploadCount, 1);

    // Sync A again -> asset must be deduplicated (0 extra uploads)
    final r1b = await syncA.syncNow();
    expect(r1b.success, isTrue);
    expect(r1b.uploadedAssets, 0);
    expect(backend.uploadCount, 1);

    // Sync B <- Cloud (downloads song, setlist, asset, keeps Fuegi's note)
    final r2 = await syncB.syncNow();
    expect(r2.success, isTrue);
    expect(repoB.getSongById('song_1')?.title, 'Narcotic');
    expect(repoB.activeSetlists.any((s) => s.id == 'sl_1'), isTrue);
    expect(r2.downloadedAssets, 1);

    final docOnB = repoB.db.documents[doc.id];
    expect(docOnB, isNotNull);
    final fileOnB = repoB.resolveAssetFile(docOnB!);
    expect(fileOnB, isNotNull);
    expect(await fileOnB!.readAsBytes(), pdfBytes);

    expect(
      repoB.getUserSongSettings('Fuegi', 'song_1').personalNotes,
      'Fuegis Drum-Notiz',
    );
    expect(
      repoB.getUserSongSettings('toni', 'song_1').personalNotes,
      'Tonis Notiz',
    );

    syncA.dispose();
    syncB.dispose();
  });

  test('Simultaneous edits after lastSyncedAt create a ConflictCopy restorable as copy', () async {
    final baseTime = DateTime.now().toUtc().subtract(const Duration(minutes: 10));
    final syncTime = DateTime.now().toUtc().subtract(const Duration(minutes: 5));

    await repoA.upsertSong(Song(
      id: 's_cf',
      title: 'Original',
      tempo: '120',
      updatedAt: baseTime,
      updatedBy: 'toni',
    ));
    await repoB.mergeRemoteEntities(songs: [repoA.getSongById('s_cf')!]);

    // Both edit AFTER syncTime
    final localSongA = repoA.getSongById('s_cf')!;
    localSongA
      ..title = 'Version A'
      ..updatedAt = syncTime.add(const Duration(seconds: 20))
      ..updatedBy = 'toni';

    final remoteSongB = Song(
      id: 's_cf',
      title: 'Version B',
      tempo: '128',
      updatedAt: syncTime.add(const Duration(seconds: 40)),
      updatedBy: 'Wolfi',
    );

    final merge = await repoA.mergeRemoteEntities(
      songs: [remoteSongB],
      lastSyncedAt: syncTime,
    );

    expect(merge.conflictsCreated, 1);
    expect(repoA.getSongById('s_cf')!.title, 'Version B');
    expect(repoA.unresolvedConflicts.length, 1);
    final cf = repoA.unresolvedConflicts.first;
    expect(cf.payload['title'], 'Version A');

    final copyId = await repoA.resolveConflictCopy(cf.id, restoreAsCopy: true);
    expect(copyId, isNotNull);
    expect(repoA.getSongById(copyId!)!.title, 'Version A (Konfliktkopie)');
    expect(repoA.unresolvedConflicts, isEmpty);
  });

  test('Merge preserves local MidiDevice portHint and active flag', () async {
    await repoA.upsertMidiDevice(MidiDevice(
      id: 'dev_keys',
      name: 'Keys alt',
      protocol: DeviceProtocol.midi,
      portHint: 'USB-MIDI Port 1',
      active: false,
      channel: 1,
    ));

    await repoA.mergeRemoteEntities(
      midiDevices: [
        MidiDevice(
          id: 'dev_keys',
          name: 'Keys Nord Stage',
          protocol: DeviceProtocol.midi,
          portHint: 'Remote Port',
          active: true,
          channel: 2,
        ),
      ],
    );

    final merged = repoA.db.midiDevices['dev_keys']!;
    expect(merged.name, 'Keys Nord Stage');
    expect(merged.channel, 2);
    expect(merged.portHint, 'USB-MIDI Port 1');
    expect(merged.active, isFalse);
  });

  test('Trash restore and 30-day purgeExpiredTrash work properly', () async {
    await repoA.upsertSong(Song(id: 's_keep', title: 'Keep Me'));
    await repoA.upsertSong(Song(id: 's_old', title: 'Old Trash'));
    await repoA.softDeleteSong('s_keep');
    await repoA.softDeleteSong('s_old');
    repoA.db.songs['s_old']!.deletedAt =
        DateTime.now().toUtc().subtract(const Duration(days: 45));
    await repoA.save();

    expect(repoA.deletedSongs.length, 2);
    final purged = await repoA.purgeExpiredTrash();
    expect(purged, 1);
    expect(repoA.getSongById('s_old'), isNull);
    expect(repoA.getSongById('s_keep')!.isDeleted, isTrue);

    await repoA.restoreSong('s_keep');
    expect(repoA.getSongById('s_keep')!.isDeleted, isFalse);
  });

  test('syncNow emits monotonically non-decreasing SyncProgress and resets progress afterwards', () async {
    final pdfBytes = Uint8List.fromList(utf8.encode('%PDF-1.4 Progress Test'));
    final tmpPdf = File('${tempA.path}/prog.pdf');
    await tmpPdf.writeAsBytes(pdfBytes);

    final song = Song(id: 's_prog', title: 'Progress Song');
    await repoA.upsertSong(song);
    await repoA.attachDocumentToSong(
      song: song,
      sourceFile: tmpPdf,
      displayName: 'Prog Lead',
      users: ['toni'],
    );

    final syncA = CloudSyncService(repository: repoA, overrideBackend: backend);
    await syncA.signIn(email: 'toni@band.de', password: 'pw');

    final seenFractions = <double>[];
    final seenPhases = <String>[];
    syncA.addListener(() {
      final p = syncA.progress;
      if (p != null) {
        seenPhases.add(p.phase);
        if (p.fraction != null) {
          seenFractions.add(p.fraction!);
        }
      }
    });

    final report = await syncA.syncNow();
    expect(report.success, isTrue);
    expect(seenPhases, isNotEmpty);
    expect(seenFractions, isNotEmpty);
    for (var i = 1; i < seenFractions.length; i++) {
      expect(seenFractions[i], greaterThanOrEqualTo(seenFractions[i - 1]));
    }
    expect(seenFractions.last, 1.0);
    expect(syncA.progress, isNull);
    expect(syncA.isSyncing, isFalse);
    syncA.dispose();
  });

  test('SyncLogEntry persists change details across restarts, records LAN events and clears cleanly', () async {
    final pdfBytes = Uint8List.fromList(utf8.encode('%PDF-1.4 Log Test'));
    final tmpPdf = File('${tempA.path}/log.pdf');
    await tmpPdf.writeAsBytes(pdfBytes);

    final song = Song(id: 's_log', title: 'Log Song');
    await repoA.upsertSong(song);
    await repoA.attachDocumentToSong(
      song: song,
      sourceFile: tmpPdf,
      displayName: 'Log Lead',
      users: ['toni'],
    );
    await repoA.upsertSetlist(Setlist(
      id: 'sl_log',
      name: 'Log Gig',
      entries: [
        SetlistEntry(id: 'el1', entryType: SetlistEntryType.song, songId: 's_log'),
      ],
    ));

    final syncA = CloudSyncService(repository: repoA, overrideBackend: backend);
    final syncB = CloudSyncService(repository: repoB, overrideBackend: backend);
    await syncA.signIn(email: 'toni@band.de', password: 'pw');
    await syncB.signIn(email: 'fuegi@band.de', password: 'pw');

    await syncA.syncNow();
    final rB = await syncB.syncNow();
    expect(rB.success, isTrue);

    expect(syncB.history, isNotEmpty);
    final entry = syncB.history.first;
    expect(entry.source, 'cloud');
    expect(entry.success, isTrue);
    expect(entry.details.any((d) => d.contains('Song neu: "Log Song"')), isTrue);
    expect(entry.details.any((d) => d.contains('Setlist neu: "Log Gig"')), isTrue);
    expect(
      entry.details.any((d) => d.contains('Datei heruntergeladen: "Log Lead"')),
      isTrue,
    );

    await syncB.recordLanSyncEvent(
      summary: 'Setlist "Stadtfest" per WLAN empfangen',
      details: const ['Song neu: "Test"'],
      downloadedAssets: 1,
    );
    expect(syncB.history.length, 2);
    expect(syncB.history.first.source, 'lan');

    // Reload in a fresh CloudSyncService instance to verify disk persistence
    syncB.dispose();
    final syncB2 = CloudSyncService(repository: repoB, overrideBackend: backend);
    await syncB2.initialize();
    expect(syncB2.history.length, 2);
    expect(syncB2.history.first.source, 'lan');
    expect(syncB2.history[1].details.any((d) => d.contains('Log Song')), isTrue);

    await syncB2.clearHistory();
    expect(syncB2.history, isEmpty);
    expect(File('${tempB.path}/cloud_sync_log.json').existsSync(), isFalse);

    syncA.dispose();
    syncB2.dispose();
  });
}
