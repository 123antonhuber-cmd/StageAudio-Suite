import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:crypto/crypto.dart';
import 'package:flutter/foundation.dart';
import 'package:http/http.dart' as http;
import 'package:path/path.dart' as p;

import '../data/stagebook_repository.dart';
import '../models/stagebook_models.dart';

class SyncRecord {
  const SyncRecord({
    required this.workspaceId,
    required this.entityType,
    required this.entityId,
    required this.payload,
    required this.updatedAt,
    this.updatedBy = '',
    this.deletedAt,
  });

  final String workspaceId;
  final String entityType;
  final String entityId;
  final Map<String, dynamic> payload;
  final DateTime updatedAt;
  final String updatedBy;
  final DateTime? deletedAt;

  Map<String, dynamic> toRow() => {
        'workspace_id': workspaceId,
        'entity_type': entityType,
        'entity_id': entityId,
        'payload': payload,
        'updated_at': updatedAt.toUtc().toIso8601String(),
        'updated_by': updatedBy,
        'deleted_at': deletedAt?.toUtc().toIso8601String(),
      };

  factory SyncRecord.fromRow(Map<String, dynamic> row) => SyncRecord(
        workspaceId: row['workspace_id']?.toString() ?? '',
        entityType: row['entity_type']?.toString() ?? '',
        entityId: row['entity_id']?.toString() ?? '',
        payload: row['payload'] is Map<String, dynamic>
            ? Map<String, dynamic>.from(row['payload'] as Map<String, dynamic>)
            : <String, dynamic>{},
        updatedAt:
            DateTime.tryParse(row['updated_at']?.toString() ?? '')?.toUtc() ??
                DateTime.fromMillisecondsSinceEpoch(0, isUtc: true),
        updatedBy: row['updated_by']?.toString() ?? '',
        deletedAt: row['deleted_at'] is String
            ? DateTime.tryParse(row['deleted_at'] as String)?.toUtc()
            : null,
      );
}

class SyncAuthSession {
  const SyncAuthSession({
    required this.accessToken,
    required this.refreshToken,
    required this.email,
    required this.userId,
    required this.expiresAt,
  });

  final String accessToken;
  final String refreshToken;
  final String email;
  final String userId;
  final DateTime expiresAt;

  bool get isExpiredOrNearExpiry =>
      DateTime.now().toUtc().isAfter(expiresAt.subtract(const Duration(seconds: 60)));

  Map<String, dynamic> toJson() => {
        'accessToken': accessToken,
        'refreshToken': refreshToken,
        'email': email,
        'userId': userId,
        'expiresAt': expiresAt.toUtc().toIso8601String(),
      };

  factory SyncAuthSession.fromJson(Map<String, dynamic> json) => SyncAuthSession(
        accessToken: json['accessToken']?.toString() ?? '',
        refreshToken: json['refreshToken']?.toString() ?? '',
        email: json['email']?.toString() ?? '',
        userId: json['userId']?.toString() ?? '',
        expiresAt:
            DateTime.tryParse(json['expiresAt']?.toString() ?? '')?.toUtc() ??
                DateTime.fromMillisecondsSinceEpoch(0, isUtc: true),
      );
}

class SyncProgress {
  const SyncProgress({
    required this.phase,
    this.detail = '',
    this.fraction,
    this.current = 0,
    this.total = 0,
  });

  final String phase;
  final String detail;
  final double? fraction;
  final int current;
  final int total;
}

class SyncLogEntry {
  const SyncLogEntry({
    required this.id,
    required this.timestamp,
    required this.source,
    required this.success,
    required this.summary,
    this.details = const <String>[],
    this.pulledRecords = 0,
    this.pushedRecords = 0,
    this.uploadedAssets = 0,
    this.downloadedAssets = 0,
    this.conflictsCreated = 0,
  });

  final String id;
  final DateTime timestamp;
  final String source; // 'cloud' or 'lan'
  final bool success;
  final String summary;
  final List<String> details;
  final int pulledRecords;
  final int pushedRecords;
  final int uploadedAssets;
  final int downloadedAssets;
  final int conflictsCreated;

  Map<String, dynamic> toJson() => {
        'id': id,
        'timestamp': timestamp.toUtc().toIso8601String(),
        'source': source,
        'success': success,
        'summary': summary,
        'details': details,
        'pulledRecords': pulledRecords,
        'pushedRecords': pushedRecords,
        'uploadedAssets': uploadedAssets,
        'downloadedAssets': downloadedAssets,
        'conflictsCreated': conflictsCreated,
      };

