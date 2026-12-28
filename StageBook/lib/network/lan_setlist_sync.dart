import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:crypto/crypto.dart';
import 'package:flutter/foundation.dart';
import 'package:http/http.dart' as http;
import 'package:uuid/uuid.dart';

import '../data/stagebook_repository.dart';
import '../models/stagebook_models.dart';

class LanSetlistBundle {
  LanSetlistBundle({
    required this.setlist,
    List<Song>? songs,
    List<DocumentAsset>? documents,
    List<MidiPreset>? midiPresets,
    List<MidiDevice>? midiDevices,
    List<BandUser>? users,
    List<NamedColorOption>? singers,
    List<NamedColorOption>? guitars,
    List<NamedColorOption>? keysOptions,
    List<NamedColorOption>? genres,
  })  : songs = songs ?? <Song>[],
        documents = documents ?? <DocumentAsset>[],
        midiPresets = midiPresets ?? <MidiPreset>[],
        midiDevices = midiDevices ?? <MidiDevice>[],
        users = users ?? <BandUser>[],
        singers = singers ?? <NamedColorOption>[],
        guitars = guitars ?? <NamedColorOption>[],
        keysOptions = keysOptions ?? <NamedColorOption>[],
        genres = genres ?? <NamedColorOption>[];

  final Setlist setlist;
  final List<Song> songs;
  final List<DocumentAsset> documents;
  final List<MidiPreset> midiPresets;
  final List<MidiDevice> midiDevices;
  final List<BandUser> users;
  final List<NamedColorOption> singers;
  final List<NamedColorOption> guitars;
  final List<NamedColorOption> keysOptions;
  final List<NamedColorOption> genres;

  Map<String, dynamic> toJson() => {
        'bundleVersion': 1,
        'setlist': setlist.toJson(),
        'songs': songs.map((s) => s.toJson()).toList(),
        'documents': documents.map((d) => d.toJson()).toList(),
        'midiPresets': midiPresets.map((p) => p.toJson()).toList(),
        'midiDevices': midiDevices.map((d) => d.toJson()).toList(),
        'users': users.map((u) => u.toJson()).toList(),
        'singers': singers.map((o) => o.toJson()).toList(),
        'guitars': guitars.map((o) => o.toJson()).toList(),
        'keysOptions': keysOptions.map((o) => o.toJson()).toList(),
        'genres': genres.map((o) => o.toJson()).toList(),
      };

  factory LanSetlistBundle.fromJson(Map<String, dynamic> json) =>
      LanSetlistBundle(
        setlist: Setlist.fromJson(
          json['setlist'] as Map<String, dynamic>? ?? const {},
        ),
        songs: (json['songs'] as List<dynamic>?)
                ?.whereType<Map<String, dynamic>>()
                .map(Song.fromJson)
                .toList() ??
            <Song>[],
        documents: (json['documents'] as List<dynamic>?)
                ?.whereType<Map<String, dynamic>>()
                .map(DocumentAsset.fromJson)
                .toList() ??
            <DocumentAsset>[],
        midiPresets: (json['midiPresets'] as List<dynamic>?)
                ?.whereType<Map<String, dynamic>>()
                .map(MidiPreset.fromJson)
                .toList() ??
            <MidiPreset>[],
        midiDevices: (json['midiDevices'] as List<dynamic>?)
                ?.whereType<Map<String, dynamic>>()
                .map(MidiDevice.fromJson)
                .toList() ??
            <MidiDevice>[],
        users: (json['users'] as List<dynamic>?)
                ?.whereType<Map<String, dynamic>>()
                .map(BandUser.fromJson)
                .toList() ??
            <BandUser>[],
        singers: (json['singers'] as List<dynamic>?)
                ?.whereType<Map<String, dynamic>>()
                .map(NamedColorOption.fromJson)
                .toList() ??
            <NamedColorOption>[],
        guitars: (json['guitars'] as List<dynamic>?)
                ?.whereType<Map<String, dynamic>>()
                .map(NamedColorOption.fromJson)
                .toList() ??
            <NamedColorOption>[],
        keysOptions: (json['keysOptions'] as List<dynamic>?)
                ?.whereType<Map<String, dynamic>>()
                .map(NamedColorOption.fromJson)
                .toList() ??
            <NamedColorOption>[],
        genres: (json['genres'] as List<dynamic>?)
                ?.whereType<Map<String, dynamic>>()
                .map(NamedColorOption.fromJson)
                .toList() ??
            <NamedColorOption>[],
      );
}

class LanSetlistPushResult {
  const LanSetlistPushResult({
    required this.offerId,
    required this.httpPort,
    required this.token,
    required this.setlistId,
    required this.setlistName,
    required this.songCount,
    required this.documentCount,
    required this.expiresAt,
  });

  final String offerId;
  final int httpPort;
  final String token;
  final String setlistId;
  final String setlistName;
  final int songCount;
  final int documentCount;
  final DateTime expiresAt;
}

