import 'dart:convert';
import 'dart:io';

import 'package:crypto/crypto.dart';
import 'package:flutter/foundation.dart';
import 'package:path/path.dart' as p;
import 'package:path_provider/path_provider.dart';

import '../models/stagebook_models.dart';

class StoredAssetResult {
  const StoredAssetResult({
    required this.sha256Hex,
    required this.relPath,
    required this.byteSize,
    required this.wasDeduplicated,
  });

  final String sha256Hex;
  final String relPath;
  final int byteSize;
  final bool wasDeduplicated;
}

/// Offline-first local repository persisting StageBook data atomically
/// inside the OS application-support directory (never inside the Git repo).
class StageBookRepository extends ChangeNotifier {
  StageBookRepository({Directory? customRootDir}) : _customRootDir = customRootDir;

  final Directory? _customRootDir;
  late Directory _rootDir;
  late Directory _assetsDir;
  late File _dbFile;
  late File _bakFile;

  StageBookDatabase db = StageBookDatabase();
  bool _initialized = false;
  bool get isInitialized => _initialized;
  Directory get rootDir => _rootDir;
  Directory get assetsDir => _assetsDir;

  Future<void> initialize() async {
    if (_customRootDir != null) {
      _rootDir = _customRootDir;
    } else {
      final support = await getApplicationSupportDirectory();
      _rootDir = Directory(p.join(support.path, 'StageBook'));
    }

    _assetsDir = Directory(p.join(_rootDir.path, 'assets'));
    if (!await _rootDir.exists()) {
      await _rootDir.create(recursive: true);
    }
    if (!await _assetsDir.exists()) {
      await _assetsDir.create(recursive: true);
    }

    _dbFile = File(p.join(_rootDir.path, 'stagebook_db.json'));
    _bakFile = File(p.join(_rootDir.path, 'stagebook_db.bak.json'));

    await _loadFromDisk();
    _ensureDefaults();
    _initialized = true;
    notifyListeners();
  }

  Future<void> _loadFromDisk() async {
    for (final candidate in [_dbFile, _bakFile]) {
      if (await candidate.exists()) {
        try {
          final raw = await candidate.readAsString(encoding: utf8);
          final decoded = jsonDecode(raw) as Map<String, dynamic>;
          db = StageBookDatabase.fromJson(decoded);
          return;
        } catch (e) {
          debugPrint('StageBookRepository: Failed to load ${candidate.path}: $e');
        }
      }
    }
    db = StageBookDatabase();
  }

  void _ensureDefaults() {
    if (db.users.isEmpty) {
      db.users = [
        BandUser(id: 'toni', displayName: 'toni'),
        BandUser(id: 'Wolfi', displayName: 'Wolfi'),
        BandUser(
          id: 'Fuegi',
          displayName: 'Fuegi',
          preferredViewMode: ViewMode.reflowText,
          contrastPreset: ContrastPreset.yellowOnBlack,
          defaultFontSizePt: 34.0,
        ),
        BandUser(id: 'Bianca', displayName: 'Bianca'),
        BandUser(id: 'Kessy', displayName: 'Kessy'),
      ];
    }
    if (db.settings.activeUserId.isEmpty ||
        !db.users.any((u) => u.id == db.settings.activeUserId)) {
      db.settings.activeUserId = db.users.first.id;
    }
  }

  Future<void> save() async {
    if (!_initialized) return;
    final tmpFile = File('${_dbFile.path}.tmp');
    final encoded = db.toPrettyJson();
    await tmpFile.writeAsString(encoded, encoding: utf8, flush: true);

    if (await _dbFile.exists()) {
      try {
        await _dbFile.copy(_bakFile.path);
      } catch (_) {}
    }

    if (await _dbFile.exists()) {
      await _dbFile.delete();
    }
    await tmpFile.rename(_dbFile.path);
  }

  Future<void> replaceDatabase(StageBookDatabase newDb) async {
    final prevSettings = db.settings;
    db = newDb;
    // Preserve connection settings if the imported DB didn't override them
    if (db.settings.stagePlayerHost.isEmpty) {
      db.settings.stagePlayerHost = prevSettings.stagePlayerHost;
    }
    db.settings.stagePlayerOscPort = prevSettings.stagePlayerOscPort;
    db.settings.stagePlayerWebPort = prevSettings.stagePlayerWebPort;
    db.settings.lanBroadcastPort = prevSettings.lanBroadcastPort;
    db.settings.deviceName = prevSettings.deviceName;
    _ensureDefaults();
    await save();
    notifyListeners();
  }