  factory SyncLogEntry.fromJson(Map<String, dynamic> json) => SyncLogEntry(
        id: json['id']?.toString() ?? '',
        timestamp:
            DateTime.tryParse(json['timestamp']?.toString() ?? '')?.toUtc() ??
                DateTime.fromMillisecondsSinceEpoch(0, isUtc: true),
        source: json['source']?.toString() ?? 'cloud',
        success: json['success'] as bool? ?? true,
        summary: json['summary']?.toString() ?? '',
        details: (json['details'] as List<dynamic>?)
                ?.map((e) => e.toString())
                .toList() ??
            const <String>[],
        pulledRecords: (json['pulledRecords'] as num?)?.toInt() ?? 0,
        pushedRecords: (json['pushedRecords'] as num?)?.toInt() ?? 0,
        uploadedAssets: (json['uploadedAssets'] as num?)?.toInt() ?? 0,
        downloadedAssets: (json['downloadedAssets'] as num?)?.toInt() ?? 0,
        conflictsCreated: (json['conflictsCreated'] as num?)?.toInt() ?? 0,
      );
}

class CloudSyncReport {
  const CloudSyncReport({
    required this.success,
    required this.message,
    this.pulledRecords = 0,
    this.pushedRecords = 0,
    this.uploadedAssets = 0,
    this.downloadedAssets = 0,
    this.conflictsCreated = 0,
    this.syncedAt,
  });

  final bool success;
  final String message;
  final int pulledRecords;
  final int pushedRecords;
  final int uploadedAssets;
  final int downloadedAssets;
  final int conflictsCreated;
  final DateTime? syncedAt;
}

abstract class SyncBackend {
  Future<SyncAuthSession> signIn({
    required String email,
    required String password,
  });

  Future<SyncAuthSession> refreshSession(SyncAuthSession current);

  Future<void> testConnection({
    required SyncAuthSession session,
    required String workspaceId,
  });

  Future<List<SyncRecord>> pullRecords({
    required SyncAuthSession session,
    required String workspaceId,
    DateTime? since,
  });

  Future<void> pushRecords({
    required SyncAuthSession session,
    required List<SyncRecord> records,
  });

  Future<bool> assetExists({
    required SyncAuthSession session,
    required String workspaceId,
    required String storageFileName,
  });

  Future<void> uploadAsset({
    required SyncAuthSession session,
    required String workspaceId,
    required String storageFileName,
    required Uint8List bytes,
  });

  Future<Uint8List?> downloadAsset({
    required SyncAuthSession session,
    required String workspaceId,
    required String storageFileName,
  });
}

/// Pure-Dart Supabase REST/Auth/Storage backend (EU Frankfurt compatible)
/// requiring zero extra pub dependencies.
class SupabaseSyncBackend implements SyncBackend {
  SupabaseSyncBackend({
    required String supabaseUrl,
    required String anonKey,
    http.Client? client,
  })  : _baseUrl = supabaseUrl.trim().replaceAll(RegExp(r'/+$'), ''),
        _anonKey = anonKey.trim(),
        _client = client ?? http.Client(),
        _ownsClient = client == null;

  static const String recordsTable = 'stagebook_records';
  static const String assetsBucket = 'stagebook-assets';

  final String _baseUrl;
  final String _anonKey;
  final http.Client _client;
  final bool _ownsClient;

  Map<String, String> _headers({
    String? bearerToken,
    Map<String, String>? extra,
  }) {
    return {
      'apikey': _anonKey,
      if (bearerToken != null && bearerToken.isNotEmpty)
        'Authorization': 'Bearer $bearerToken',
      ...?extra,
    };
  }

  SyncAuthSession _parseAuthResponse(http.Response resp, String fallbackEmail) {
    final decoded = jsonDecode(utf8.decode(resp.bodyBytes));
    if (resp.statusCode < 200 || resp.statusCode >= 300) {
      final msg = decoded is Map
          ? (decoded['error_description'] ??
                  decoded['msg'] ??
                  decoded['error'] ??
                  resp.body)
              .toString()
          : resp.body;
      throw HttpException('Supabase-Anmeldung fehlgeschlagen: $msg');
    }
    final map = decoded as Map<String, dynamic>;
    final expiresIn = (map['expires_in'] as num?)?.toInt() ?? 3600;
    final userMap = map['user'] is Map<String, dynamic>
        ? map['user'] as Map<String, dynamic>
        : const <String, dynamic>{};
    return SyncAuthSession(
      accessToken: map['access_token']?.toString() ?? '',
      refreshToken: map['refresh_token']?.toString() ?? '',
      email: userMap['email']?.toString() ?? fallbackEmail,
      userId: userMap['id']?.toString() ?? '',
      expiresAt: DateTime.now().toUtc().add(Duration(seconds: expiresIn)),
    );
  }

  @override
  Future<SyncAuthSession> signIn({
    required String email,
    required String password,
  }) async {
    final uri = Uri.parse('$_baseUrl/auth/v1/token?grant_type=password');
    final resp = await _client
        .post(
          uri,
          headers: _headers(extra: {'Content-Type': 'application/json'}),
          body: jsonEncode({
            'email': email.trim(),
            'password': password,
          }),
        )
        .timeout(const Duration(seconds: 15));
    return _parseAuthResponse(resp, email.trim());
  }