class LanSetlistReceiveReport {
  const LanSetlistReceiveReport({
    required this.setlistId,
    required this.setlistName,
    required this.mergeResult,
    required this.downloadedAssets,
    required this.failedAssets,
  });

  final String setlistId;
  final String setlistName;
  final SyncMergeResult mergeResult;
  final int downloadedAssets;
  final int failedAssets;
}

/// Hosts a temporary token-protected HTTP server on the Master device to push
/// a complete Setlist (songs, metadata, MIDI presets, and binary assets) over
/// offline stage Wi-Fi to Slaves without touching personal user notes/lyrics.
class LanSetlistSyncService {
  final _uuid = const Uuid();

  HttpServer? _server;
  Timer? _ttlTimer;
  String _activeToken = '';
  String _bundleJson = '';
  final Map<String, File> _hostedAssets = <String, File>{};

  bool get isHosting => _server != null;

  LanSetlistBundle buildBundle({
    required StageBookRepository repository,
    required Setlist setlist,
  }) {
    final songs = <Song>[];
    final seenSongs = <String>{};
    final docIds = <String>{};
    final presetIds = <String>{};

    for (final entry in setlist.entries) {
      if (entry.entryType != SetlistEntryType.song) continue;
      final sId = entry.songId;
      if (sId == null || sId.isEmpty || !seenSongs.add(sId)) continue;
      final song = repository.db.songs[sId];
      if (song == null) continue;
      songs.add(song);
      docIds.addAll(song.documentIds);
      presetIds.addAll(song.midiPresetIds);
    }

    final documents = <DocumentAsset>[];
    for (final docId in docIds) {
      final doc = repository.db.documents[docId];
      if (doc != null) documents.add(doc);
    }

    final presets = <MidiPreset>[];
    final deviceIds = <String>{};
    for (final presetId in presetIds) {
      final preset = repository.db.midiPresets[presetId];
      if (preset != null) {
        presets.add(preset);
        if (preset.deviceId.isNotEmpty) deviceIds.add(preset.deviceId);
        for (final step in preset.steps) {
          if (step.deviceId.isNotEmpty) deviceIds.add(step.deviceId);
        }
      }
    }

    final devices = <MidiDevice>[];
    for (final dId in deviceIds) {
      final dev = repository.db.midiDevices[dId];
      if (dev != null) devices.add(dev);
    }

    return LanSetlistBundle(
      setlist: setlist,
      songs: songs,
      documents: documents,
      midiPresets: presets,
      midiDevices: devices,
      users: repository.db.users,
      singers: repository.db.singers,
      guitars: repository.db.guitars,
      keysOptions: repository.db.keysOptions,
      genres: repository.db.genres,
    );
  }

  Future<LanSetlistPushResult> startHostingSetlist({
    required StageBookRepository repository,
    required Setlist setlist,
    Duration ttl = const Duration(seconds: 90),
    InternetAddress? bindAddress,
  }) async {
    await stopHosting();

    final bundle = buildBundle(repository: repository, setlist: setlist);
    _bundleJson = jsonEncode(bundle.toJson());
    _activeToken = _uuid.v4().replaceAll('-', '');
    _hostedAssets.clear();

    for (final doc in bundle.documents) {
      final sha = doc.sha256.trim().toLowerCase();
      if (sha.isEmpty) continue;
      final file = repository.resolveAssetFile(doc) ??
          repository.findAssetFileBySha256(sha, formatHint: doc.format);
      if (file != null) {
        _hostedAssets[sha] = file;
      }
    }

    final server = await HttpServer.bind(
      bindAddress ?? InternetAddress.anyIPv4,
      0,
    );
    _server = server;
    server.listen(
      _handleRequest,
      onError: (Object error) {
        debugPrint('LanSetlistSyncService: server error: $error');
      },
      cancelOnError: false,
    );

    final expiresAt = DateTime.now().add(ttl);
    _ttlTimer = Timer(ttl, () {
      stopHosting();
    });

    return LanSetlistPushResult(
      offerId: _uuid.v4(),
      httpPort: server.port,
      token: _activeToken,
      setlistId: setlist.id,
      setlistName: setlist.name,
      songCount: bundle.songs.length,
      documentCount: bundle.documents.length,
      expiresAt: expiresAt,
    );
  }