  /// Stores a file into the content-addressed `assets/` cache using SHA-256.
  Future<StoredAssetResult> storeAssetFile(File sourceFile, String extension) async {
    final bytes = await sourceFile.readAsBytes();
    final digest = sha256.convert(bytes).toString();
    final cleanExt = extension.toLowerCase().replaceAll('.', '');
    final filename = cleanExt.isNotEmpty ? '$digest.$cleanExt' : digest;
    final relPath = p.posix.join('assets', filename);
    final destFile = File(p.join(_assetsDir.path, filename));

    final existed = await destFile.exists();
    if (!existed) {
      await destFile.writeAsBytes(bytes, flush: true);
    }

    return StoredAssetResult(
      sha256Hex: digest,
      relPath: relPath,
      byteSize: bytes.length,
      wasDeduplicated: existed,
    );
  }

  File? resolveAssetFile(DocumentAsset doc) {
    if (doc.localRelPath.isEmpty) return null;
    final normalized = doc.localRelPath.replaceAll('/', p.separator);
    final file = File(p.join(_rootDir.path, normalized));
    return file.existsSync() ? file : null;
  }

  BandUser get activeUser {
    return db.users.firstWhere(
      (u) => u.id == db.settings.activeUserId,
      orElse: () => db.users.first,
    );
  }

  Future<void> setActiveUser(String userId) async {
    if (!db.users.any((u) => u.id == userId)) return;
    db.settings.activeUserId = userId;
    await save();
    notifyListeners();
  }

  Future<void> setActiveSetlist(String setlistId) async {
    db.settings.activeSetlistId = setlistId;
    await save();
    notifyListeners();
  }

  Future<void> updateSettings(AppSettings settings) async {
    db.settings = settings;
    await save();
    notifyListeners();
  }

  List<Song> get activeSongs {
    final list = db.songs.values.where((s) => !s.isDeleted).toList();
    list.sort((a, b) => a.title.toLowerCase().compareTo(b.title.toLowerCase()));
    return list;
  }

  List<Setlist> get activeSetlists {
    final list = db.setlists.where((s) => !s.isDeleted).toList();
    list.sort((a, b) => a.name.toLowerCase().compareTo(b.name.toLowerCase()));
    return list;
  }

  Song? getSongById(String? songId) {
    if (songId == null || songId.isEmpty) return null;
    return db.songs[songId];
  }

  List<DocumentAsset> documentsForSongAndUser(
    Song song,
    String userId, {
    bool includeAllBandUsers = false,
  }) {
    final result = <DocumentAsset>[];
    for (final docId in song.documentIds) {
      final doc = db.documents[docId];
      if (doc == null || !doc.active) continue;
      if (includeAllBandUsers || doc.appliesToUser(userId)) {
        result.add(doc);
      }
    }
    return result;
  }

  List<MidiPreset> midiPresetsForSongAndUser(Song song, String userId) {
    final result = <MidiPreset>[];
    for (final presetId in song.midiPresetIds) {
      final preset = db.midiPresets[presetId];
      if (preset == null || !preset.active) continue;
      if (preset.appliesToUser(userId)) {
        result.add(preset);
      }
    }
    return result;
  }

  UserSongSettings getUserSongSettings(String userId, String songId) {
    final key = '$userId::$songId';
    return db.userSongSettings[key] ??
        UserSongSettings(
          userId: userId,
          songId: songId,
        );
  }

  Future<void> upsertUserSongSettings(UserSongSettings settings) async {
    settings.updatedAt = DateTime.now().toUtc();
    db.userSongSettings[settings.compositeKey] = settings;
    await save();
    notifyListeners();
  }

  Future<void> upsertSong(Song song) async {
    song.updatedAt = DateTime.now().toUtc();
    song.updatedBy = activeUser.displayName;
    db.songs[song.id] = song;
    await save();
    notifyListeners();
  }

  Future<void> softDeleteSong(String songId) async {
    final song = db.songs[songId];
    if (song == null) return;
    song.deletedAt = DateTime.now().toUtc();
    song.updatedAt = song.deletedAt!;
    song.updatedBy = activeUser.displayName;
    await save();
    notifyListeners();
  }