  @override
  Future<SyncAuthSession> refreshSession(SyncAuthSession current) async {
    final uri = Uri.parse('$_baseUrl/auth/v1/token?grant_type=refresh_token');
    final resp = await _client
        .post(
          uri,
          headers: _headers(extra: {'Content-Type': 'application/json'}),
          body: jsonEncode({'refresh_token': current.refreshToken}),
        )
        .timeout(const Duration(seconds: 15));
    return _parseAuthResponse(resp, current.email);
  }

  @override
  Future<void> testConnection({
    required SyncAuthSession session,
    required String workspaceId,
  }) async {
    final uri = Uri.parse('$_baseUrl/rest/v1/$recordsTable').replace(
      queryParameters: {
        'workspace_id': 'eq.$workspaceId',
        'select': 'entity_id',
        'limit': '1',
      },
    );
    final resp = await _client
        .get(uri, headers: _headers(bearerToken: session.accessToken))
        .timeout(const Duration(seconds: 12));
    if (resp.statusCode < 200 || resp.statusCode >= 300) {
      throw HttpException(
        'Verbindungstest fehlgeschlagen (HTTP ${resp.statusCode}): ${resp.body}',
      );
    }
  }

  @override
  Future<List<SyncRecord>> pullRecords({
    required SyncAuthSession session,
    required String workspaceId,
    DateTime? since,
  }) async {
    const pageSize = 1000;
    var offset = 0;
    final all = <SyncRecord>[];

    while (true) {
      final params = <String, String>{
        'workspace_id': 'eq.$workspaceId',
        'select':
            'workspace_id,entity_type,entity_id,payload,updated_at,updated_by,deleted_at',
        'order': 'updated_at.asc',
      };
      if (since != null) {
        params['updated_at'] = 'gt.${since.toUtc().toIso8601String()}';
      }
      final uri = Uri.parse('$_baseUrl/rest/v1/$recordsTable')
          .replace(queryParameters: params);
      final resp = await _client
          .get(
            uri,
            headers: _headers(
              bearerToken: session.accessToken,
              extra: {
                'Range': '$offset-${offset + pageSize - 1}',
              },
            ),
          )
          .timeout(const Duration(seconds: 25));
      if (resp.statusCode < 200 || resp.statusCode >= 300) {
        throw HttpException(
          'Cloud-Pull fehlgeschlagen (HTTP ${resp.statusCode}): ${resp.body}',
        );
      }
      final decoded = jsonDecode(utf8.decode(resp.bodyBytes));
      if (decoded is! List) break;
      final page = decoded
          .whereType<Map<String, dynamic>>()
          .map(SyncRecord.fromRow)
          .toList();
      all.addAll(page);
      if (page.length < pageSize) break;
      offset += pageSize;
    }

    return all;
  }

  @override
  Future<void> pushRecords({
    required SyncAuthSession session,
    required List<SyncRecord> records,
  }) async {
    if (records.isEmpty) return;
    const chunkSize = 150;
    final uri = Uri.parse('$_baseUrl/rest/v1/$recordsTable').replace(
      queryParameters: {
        'on_conflict': 'workspace_id,entity_type,entity_id',
      },
    );

    for (var i = 0; i < records.length; i += chunkSize) {
      final chunk = records.sublist(
        i,
        (i + chunkSize).clamp(0, records.length),
      );
      final resp = await _client
          .post(
            uri,
            headers: _headers(
              bearerToken: session.accessToken,
              extra: {
                'Content-Type': 'application/json',
                'Prefer': 'resolution=merge-duplicates,return=minimal',
              },
            ),
            body: jsonEncode(chunk.map((r) => r.toRow()).toList()),
          )
          .timeout(const Duration(seconds: 25));
      if (resp.statusCode < 200 || resp.statusCode >= 300) {
        throw HttpException(
          'Cloud-Push fehlgeschlagen (HTTP ${resp.statusCode}): ${resp.body}',
        );
      }
    }
  }

  Uri _assetUri(String workspaceId, String storageFileName) {
    final safeWs = Uri.encodeComponent(workspaceId.trim());
    final safeFile = Uri.encodeComponent(storageFileName.trim());
    return Uri.parse(
      '$_baseUrl/storage/v1/object/$assetsBucket/$safeWs/$safeFile',
    );
  }

  @override
  Future<bool> assetExists({
    required SyncAuthSession session,
    required String workspaceId,
    required String storageFileName,
  }) async {
    final resp = await _client
        .head(
          _assetUri(workspaceId, storageFileName),
          headers: _headers(bearerToken: session.accessToken),
        )
        .timeout(const Duration(seconds: 12));
    return resp.statusCode == 200;
  }

  @override
  Future<void> uploadAsset({
    required SyncAuthSession session,
    required String workspaceId,
    required String storageFileName,
    required Uint8List bytes,
  }) async {
    final resp = await _client
        .post(
          _assetUri(workspaceId, storageFileName),
          headers: _headers(
            bearerToken: session.accessToken,
            extra: {
              'Content-Type': 'application/octet-stream',
              'x-upsert': 'true',
            },
          ),
          body: bytes,
        )
        .timeout(const Duration(seconds: 60));
    if (resp.statusCode < 200 || resp.statusCode >= 300) {
      throw HttpException(
        'Asset-Upload fehlgeschlagen (HTTP ${resp.statusCode}): ${resp.body}',
      );
    }
  }