  Future<void> _handleRequest(HttpRequest request) async {
    try {
      final token = request.uri.queryParameters['token'] ?? '';
      if (_activeToken.isEmpty || token != _activeToken) {
        request.response
          ..statusCode = HttpStatus.forbidden
          ..write('Forbidden')
          ..close();
        return;
      }

      final path = request.uri.path;
      if (request.method == 'GET' && path == '/stagebook/lan-setlist') {
        final bytes = utf8.encode(_bundleJson);
        request.response
          ..statusCode = HttpStatus.ok
          ..headers.contentType = ContentType.json
          ..headers.contentLength = bytes.length
          ..add(bytes);
        await request.response.close();
        return;
      }

      const assetPrefix = '/stagebook/lan-asset/';
      if (request.method == 'GET' && path.startsWith(assetPrefix)) {
        final sha = path.substring(assetPrefix.length).trim().toLowerCase();
        final file = _hostedAssets[sha];
        if (file == null || !await file.exists()) {
          request.response
            ..statusCode = HttpStatus.notFound
            ..write('Asset not found')
            ..close();
          return;
        }
        final bytes = await file.readAsBytes();
        request.response
          ..statusCode = HttpStatus.ok
          ..headers.contentType = ContentType.binary
          ..headers.contentLength = bytes.length
          ..add(bytes);
        await request.response.close();
        return;
      }

      request.response
        ..statusCode = HttpStatus.notFound
        ..write('Not found')
        ..close();
    } catch (e) {
      try {
        request.response
          ..statusCode = HttpStatus.internalServerError
          ..write('Error: $e')
          ..close();
      } catch (_) {}
    }
  }

  Future<LanSetlistReceiveReport> fetchAndMergeOffer({
    required StageBookRepository repository,
    required String host,
    required int port,
    required String token,
    http.Client? client,
    Duration timeout = const Duration(seconds: 12),
  }) async {
    final httpClient = client ?? http.Client();
    final ownsClient = client == null;
    try {
      final bundleUri = Uri.http(
        '$host:$port',
        '/stagebook/lan-setlist',
        {'token': token},
      );
      final resp = await httpClient.get(bundleUri).timeout(timeout);
      if (resp.statusCode != 200) {
        throw HttpException(
          'LAN-Setlist-Abruf fehlgeschlagen (HTTP ${resp.statusCode})',
          uri: bundleUri,
        );
      }

      final decoded =
          jsonDecode(utf8.decode(resp.bodyBytes)) as Map<String, dynamic>;
      final bundle = LanSetlistBundle.fromJson(decoded);

      // Merge shared entities only — personal UserSongSettings stay untouched!
      final mergeResult = await repository.mergeRemoteEntities(
        songs: bundle.songs,
        setlists: [bundle.setlist],
        documents: bundle.documents,
        midiPresets: bundle.midiPresets,
        midiDevices: bundle.midiDevices,
        users: bundle.users,
        singers: bundle.singers,
        guitars: bundle.guitars,
        keysOptions: bundle.keysOptions,
        genres: bundle.genres,
        lastSyncedAt: null,
        notify: false,
      );

      final docsBySha = <String, List<DocumentAsset>>{};
      for (final doc in bundle.documents) {
        final sha = doc.sha256.trim().toLowerCase();
        if (sha.isEmpty) continue;
        docsBySha.putIfAbsent(sha, () => <DocumentAsset>[]).add(doc);
      }

      var downloadedAssets = 0;
      var failedAssets = 0;
      var updatedDocPaths = false;

      for (final sha in mergeResult.missingAssetSha256s) {
        final matchingDocs = docsBySha[sha] ?? const <DocumentAsset>[];
        if (matchingDocs.isEmpty) continue;
        final formatHint = matchingDocs.first.format;
        try {
          final assetUri = Uri.http(
            '$host:$port',
            '/stagebook/lan-asset/$sha',
            {'token': token},
          );
          final assetResp = await httpClient.get(assetUri).timeout(timeout);
          if (assetResp.statusCode != 200) {
            failedAssets++;
            continue;
          }
          final bytes = assetResp.bodyBytes;
          final actualSha = sha256.convert(bytes).toString().toLowerCase();
          if (actualSha != sha) {
            failedAssets++;
            debugPrint(
              'LanSetlistSyncService: SHA-256 mismatch for $sha (got $actualSha)',
            );
            continue;
          }
          final stored = await repository.storeAssetBytes(bytes, formatHint);
          for (final d in matchingDocs) {
            final repoDoc = repository.db.documents[d.id];
            if (repoDoc != null) {
              repoDoc.localRelPath = stored.relPath;
              repoDoc.byteSize = stored.byteSize;
              updatedDocPaths = true;
            }
          }
          downloadedAssets++;
        } catch (e) {
          failedAssets++;
          debugPrint('LanSetlistSyncService: asset download failed ($sha): $e');
        }
      }

      if (updatedDocPaths) {
        await repository.save();
      }
      repository.notifyChanged();

      return LanSetlistReceiveReport(
        setlistId: bundle.setlist.id,
        setlistName: bundle.setlist.name,
        mergeResult: mergeResult,
        downloadedAssets: downloadedAssets,
        failedAssets: failedAssets,
      );
    } finally {
      if (ownsClient) {
        httpClient.close();
      }
    }
  }

  Future<void> stopHosting() async {
    _ttlTimer?.cancel();
    _ttlTimer = null;
    _activeToken = '';
    _bundleJson = '';
    _hostedAssets.clear();
    final srv = _server;
    _server = null;
    if (srv != null) {
      await srv.close(force: true);
    }
  }

  void dispose() {
    stopHosting();
  }
}