  Future<void> upsertSetlist(Setlist setlist) async {
    setlist.updatedAt = DateTime.now().toUtc();
    setlist.updatedBy = activeUser.displayName;
    final idx = db.setlists.indexWhere((s) => s.id == setlist.id);
    if (idx >= 0) {
      db.setlists[idx] = setlist;
    } else {
      db.setlists.add(setlist);
    }
    await save();
    notifyListeners();
  }

  Future<void> softDeleteSetlist(String setlistId) async {
    final idx = db.setlists.indexWhere((s) => s.id == setlistId);
    if (idx < 0) return;
    db.setlists[idx].deletedAt = DateTime.now().toUtc();
    db.setlists[idx].updatedAt = db.setlists[idx].deletedAt!;
    db.setlists[idx].updatedBy = activeUser.displayName;
    await save();
    notifyListeners();
  }

  Future<void> toggleSetlistFavorite(String setlistId) async {
    final idx = db.setlists.indexWhere((s) => s.id == setlistId);
    if (idx < 0) return;
    db.setlists[idx].isFavorite = !db.setlists[idx].isFavorite;
    db.setlists[idx].updatedAt = DateTime.now().toUtc();
    db.setlists[idx].updatedBy = activeUser.displayName;
    await save();
    notifyListeners();
  }

  Future<DocumentAsset> attachDocumentToSong({
    required Song song,
    required File sourceFile,
    required String displayName,
    List<String>? users,
  }) async {
    final ext = p.extension(sourceFile.path).toLowerCase().replaceAll('.', '');
    final stored = await storeAssetFile(sourceFile, ext);
    final docId = 'local_${DateTime.now().microsecondsSinceEpoch}';
    final asset = DocumentAsset(
      id: docId,
      sha256: stored.sha256Hex,
      name: displayName,
      format: ext,
      originalFilename: p.basename(sourceFile.path),
      localRelPath: stored.relPath,
      byteSize: stored.byteSize,
      users: users ?? [activeUser.displayName],
      active: true,
    );
    db.documents[docId] = asset;
    if (!song.documentIds.contains(docId)) {
      song.documentIds.add(docId);
    }
    song.updatedAt = DateTime.now().toUtc();
    song.updatedBy = activeUser.displayName;
    await save();
    notifyListeners();
    return asset;
  }

  Future<void> updateDocumentUsers(String docId, List<String> users) async {
    final doc = db.documents[docId];
    if (doc == null) return;
    doc.users = users.toSet().toList();
    await save();
    notifyListeners();
  }

  Future<void> removeDocumentFromSong(Song song, String docId) async {
    song.documentIds.remove(docId);
    song.updatedAt = DateTime.now().toUtc();
    song.updatedBy = activeUser.displayName;
    await save();
    notifyListeners();
  }

  Future<void> upsertMidiDevice(MidiDevice device) async {
    db.midiDevices[device.id] = device;
    await save();
    notifyListeners();
  }

  Future<void> upsertMidiPresetForSong(Song song, MidiPreset preset) async {
    db.midiPresets[preset.id] = preset;
    if (!song.midiPresetIds.contains(preset.id)) {
      song.midiPresetIds.add(preset.id);
    }
    song.updatedAt = DateTime.now().toUtc();
    song.updatedBy = activeUser.displayName;
    await save();
    notifyListeners();
  }

  Future<void> removeMidiPresetFromSong(Song song, String presetId) async {
    song.midiPresetIds.remove(presetId);
    song.updatedAt = DateTime.now().toUtc();
    song.updatedBy = activeUser.displayName;
    await save();
    notifyListeners();
  }

  Future<void> upsertMidiPreset(MidiPreset preset) async {
    db.midiPresets[preset.id] = preset;
    await save();
    notifyListeners();
  }

  Future<void> attachExistingMidiPresetToSong(Song song, String presetId) async {
    if (!db.midiPresets.containsKey(presetId)) return;
    if (!song.midiPresetIds.contains(presetId)) {
      song.midiPresetIds.add(presetId);
      song.updatedAt = DateTime.now().toUtc();
      song.updatedBy = activeUser.displayName;
      await save();
      notifyListeners();
    }
  }

  Future<void> deleteMidiPresetGlobally(String presetId) async {
    db.midiPresets.remove(presetId);
    for (final song in db.songs.values) {
      song.midiPresetIds.remove(presetId);
    }
    await save();
    notifyListeners();
  }

  List<Song> songsUsingMidiPreset(String presetId) {
    return activeSongs
        .where((s) => s.midiPresetIds.contains(presetId))
        .toList();
  }
}