  @override
  Future<Uint8List?> downloadAsset({
    required SyncAuthSession session,
    required String workspaceId,
    required String storageFileName,
  }) async {
    final resp = await _client
        .get(
          _assetUri(workspaceId, storageFileName),
          headers: _headers(bearerToken: session.accessToken),
        )
        .timeout(const Duration(seconds: 60));
    if (resp.statusCode == 404 || resp.statusCode == 400) return null;
    if (resp.statusCode < 200 || resp.statusCode >= 300) {
      throw HttpException(
        'Asset-Download fehlgeschlagen (HTTP ${resp.statusCode}): ${resp.body}',
      );
    }
    return resp.bodyBytes;
  }

  void dispose() {
    if (_ownsClient) {
      _client.close();
    }
  }
}

/// Offline-first delta sync engine for StageBook.
/// Pulls remote records, merges with ConflictCopy safety, syncs SHA-256
/// deduplicated assets, and pushes local changes.
class CloudSyncService extends ChangeNotifier {
  CloudSyncService({
    required this.repository,
    SyncBackend? overrideBackend,
  }) : _overrideBackend = overrideBackend;

  final StageBookRepository repository;
  final SyncBackend? _overrideBackend;

  static const int maxHistoryEntries = 50;
  static const int maxDetailLines = 200;

  SyncBackend? _backend;
  SyncAuthSession? _session;
  bool _syncing = false;
  SyncProgress? _progress;
  String? _statusMessage;
  bool _statusOk = true;
  final Set<String> _knownRemoteAssets = <String>{};
  List<SyncLogEntry> _history = <SyncLogEntry>[];

  bool get isSyncing => _syncing;
  SyncProgress? get progress => _progress;
  List<SyncLogEntry> get history => List<SyncLogEntry>.unmodifiable(_history);
  bool get isSignedIn => _session != null && _session!.accessToken.isNotEmpty;
  bool get isConfigured =>
      _overrideBackend != null || repository.db.settings.cloudSync.isConfigured;
  SyncAuthSession? get session => _session;
  String? get statusMessage => _statusMessage;
  bool get statusOk => _statusOk;
  DateTime? get lastSyncedAt => repository.db.settings.cloudSync.lastSyncedAt;

  File get _sessionFile =>
      File(p.join(repository.rootDir.path, 'cloud_sync_session.json'));

  File get _logFile =>
      File(p.join(repository.rootDir.path, 'cloud_sync_log.json'));

  Future<void> initialize() async {
    configureFromSettings();
    await _loadSession();
    await _loadHistory();
    notifyListeners();
  }

  void _setProgress(SyncProgress? value) {
    _progress = value;
    notifyListeners();
  }

  Future<void> _loadHistory() async {
    try {
      if (!repository.isInitialized) return;
      final file = _logFile;
      if (await file.exists()) {
        final raw = await file.readAsString(encoding: utf8);
        final decoded = jsonDecode(raw);
        if (decoded is List) {
          _history = decoded
              .whereType<Map<String, dynamic>>()
              .map(SyncLogEntry.fromJson)
              .toList();
          if (_history.length > maxHistoryEntries) {
            _history = _history.sublist(0, maxHistoryEntries);
          }
        }
      }
    } catch (_) {
      _history = <SyncLogEntry>[];
    }
  }

  Future<void> _saveHistory() async {
    try {
      if (!repository.isInitialized) return;
      await _logFile.writeAsString(
        jsonEncode(_history.map((e) => e.toJson()).toList()),
        encoding: utf8,
        flush: true,
      );
    } catch (_) {}
  }

  List<String> _capDetails(List<String> lines) {
    if (lines.length <= maxDetailLines) return lines;
    final remaining = lines.length - (maxDetailLines - 1);
    return [
      ...lines.sublist(0, maxDetailLines - 1),
      '… und $remaining weitere Einträge',
    ];
  }

  Future<void> _appendLogEntry(SyncLogEntry entry) async {
    final capped = SyncLogEntry(
      id: entry.id,
      timestamp: entry.timestamp,
      source: entry.source,
      success: entry.success,
      summary: entry.summary,
      details: _capDetails(entry.details),
      pulledRecords: entry.pulledRecords,
      pushedRecords: entry.pushedRecords,
      uploadedAssets: entry.uploadedAssets,
      downloadedAssets: entry.downloadedAssets,
      conflictsCreated: entry.conflictsCreated,
    );
    _history = [capped, ..._history];
    if (_history.length > maxHistoryEntries) {
      _history = _history.sublist(0, maxHistoryEntries);
    }
    await _saveHistory();
  }

  Future<void> recordLanSyncEvent({
    required String summary,
    required List<String> details,
    bool success = true,
    int downloadedAssets = 0,
  }) async {
    final now = DateTime.now().toUtc();
    await _appendLogEntry(SyncLogEntry(
      id: 'lan_${now.microsecondsSinceEpoch}',
      timestamp: now,
      source: 'lan',
      success: success,
      summary: summary,
      details: details,
      downloadedAssets: downloadedAssets,
    ));
    notifyListeners();
  }

  Future<void> clearHistory() async {
    _history = <SyncLogEntry>[];
    try {
      if (repository.isInitialized && await _logFile.exists()) {
        await _logFile.delete();
      }
    } catch (_) {}
    notifyListeners();
  }

  void configureFromSettings() {
    if (_overrideBackend != null) {
      _backend = _overrideBackend;
      return;
    }
    final cfg = repository.db.settings.cloudSync;
    if (_backend is SupabaseSyncBackend) {
      (_backend as SupabaseSyncBackend).dispose();
    }
    if (cfg.isConfigured) {
      _backend = SupabaseSyncBackend(
        supabaseUrl: cfg.supabaseUrl,
        anonKey: cfg.supabaseAnonKey,
      );
    } else {
      _backend = null;
    }
    notifyListeners();
  }

  Future<void> _loadSession() async {
    try {
      if (!repository.isInitialized) return;
      final file = _sessionFile;
      if (await file.exists()) {
        final raw = await file.readAsString(encoding: utf8);
        final decoded = jsonDecode(raw) as Map<String, dynamic>;
        _session = SyncAuthSession.fromJson(decoded);
      }
    } catch (_) {
      _session = null;
    }
  }

  Future<void> _saveSession(SyncAuthSession session) async {
    _session = session;
    if (!repository.isInitialized) return;
    await _sessionFile.writeAsString(
      jsonEncode(session.toJson()),
      encoding: utf8,
      flush: true,
    );
  }

  Future<void> _ensureValidSession() async {
    final backend = _backend;
    if (backend == null) {
      throw StateError('Cloud-Sync ist noch nicht konfiguriert.');
    }
    final current = _session;
    if (current == null || current.accessToken.isEmpty) {
      throw StateError('Nicht angemeldet. Bitte zuerst einloggen.');
    }
    if (current.isExpiredOrNearExpiry && current.refreshToken.isNotEmpty) {
      final refreshed = await backend.refreshSession(current);
      await _saveSession(refreshed);
    }
  }

  Future<SyncAuthSession> signIn({
    required String email,
    required String password,
  }) async {
    configureFromSettings();
    final backend = _backend;
    if (backend == null) {
      throw StateError('Bitte zuerst Supabase-URL, Anon-Key und Workspace eintragen.');
    }
    final session = await backend.signIn(email: email, password: password);
    await _saveSession(session);
    repository.db.settings.cloudSync.userEmail = session.email;
    await repository.save();
    _statusMessage = 'Angemeldet als ${session.email}';
    _statusOk = true;
    notifyListeners();
    return session;
  }

  Future<void> signOut() async {
    _session = null;
    _knownRemoteAssets.clear();
    try {
      if (repository.isInitialized && await _sessionFile.exists()) {
        await _sessionFile.delete();
      }
    } catch (_) {}
    _statusMessage = 'Abgemeldet.';
    _statusOk = true;
    notifyListeners();
  }

  Future<String> testConnection() async {
    configureFromSettings();
    await _ensureValidSession();
    final ws = repository.db.settings.cloudSync.workspaceId.trim();
    await _backend!.testConnection(session: _session!, workspaceId: ws);
    _statusMessage = 'Verbindung zu Supabase steht (Workspace: $ws).';
    _statusOk = true;
    notifyListeners();
    return _statusMessage!;
  }

  String _storageNameForDoc(String sha256Hex, String format) {
    final cleanSha = sha256Hex.trim().toLowerCase();
    final cleanExt = format.trim().toLowerCase().replaceAll('.', '');
    return cleanExt.isNotEmpty ? '$cleanSha.$cleanExt' : cleanSha;
  }

  List<SyncRecord> _collectLocalRecordsToPush({
    required String workspaceId,
    DateTime? since,
    bool pushAll = false,
  }) {
    final records = <SyncRecord>[];
    final now = DateTime.now().toUtc();
    final byUser = repository.activeUser.displayName;
    final includeAllTimestamped = pushAll || since == null;

    // Songs
    for (final song in repository.db.songs.values) {
      if (includeAllTimestamped || song.updatedAt.isAfter(since)) {
        records.add(SyncRecord(
          workspaceId: workspaceId,
          entityType: 'song',
          entityId: song.id,
          payload: song.toJson(),
          updatedAt: song.updatedAt,
          updatedBy: song.updatedBy,
          deletedAt: song.deletedAt,
        ));
      }
    }

    // Setlists
    for (final sl in repository.db.setlists) {
      if (includeAllTimestamped || sl.updatedAt.isAfter(since)) {
        records.add(SyncRecord(
          workspaceId: workspaceId,
          entityType: 'setlist',
          entityId: sl.id,
          payload: sl.toJson(),
          updatedAt: sl.updatedAt,
          updatedBy: sl.updatedBy,
          deletedAt: sl.deletedAt,
        ));
      }
    }

    // UserSongSettings
    for (final uss in repository.db.userSongSettings.values) {
      if (includeAllTimestamped || uss.updatedAt.isAfter(since)) {
        records.add(SyncRecord(
          workspaceId: workspaceId,
          entityType: 'userSongSettings',
          entityId: uss.compositeKey,
          payload: uss.toJson(),
          updatedAt: uss.updatedAt,
          updatedBy: uss.userId,
        ));
      }
    }

    // Documents, MIDI devices & presets (no local updatedAt -> sync metadata)
    for (final doc in repository.db.documents.values) {
      final json = doc.toJson()..['localRelPath'] = '';
      records.add(SyncRecord(
        workspaceId: workspaceId,
        entityType: 'document',
        entityId: doc.id,
        payload: json,
        updatedAt: now,
        updatedBy: byUser,
      ));
    }
    for (final dev in repository.db.midiDevices.values) {
      records.add(SyncRecord(
        workspaceId: workspaceId,
        entityType: 'midiDevice',
        entityId: dev.id,
        payload: dev.toJson(),
        updatedAt: now,
        updatedBy: byUser,
      ));
    }
    for (final preset in repository.db.midiPresets.values) {
      records.add(SyncRecord(
        workspaceId: workspaceId,
        entityType: 'midiPreset',
        entityId: preset.id,
        payload: preset.toJson(),
        updatedAt: now,
        updatedBy: byUser,
      ));
    }

    // Master data
    for (final u in repository.db.users) {
      records.add(SyncRecord(
        workspaceId: workspaceId,
        entityType: 'user',
        entityId: u.id,
        payload: u.toJson(),
        updatedAt: now,
        updatedBy: byUser,
      ));
    }
    for (final item in repository.db.singers) {
      records.add(SyncRecord(
        workspaceId: workspaceId,
        entityType: 'singer',
        entityId: item.id,
        payload: item.toJson(),
        updatedAt: now,
        updatedBy: byUser,
      ));
    }
    for (final item in repository.db.guitars) {
      records.add(SyncRecord(
        workspaceId: workspaceId,
        entityType: 'guitar',
        entityId: item.id,
        payload: item.toJson(),
        updatedAt: now,
        updatedBy: byUser,
      ));
    }
    for (final item in repository.db.keysOptions) {
      records.add(SyncRecord(
        workspaceId: workspaceId,
        entityType: 'keysOption',
        entityId: item.id,
        payload: item.toJson(),
        updatedAt: now,
        updatedBy: byUser,
      ));
    }
    for (final item in repository.db.genres) {
      records.add(SyncRecord(
        workspaceId: workspaceId,
        entityType: 'genre',
        entityId: item.id,
        payload: item.toJson(),
        updatedAt: now,
        updatedBy: byUser,
      ));
    }

    return records;
  }

  Future<CloudSyncReport> syncNow({bool pushAll = false}) async {
    if (_syncing) {
      return const CloudSyncReport(
        success: false,
        message: 'Synchronisation läuft bereits.',
      );
    }
    _syncing = true;
    _statusMessage = 'Synchronisiere...';
    _statusOk = true;
    _setProgress(const SyncProgress(
      phase: 'Änderungen aus Cloud abrufen…',
      fraction: 0.05,
    ));

    final details = <String>[];
    var pulledCount = 0;
    var pushedCount = 0;
    var downloadedAssets = 0;
    var uploadedAssets = 0;
    var conflictsCreated = 0;

    try {
      configureFromSettings();
      await _ensureValidSession();
      final backend = _backend!;
      final session = _session!;
      final ws = repository.db.settings.cloudSync.workspaceId.trim();
      final prevLastSynced = repository.db.settings.cloudSync.lastSyncedAt;
      final syncStart = DateTime.now().toUtc();

      // 1. Pull remote records
      final remoteRecords = await backend.pullRecords(
        session: session,
        workspaceId: ws,
        since: prevLastSynced,
      );
      pulledCount = remoteRecords.length;

      _setProgress(SyncProgress(
        phase: 'Daten zusammenführen…',
        detail: '${remoteRecords.length} Einträge aus der Cloud erhalten',
        fraction: 0.15,
      ));

      final songs = <Song>[];
      final setlists = <Setlist>[];
      final documents = <DocumentAsset>[];
      final midiDevices = <MidiDevice>[];
      final midiPresets = <MidiPreset>[];
      final userSongSettings = <UserSongSettings>[];
      final users = <BandUser>[];
      final singers = <NamedColorOption>[];
      final guitars = <NamedColorOption>[];
      final keysOptions = <NamedColorOption>[];
      final genres = <NamedColorOption>[];

      for (final rec in remoteRecords) {
        switch (rec.entityType) {
          case 'song':
            songs.add(Song.fromJson(rec.payload));
          case 'setlist':
            setlists.add(Setlist.fromJson(rec.payload));
          case 'document':
            documents.add(DocumentAsset.fromJson(rec.payload));
          case 'midiDevice':
            midiDevices.add(MidiDevice.fromJson(rec.payload));
          case 'midiPreset':
            midiPresets.add(MidiPreset.fromJson(rec.payload));
          case 'userSongSettings':
            userSongSettings.add(UserSongSettings.fromJson(rec.payload));
          case 'user':
            users.add(BandUser.fromJson(rec.payload));
          case 'singer':
            singers.add(NamedColorOption.fromJson(rec.payload));
          case 'guitar':
            guitars.add(NamedColorOption.fromJson(rec.payload));
          case 'keysOption':
            keysOptions.add(NamedColorOption.fromJson(rec.payload));
          case 'genre':
            genres.add(NamedColorOption.fromJson(rec.payload));
        }
      }

      // 2. Merge into local DB with ConflictCopy safety
      final mergeResult = await repository.mergeRemoteEntities(
        songs: songs,
        setlists: setlists,
        documents: documents,
        midiDevices: midiDevices,
        midiPresets: midiPresets,
        userSongSettings: userSongSettings,
        users: users,
        singers: singers,
        guitars: guitars,
        keysOptions: keysOptions,
        genres: genres,
        lastSyncedAt: prevLastSynced,
      );
      conflictsCreated = mergeResult.conflictsCreated;
      details.addAll(mergeResult.changeDetails);

      // 3. Download missing assets by SHA-256
      if (mergeResult.missingAssetSha256s.isNotEmpty) {
        final docsBySha = <String, List<DocumentAsset>>{};
        for (final doc in repository.db.documents.values) {
          final sha = doc.sha256.trim().toLowerCase();
          if (sha.isEmpty) continue;
          docsBySha.putIfAbsent(sha, () => <DocumentAsset>[]).add(doc);
        }
        var docPathsUpdated = false;
        final totalDl = mergeResult.missingAssetSha256s.length;
        for (var i = 0; i < totalDl; i++) {
          final sha = mergeResult.missingAssetSha256s[i];
          final matchingDocs = docsBySha[sha] ?? const <DocumentAsset>[];
          if (matchingDocs.isEmpty) continue;
          final docName = matchingDocs.first.name.isNotEmpty
              ? matchingDocs.first.name
              : matchingDocs.first.originalFilename;
          final format = matchingDocs.first.format;
          final storageName = _storageNameForDoc(sha, format);

          _setProgress(SyncProgress(
            phase: 'Dateien herunterladen',
            detail: docName,
            fraction: 0.20 + 0.25 * ((i + 1) / totalDl),
            current: i + 1,
            total: totalDl,
          ));

          try {
            final bytes = await backend.downloadAsset(
              session: session,
              workspaceId: ws,
              storageFileName: storageName,
            );
            if (bytes == null) {
              details.add('Hinweis: Datei fehlt in Cloud: "$docName"');
              continue;
            }
            final actualSha = sha256.convert(bytes).toString().toLowerCase();
            if (actualSha != sha) {
              details.add('Warnung: SHA-256-Fehler beim Laden: "$docName"');
              continue;
            }
            final stored = await repository.storeAssetBytes(bytes, format);
            for (final d in matchingDocs) {
              d.localRelPath = stored.relPath;
              d.byteSize = stored.byteSize;
              docPathsUpdated = true;
            }
            _knownRemoteAssets.add(storageName);
            downloadedAssets++;
            details.add('Datei heruntergeladen: "$docName"');
          } catch (e) {
            details.add('Fehler beim Download "$docName": $e');
          }
        }
        if (docPathsUpdated) {
          await repository.save();
        }
      }

      // 4. Push local changes
      final toPush = _collectLocalRecordsToPush(
        workspaceId: ws,
        since: prevLastSynced,
        pushAll: pushAll,
      );
      pushedCount = toPush.length;

      _setProgress(SyncProgress(
        phase: 'Lokale Änderungen senden…',
        detail: '${toPush.length} Einträge',
        fraction: 0.50,
      ));

      if (toPush.isNotEmpty) {
        await backend.pushRecords(session: session, records: toPush);
        final pushedSongs = toPush.where((r) => r.entityType == 'song').toList();
        final pushedSetlists =
            toPush.where((r) => r.entityType == 'setlist').toList();
        final pushedOtherCount =
            toPush.length - pushedSongs.length - pushedSetlists.length;

        if (pushedSongs.length + pushedSetlists.length <= 25) {
          for (final r in pushedSongs) {
            final title = r.payload['title']?.toString() ?? r.entityId;
            details.add('Song gesendet: "$title"');
          }
          for (final r in pushedSetlists) {
            final name = r.payload['name']?.toString() ?? r.entityId;
            details.add('Setlist gesendet: "$name"');
          }
          if (pushedOtherCount > 0) {
            details.add(
              'Weitere Daten gesendet: $pushedOtherCount (Dokumente/MIDI/Notizen/Stammdaten)',
            );
          }
        } else {
          final byType = <String, int>{};
          for (final r in toPush) {
            byType[r.entityType] = (byType[r.entityType] ?? 0) + 1;
          }
          details.add(
            'Gesendet: ${pushedSongs.length} Songs, ${pushedSetlists.length} Setlists, '
            '${byType['document'] ?? 0} Dokumente, '
            '${byType['midiPreset'] ?? 0} MIDI-Presets, '
            '${byType['userSongSettings'] ?? 0} persönliche Einstellungen',
          );
        }
      }

      // 5. Pre-collect unique local upload candidates & upload with SHA-256 deduplication
      final seenUploadNames = <String>{};
      final uploadCandidates = <({
        String storageName,
        String docName,
        File file,
      })>[];
      for (final doc in repository.db.documents.values) {
        final sha = doc.sha256.trim().toLowerCase();
        if (sha.isEmpty) continue;
        final storageName = _storageNameForDoc(sha, doc.format);
        if (!seenUploadNames.add(storageName)) continue;
        if (_knownRemoteAssets.contains(storageName)) continue;
        final file = repository.resolveAssetFile(doc) ??
            repository.findAssetFileBySha256(sha, formatHint: doc.format);
        if (file == null) continue;
        uploadCandidates.add((
          storageName: storageName,
          docName: doc.name.isNotEmpty ? doc.name : doc.originalFilename,
          file: file,
        ));
      }

      final totalUp = uploadCandidates.length;
      for (var i = 0; i < totalUp; i++) {
        final cand = uploadCandidates[i];
        _setProgress(SyncProgress(
          phase: 'Dateien prüfen & hochladen',
          detail: cand.docName,
          fraction: 0.55 + 0.43 * ((i + 1) / totalUp),
          current: i + 1,
          total: totalUp,
        ));
        try {
          final exists = await backend.assetExists(
            session: session,
            workspaceId: ws,
            storageFileName: cand.storageName,
          );
          if (exists) {
            _knownRemoteAssets.add(cand.storageName);
            continue;
          }
          final bytes = await cand.file.readAsBytes();
          await backend.uploadAsset(
            session: session,
            workspaceId: ws,
            storageFileName: cand.storageName,
            bytes: bytes,
          );
          _knownRemoteAssets.add(cand.storageName);
          uploadedAssets++;
          details.add('Datei hochgeladen: "${cand.docName}"');
        } catch (e) {
          details.add('Fehler beim Upload "${cand.docName}": $e');
        }
      }

      // 6. Save sync timestamp & finalize
      _setProgress(const SyncProgress(
        phase: 'Abschließen…',
        fraction: 1.0,
      ));
      final syncedAt = syncStart;
      repository.db.settings.cloudSync.lastSyncedAt = syncedAt;
      await repository.save();

      final msg =
          'Sync OK: $pulledCount geladen, $pushedCount gesendet'
          '${downloadedAssets > 0 ? ', $downloadedAssets Datei(en) geladen' : ''}'
          '${uploadedAssets > 0 ? ', $uploadedAssets Datei(en) hochgeladen' : ''}'
          '${conflictsCreated > 0 ? ', $conflictsCreated Konfliktkopie(n)' : ''}.';
      _statusMessage = msg;
      _statusOk = true;
      await _appendLogEntry(SyncLogEntry(
        id: 'cloud_${syncedAt.microsecondsSinceEpoch}',
        timestamp: syncedAt,
        source: 'cloud',
        success: true,
        summary: msg,
        details: details,
        pulledRecords: pulledCount,
        pushedRecords: pushedCount,
        uploadedAssets: uploadedAssets,
        downloadedAssets: downloadedAssets,
        conflictsCreated: conflictsCreated,
      ));
      _syncing = false;
      _progress = null;
      notifyListeners();

      return CloudSyncReport(
        success: true,
        message: msg,
        pulledRecords: pulledCount,
        pushedRecords: pushedCount,
        uploadedAssets: uploadedAssets,
        downloadedAssets: downloadedAssets,
        conflictsCreated: conflictsCreated,
        syncedAt: syncedAt,
      );
    } catch (e) {
      final msg = 'Cloud-Sync Fehler: $e';
      _statusMessage = msg;
      _statusOk = false;
      final now = DateTime.now().toUtc();
      await _appendLogEntry(SyncLogEntry(
        id: 'cloud_err_${now.microsecondsSinceEpoch}',
        timestamp: now,
        source: 'cloud',
        success: false,
        summary: msg,
        details: details,
        pulledRecords: pulledCount,
        pushedRecords: pushedCount,
        uploadedAssets: uploadedAssets,
        downloadedAssets: downloadedAssets,
        conflictsCreated: conflictsCreated,
      ));
      _syncing = false;
      _progress = null;
      notifyListeners();
      return CloudSyncReport(success: false, message: msg);
    }
  }

  @override
  void dispose() {
    if (_backend is SupabaseSyncBackend) {
      (_backend as SupabaseSyncBackend).dispose();
    }
    super.dispose();
  }
}
