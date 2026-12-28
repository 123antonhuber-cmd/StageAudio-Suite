import 'dart:convert';
import 'dart:io';

import 'package:crypto/crypto.dart';
import 'package:flutter/foundation.dart';
import 'package:path/path.dart' as p;
import 'package:path_provider/path_provider.dart';

import '../models/stagebook_models.dart';
import '../ui/theme/stage_theme.dart';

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

class SyncMergeResult {
  SyncMergeResult({
    this.songsInserted = 0,
    this.songsUpdated = 0,
    this.songsKeptLocal = 0,
    this.setlistsInserted = 0,
    this.setlistsUpdated = 0,
    this.setlistsKeptLocal = 0,
    this.documentsMerged = 0,
    this.midiDevicesMerged = 0,
    this.midiPresetsMerged = 0,
    this.userSongSettingsMerged = 0,
    this.masterDataMerged = 0,
    this.conflictsCreated = 0,
    List<String>? missingAssetSha256s,
    List<String>? changeDetails,
  })  : missingAssetSha256s = missingAssetSha256s ?? <String>[],
        changeDetails = changeDetails ?? <String>[];

  int songsInserted;
  int songsUpdated;
  int songsKeptLocal;
  int setlistsInserted;
  int setlistsUpdated;
  int setlistsKeptLocal;
  int documentsMerged;
  int midiDevicesMerged;
  int midiPresetsMerged;
  int userSongSettingsMerged;
  int masterDataMerged;
  int conflictsCreated;
  List<String> missingAssetSha256s;
  final List<String> changeDetails;

  bool get hasChanges =>
      songsInserted > 0 ||
      songsUpdated > 0 ||
      setlistsInserted > 0 ||
      setlistsUpdated > 0 ||
      documentsMerged > 0 ||
      midiDevicesMerged > 0 ||
      midiPresetsMerged > 0 ||
      userSongSettingsMerged > 0 ||
      masterDataMerged > 0 ||
      conflictsCreated > 0;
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
    if (db.singers.isEmpty) {
      db.singers = defaultSingerOptions();
    }
    if (db.guitars.isEmpty) {
      db.guitars = defaultGuitarOptions();
    }
    if (db.keysOptions.isEmpty) {
      db.keysOptions = defaultKeysOptions();
    }
    // Auto-discover genres from existing BandHelper tags on songs
    final songTagNames = <String>{};
    for (final s in db.songs.values) {
      if (s.isDeleted) continue;
      for (final raw in s.tags) {
        final t = raw.trim();
        if (t.isNotEmpty) songTagNames.add(t);
      }
    }
    final sortedTags = songTagNames.toList()
      ..sort((a, b) => a.toLowerCase().compareTo(b.toLowerCase()));
    if (db.genres.isEmpty) {
      if (sortedTags.isNotEmpty) {
        db.genres = [
          for (var i = 0; i < sortedTags.length; i++)
            NamedColorOption(
              id: 'genre_${sortedTags[i].toLowerCase().replaceAll(RegExp(r'[^a-z0-9]+'), '_')}_$i',
              name: sortedTags[i],
              colorValue:
                  kConfigurableColorSwatches[i % kConfigurableColorSwatches.length]
                      .toARGB32(),
            ),
        ];
      } else {
        db.genres = defaultGenreOptions();
      }
    } else if (sortedTags.isNotEmpty) {
      final existingLower =
          db.genres.map((g) => g.name.trim().toLowerCase()).toSet();
      var idx = db.genres.length;
      for (final t in sortedTags) {
        if (!existingLower.contains(t.toLowerCase())) {
          db.genres.add(NamedColorOption(
            id: 'genre_${t.toLowerCase().replaceAll(RegExp(r'[^a-z0-9]+'), '_')}_$idx',
            name: t,
            colorValue: kConfigurableColorSwatches[
                    idx % kConfigurableColorSwatches.length]
                .toARGB32(),
          ));
          existingLower.add(t.toLowerCase());
          idx++;
        }
      }
    }
    // Ensure a default StagePlayer Pro OSC device exists for OSC preset targeting
    final hasOscDevice = db.midiDevices.values.any((d) => d.isOsc);
    if (!hasOscDevice) {
      db.midiDevices['osc_stageplayer'] = MidiDevice(
        id: 'osc_stageplayer',
        name: 'StagePlayer Pro',
        protocol: DeviceProtocol.osc,
        host: db.settings.stagePlayerHost,
        port: db.settings.stagePlayerOscPort,
        users: db.users.map((u) => u.id).toList(),
      );
    }
    // Pre-populate USB-MIDI defaults for Wolfi (Keys) and Fuegi/Jörg (E-Drum)
    final hasWolfiMidi = db.midiDevices.values.any(
      (d) =>
          !d.isOsc &&
          d.users.any((u) => u.trim().toLowerCase() == 'wolfi'),
    );
    if (!hasWolfiMidi &&
        !db.midiDevices.containsKey('usb_wolfi_keys')) {
      db.midiDevices['usb_wolfi_keys'] = MidiDevice(
        id: 'usb_wolfi_keys',
        name: 'Keys (USB-MIDI)',
        protocol: DeviceProtocol.midi,
        channel: 1,
        numbering: '1-128',
        portHint: '',
        active: true,
        users: ['Wolfi'],
      );
    }
    final hasFuegiMidi = db.midiDevices.values.any(
      (d) =>
          !d.isOsc &&
          d.users.any((u) => u.trim().toLowerCase() == 'fuegi'),
    );
    if (!hasFuegiMidi &&
        !db.midiDevices.containsKey('usb_fuegi_edrum')) {
      db.midiDevices['usb_fuegi_edrum'] = MidiDevice(
        id: 'usb_fuegi_edrum',
        name: 'E-Drum (USB-MIDI)',
        protocol: DeviceProtocol.midi,
        channel: 10,
        numbering: '1-128',
        portHint: '',
        active: true,
        users: ['Fuegi'],
      );
    }
    if (db.settings.activeUserId.isEmpty ||
        !db.users.any((u) => u.id == db.settings.activeUserId)) {
      db.settings.activeUserId = db.users.first.id;
    }
    _syncParameterRegistry();
  }

  void _syncParameterRegistry() {
    StageParameterRegistry.update(
      singers: db.singers,
      guitars: db.guitars,
      keys: db.keysOptions,
      genres: db.genres,
    );
    StageColors.applyPreset(db.settings.themePreset);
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

  /// Notifies UI listeners after batched in-memory updates (e.g. asset download).
  void notifyChanged() => notifyListeners();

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
  Future<StoredAssetResult> storeAssetFile(
    File sourceFile,
    String extension,
  ) async {
    final bytes = await sourceFile.readAsBytes();
    return storeAssetBytes(bytes, extension);
  }

  /// Stores raw bytes into the content-addressed `assets/` cache using SHA-256.
  Future<StoredAssetResult> storeAssetBytes(
    Uint8List bytes,
    String extension,
  ) async {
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

  /// Finds a locally stored asset file matching the given SHA-256 hash.
  File? findAssetFileBySha256(String sha256Hex, {String formatHint = ''}) {
    final cleanSha = sha256Hex.trim().toLowerCase();
    if (cleanSha.isEmpty) return null;
    final cleanExt = formatHint.trim().toLowerCase().replaceAll('.', '');
    if (cleanExt.isNotEmpty) {
      final exact = File(p.join(_assetsDir.path, '$cleanSha.$cleanExt'));
      if (exact.existsSync()) return exact;
    }
    final bare = File(p.join(_assetsDir.path, cleanSha));
    if (bare.existsSync()) return bare;
    if (_assetsDir.existsSync()) {
      for (final entity in _assetsDir.listSync()) {
        if (entity is File) {
          final base = p.basename(entity.path).toLowerCase();
          if (base == cleanSha || base.startsWith('$cleanSha.')) {
            return entity;
          }
        }
      }
    }
    return null;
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
    _syncParameterRegistry();
    await save();
    notifyListeners();
  }

  /// All non-deleted songs (includes archived songs where `active == false`).
  List<Song> get activeSongs {
    final list = db.songs.values.where((s) => !s.isDeleted).toList();
    list.sort((a, b) => a.title.toLowerCase().compareTo(b.title.toLowerCase()));
    return list;
  }

  /// Strictly active songs (`!isDeleted && active == true`) for "Alle Songs" live views.
  List<Song> get liveActiveSongs {
    final list =
        db.songs.values.where((s) => !s.isDeleted && s.active).toList();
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
    // Register any new genre tags into db.genres automatically
    if (song.tags.isNotEmpty) {
      final existingLower =
          db.genres.map((g) => g.name.trim().toLowerCase()).toSet();
      var added = false;
      for (final raw in song.tags) {
        final t = raw.trim();
        if (t.isEmpty || existingLower.contains(t.toLowerCase())) continue;
        final idx = db.genres.length;
        db.genres.add(NamedColorOption(
          id: 'genre_${t.toLowerCase().replaceAll(RegExp(r'[^a-z0-9]+'), '_')}_$idx',
          name: t,
          colorValue:
              kConfigurableColorSwatches[idx % kConfigurableColorSwatches.length]
                  .toARGB32(),
        ));
        existingLower.add(t.toLowerCase());
        added = true;
      }
      if (added) {
        _syncParameterRegistry();
      }
    }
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
    // Keep cached deviceName on existing steps/presets in sync when a device is renamed
    for (final preset in db.midiPresets.values) {
      if (preset.deviceId == device.id) {
        preset.deviceName = device.name;
      }
      var updated = false;
      final nextSteps = <MidiCommandStep>[];
      for (final step in preset.steps) {
        if (step.deviceId == device.id && step.deviceName != device.name) {
          updated = true;
          nextSteps.add(MidiCommandStep(
            type: step.type,
            deviceId: step.deviceId,
            deviceName: device.name,
            channel: step.channel,
            bankMsb: step.bankMsb,
            bankLsb: step.bankLsb,
            number: step.number,
            value: step.value,
            delayMs: step.delayMs,
          ));
        } else {
          nextSteps.add(step);
        }
      }
      if (updated) {
        preset.steps = nextSteps;
      }
    }
    await save();
    notifyListeners();
  }

  Future<void> deleteMidiDevice(String deviceId) async {
    db.midiDevices.remove(deviceId);
    await save();
    notifyListeners();
  }

  // === CONFIGURABLE MASTER DATA (Users, Singers, Guitars, Keys) ===

  Future<void> upsertUser(BandUser user) async {
    final idx = db.users.indexWhere((u) => u.id == user.id);
    if (idx >= 0) {
      db.users[idx] = user;
    } else {
      db.users.add(user);
    }
    await save();
    notifyListeners();
  }

  Future<bool> deleteUser(String userId) async {
    if (db.users.length <= 1) return false;
    db.users.removeWhere((u) => u.id == userId);
    if (db.settings.activeUserId == userId && db.users.isNotEmpty) {
      db.settings.activeUserId = db.users.first.id;
    }
    await save();
    notifyListeners();
    return true;
  }

  Future<void> replaceParameterLists({
    List<NamedColorOption>? singers,
    List<NamedColorOption>? guitars,
    List<NamedColorOption>? keysOptions,
    List<NamedColorOption>? genres,
  }) async {
    if (singers != null) db.singers = singers;
    if (guitars != null) db.guitars = guitars;
    if (keysOptions != null) db.keysOptions = keysOptions;
    if (genres != null) db.genres = genres;
    _syncParameterRegistry();
    await save();
    notifyListeners();
  }

  // === DOCUMENT CATALOG CRUD ===

  Future<DocumentAsset> addDocumentToCatalog({
    required File sourceFile,
    required String displayName,
    required List<String> users,
    List<String> songIds = const <String>[],
  }) async {
    final ext = p.extension(sourceFile.path).toLowerCase().replaceAll('.', '');
    final stored = await storeAssetFile(sourceFile, ext);
    final docId = 'doc_${DateTime.now().microsecondsSinceEpoch}';
    final asset = DocumentAsset(
      id: docId,
      sha256: stored.sha256Hex,
      name: displayName.trim(),
      format: ext,
      originalFilename: p.basename(sourceFile.path),
      localRelPath: stored.relPath,
      byteSize: stored.byteSize,
      users: users.toSet().toList(),
      active: true,
    );
    db.documents[docId] = asset;
    for (final sId in songIds) {
      final s = db.songs[sId];
      if (s != null && !s.documentIds.contains(docId)) {
        s.documentIds.add(docId);
        s.updatedAt = DateTime.now().toUtc();
        s.updatedBy = activeUser.displayName;
      }
    }
    await save();
    notifyListeners();
    return asset;
  }

  Future<void> updateDocumentAsset(DocumentAsset doc) async {
    db.documents[doc.id] = doc;
    await save();
    notifyListeners();
  }

  Future<void> replaceDocumentFile(String docId, File newSourceFile) async {
    final doc = db.documents[docId];
    if (doc == null) return;
    final ext = p.extension(newSourceFile.path).toLowerCase().replaceAll('.', '');
    final stored = await storeAssetFile(newSourceFile, ext);
    doc
      ..sha256 = stored.sha256Hex
      ..format = ext
      ..originalFilename = p.basename(newSourceFile.path)
      ..localRelPath = stored.relPath
      ..byteSize = stored.byteSize;
    await save();
    notifyListeners();
  }

  Future<void> setDocumentSongLinks(String docId, List<String> songIds) async {
    final target = songIds.toSet();
    final now = DateTime.now().toUtc();
    for (final song in db.songs.values) {
      final has = song.documentIds.contains(docId);
      final shouldHave = target.contains(song.id);
      if (shouldHave && !has) {
        song.documentIds.add(docId);
        song.updatedAt = now;
        song.updatedBy = activeUser.displayName;
      } else if (!shouldHave && has) {
        song.documentIds.remove(docId);
        song.updatedAt = now;
        song.updatedBy = activeUser.displayName;
      }
    }
    await save();
    notifyListeners();
  }

  Future<void> deleteDocumentGlobally(String docId) async {
    db.documents.remove(docId);
    for (final song in db.songs.values) {
      song.documentIds.remove(docId);
    }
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

  // === TRASH / SOFT-DELETE RECOVERY ===

  List<Song> get deletedSongs {
    final list = db.songs.values.where((s) => s.isDeleted).toList();
    list.sort((a, b) => (b.deletedAt ?? DateTime.fromMillisecondsSinceEpoch(0))
        .compareTo(a.deletedAt ?? DateTime.fromMillisecondsSinceEpoch(0)));
    return list;
  }

  List<Setlist> get deletedSetlists {
    final list = db.setlists.where((s) => s.isDeleted).toList();
    list.sort((a, b) => (b.deletedAt ?? DateTime.fromMillisecondsSinceEpoch(0))
        .compareTo(a.deletedAt ?? DateTime.fromMillisecondsSinceEpoch(0)));
    return list;
  }

  Future<void> restoreSong(String songId) async {
    final song = db.songs[songId];
    if (song == null || !song.isDeleted) return;
    song.deletedAt = null;
    song.updatedAt = DateTime.now().toUtc();
    song.updatedBy = activeUser.displayName;
    await save();
    notifyListeners();
  }

  Future<void> restoreSetlist(String setlistId) async {
    final idx = db.setlists.indexWhere((s) => s.id == setlistId);
    if (idx < 0 || !db.setlists[idx].isDeleted) return;
    db.setlists[idx].deletedAt = null;
    db.setlists[idx].updatedAt = DateTime.now().toUtc();
    db.setlists[idx].updatedBy = activeUser.displayName;
    await save();
    notifyListeners();
  }

  Future<void> permanentlyDeleteSong(String songId) async {
    final removed = db.songs.remove(songId);
    if (removed == null) return;
    db.userSongSettings.removeWhere((_, v) => v.songId == songId);
    await save();
    notifyListeners();
  }

  Future<void> permanentlyDeleteSetlist(String setlistId) async {
    final before = db.setlists.length;
    db.setlists.removeWhere((s) => s.id == setlistId);
    if (db.setlists.length == before) return;
    await save();
    notifyListeners();
  }

  Future<int> purgeExpiredTrash({
    Duration retention = const Duration(days: 30),
  }) async {
    final cutoff = DateTime.now().toUtc().subtract(retention);
    final expiredSongIds = db.songs.values
        .where((s) => s.deletedAt != null && s.deletedAt!.isBefore(cutoff))
        .map((s) => s.id)
        .toList();
    for (final id in expiredSongIds) {
      db.songs.remove(id);
      db.userSongSettings.removeWhere((_, v) => v.songId == id);
    }
    final beforeSetlists = db.setlists.length;
    db.setlists.removeWhere(
      (s) => s.deletedAt != null && s.deletedAt!.isBefore(cutoff),
    );
    final removedCount =
        expiredSongIds.length + (beforeSetlists - db.setlists.length);
    if (removedCount > 0) {
      await save();
      notifyListeners();
    }
    return removedCount;
  }

  // === CONFLICT COPIES ===

  List<ConflictCopy> get unresolvedConflicts {
    final list = db.conflictCopies.where((c) => !c.resolved).toList();
    list.sort((a, b) => b.createdAt.compareTo(a.createdAt));
    return list;
  }

  Future<void> addConflictCopy(ConflictCopy copy) async {
    db.conflictCopies.add(copy);
    await save();
    notifyListeners();
  }

  Future<String?> resolveConflictCopy(
    String id, {
    bool restoreAsCopy = false,
  }) async {
    final idx = db.conflictCopies.indexWhere((c) => c.id == id);
    if (idx < 0) return null;
    final copy = db.conflictCopies[idx];
    String? createdId;
    final now = DateTime.now().toUtc();

    if (restoreAsCopy) {
      if (copy.entityType == 'song') {
        final raw = Map<String, dynamic>.from(copy.payload);
        final newId = 'song_conflict_${now.microsecondsSinceEpoch}';
        raw['id'] = newId;
        final baseTitle = (raw['title'] as String? ?? copy.originalTitle).trim();
        raw['title'] = '$baseTitle (Konfliktkopie)';
        raw['deletedAt'] = null;
        raw['updatedAt'] = now.toIso8601String();
        raw['updatedBy'] = activeUser.displayName;
        db.songs[newId] = Song.fromJson(raw);
        createdId = newId;
      } else if (copy.entityType == 'setlist') {
        final raw = Map<String, dynamic>.from(copy.payload);
        final newId = 'sl_conflict_${now.microsecondsSinceEpoch}';
        raw['id'] = newId;
        final baseName = (raw['name'] as String? ?? copy.originalTitle).trim();
        raw['name'] = '$baseName (Konfliktkopie)';
        raw['deletedAt'] = null;
        raw['updatedAt'] = now.toIso8601String();
        raw['updatedBy'] = activeUser.displayName;
        db.setlists.add(Setlist.fromJson(raw));
        createdId = newId;
      } else if (copy.entityType == 'userSongSettings') {
        final remoteUss = UserSongSettings.fromJson(copy.payload);
        final current = getUserSongSettings(remoteUss.userId, remoteUss.songId);
        final stamp =
            '${copy.createdAt.toLocal().day.toString().padLeft(2, '0')}.${copy.createdAt.toLocal().month.toString().padLeft(2, '0')}.';
        if (remoteUss.personalNotes.trim().isNotEmpty &&
            remoteUss.personalNotes.trim() != current.personalNotes.trim()) {
          current.personalNotes = [
            if (current.personalNotes.trim().isNotEmpty)
              current.personalNotes.trim(),
            '[Konfliktkopie $stamp]\n${remoteUss.personalNotes.trim()}',
          ].join('\n\n');
        }
        if (remoteUss.reflowLyricsText.trim().isNotEmpty &&
            remoteUss.reflowLyricsText.trim() !=
                current.reflowLyricsText.trim()) {
          current.reflowLyricsText = [
            if (current.reflowLyricsText.trim().isNotEmpty)
              current.reflowLyricsText.trim(),
            '[Konfliktkopie $stamp]\n${remoteUss.reflowLyricsText.trim()}',
          ].join('\n\n');
        }
        current.updatedAt = now;
        db.userSongSettings[current.compositeKey] = current;
        createdId = current.compositeKey;
      }
    }

    copy.resolved = true;
    await save();
    notifyListeners();
    return createdId;
  }

  Future<void> deleteConflictCopy(String id) async {
    final before = db.conflictCopies.length;
    db.conflictCopies.removeWhere((c) => c.id == id);
    if (db.conflictCopies.length == before) return;
    await save();
    notifyListeners();
  }

  // === DELTA MERGE (Cloud Sync & Offline LAN Setlist Push) ===

  dynamic _canonicalizeForCompare(dynamic value) {
    if (value is Map) {
      final sortedKeys = value.keys.map((k) => k.toString()).toList()..sort();
      return {
        for (final k in sortedKeys)
          if (k != 'updatedAt' && k != 'updatedBy')
            k: _canonicalizeForCompare(value[k]),
      };
    }
    if (value is List) {
      return value.map(_canonicalizeForCompare).toList();
    }
    return value;
  }

  String _canonicalContentKey(Map<String, dynamic> json) {
    return jsonEncode(_canonicalizeForCompare(json));
  }

  bool _hasUnresolvedConflictMatching({
    required String entityType,
    required String entityId,
    required String canonicalPayload,
  }) {
    for (final c in db.conflictCopies) {
      if (c.resolved) continue;
      if (c.entityType == entityType &&
          c.entityId == entityId &&
          _canonicalContentKey(c.payload) == canonicalPayload) {
        return true;
      }
    }
    return false;
  }

  bool _mergeMasterList(
    List<NamedColorOption> target,
    List<NamedColorOption> incoming,
  ) {
    var changed = false;
    for (final item in incoming) {
      if (item.id.isEmpty) continue;
      final idx = target.indexWhere((e) => e.id == item.id);
      if (idx < 0) {
        target.add(item.copy());
        changed = true;
      }
    }
    return changed;
  }

  /// Merges remote entities safely into the local database with:
  /// - LWW by `updatedAt`
  /// - Automatic `ConflictCopy` creation when both sides changed after `lastSyncedAt`
  /// - Preservation of local `localRelPath` when matching SHA-256 assets exist
  /// - Preservation of local `MidiDevice.portHint` & `active` flags
  Future<SyncMergeResult> mergeRemoteEntities({
    List<Song> songs = const <Song>[],
    List<Setlist> setlists = const <Setlist>[],
    List<DocumentAsset> documents = const <DocumentAsset>[],
    List<MidiDevice> midiDevices = const <MidiDevice>[],
    List<MidiPreset> midiPresets = const <MidiPreset>[],
    List<UserSongSettings> userSongSettings = const <UserSongSettings>[],
    List<BandUser> users = const <BandUser>[],
    List<NamedColorOption> singers = const <NamedColorOption>[],
    List<NamedColorOption> guitars = const <NamedColorOption>[],
    List<NamedColorOption> keysOptions = const <NamedColorOption>[],
    List<NamedColorOption> genres = const <NamedColorOption>[],
    DateTime? lastSyncedAt,
    bool notify = true,
  }) async {
    final result = SyncMergeResult();
    final missingShas = <String>{};
    final now = DateTime.now().toUtc();
    var masterChanged = false;

    // 1. Master data (union by ID; never clobbers AppSettings)
    for (final remoteUser in users) {
      if (remoteUser.id.isEmpty) continue;
      if (!db.users.any((u) => u.id == remoteUser.id)) {
        db.users.add(BandUser.fromJson(remoteUser.toJson()));
        result.masterDataMerged++;
        masterChanged = true;
      }
    }
    if (_mergeMasterList(db.singers, singers)) {
      result.masterDataMerged++;
      masterChanged = true;
    }
    if (_mergeMasterList(db.guitars, guitars)) {
      result.masterDataMerged++;
      masterChanged = true;
    }
    if (_mergeMasterList(db.keysOptions, keysOptions)) {
      result.masterDataMerged++;
      masterChanged = true;
    }
    if (_mergeMasterList(db.genres, genres)) {
      result.masterDataMerged++;
      masterChanged = true;
    }

    // 2. MIDI Devices (preserve local portHint & active for existing devices)
    for (final remoteDev in midiDevices) {
      if (remoteDev.id.isEmpty) continue;
      final existing = db.midiDevices[remoteDev.id];
      if (existing == null) {
        db.midiDevices[remoteDev.id] = MidiDevice.fromJson(remoteDev.toJson());
        result.midiDevicesMerged++;
      } else {
        final merged = MidiDevice.fromJson(remoteDev.toJson())
          ..portHint = existing.portHint
          ..active = existing.active;
        if (_canonicalContentKey(existing.toJson()) !=
            _canonicalContentKey(merged.toJson())) {
          db.midiDevices[remoteDev.id] = merged;
          result.midiDevicesMerged++;
        }
      }
    }

    // 3. MIDI Presets
    for (final remotePreset in midiPresets) {
      if (remotePreset.id.isEmpty) continue;
      final existing = db.midiPresets[remotePreset.id];
      if (existing == null ||
          _canonicalContentKey(existing.toJson()) !=
              _canonicalContentKey(remotePreset.toJson())) {
        db.midiPresets[remotePreset.id] =
            MidiPreset.fromJson(remotePreset.toJson());
        result.midiPresetsMerged++;
      }
    }

    // 4. Documents (preserve localRelPath when SHA-256 exists locally)
    for (final remoteDoc in documents) {
      if (remoteDoc.id.isEmpty) continue;
      final existing = db.documents[remoteDoc.id];
      final localMatch = existing != null &&
              existing.sha256 == remoteDoc.sha256 &&
              resolveAssetFile(existing) != null
          ? resolveAssetFile(existing)
          : findAssetFileBySha256(
              remoteDoc.sha256,
              formatHint: remoteDoc.format,
            );

      final merged = DocumentAsset.fromJson(remoteDoc.toJson());
      if (localMatch != null) {
        merged.localRelPath = p.posix.join('assets', p.basename(localMatch.path));
      } else if (remoteDoc.sha256.trim().isNotEmpty) {
        missingShas.add(remoteDoc.sha256.trim().toLowerCase());
        merged.localRelPath = '';
      }

      if (existing == null ||
          _canonicalContentKey(existing.toJson()) !=
              _canonicalContentKey(merged.toJson())) {
        db.documents[remoteDoc.id] = merged;
        result.documentsMerged++;
        result.changeDetails.add('Dokument neu/aktualisiert: "${merged.name}"');
      }
    }

    // 5. Songs (LWW + automatic ConflictCopy if both sides changed after lastSyncedAt)
    for (final remoteSong in songs) {
      if (remoteSong.id.isEmpty) continue;
      final localSong = db.songs[remoteSong.id];
      if (localSong == null) {
        db.songs[remoteSong.id] = Song.fromJson(remoteSong.toJson());
        result.songsInserted++;
        result.changeDetails.add('Song neu: "${remoteSong.title}"');
        continue;
      }
      final localKey = _canonicalContentKey(localSong.toJson());
      final remoteKey = _canonicalContentKey(remoteSong.toJson());
      if (localKey == remoteKey) {
        result.songsKeptLocal++;
        continue;
      }
      final bothChanged = lastSyncedAt != null &&
          localSong.updatedAt.isAfter(lastSyncedAt) &&
          remoteSong.updatedAt.isAfter(lastSyncedAt);
      final remoteWins = remoteSong.updatedAt.isAfter(localSong.updatedAt);

      if (bothChanged) {
        final loserJson = remoteWins ? localSong.toJson() : remoteSong.toJson();
        final loserKey = remoteWins ? localKey : remoteKey;
        if (!_hasUnresolvedConflictMatching(
          entityType: 'song',
          entityId: localSong.id,
          canonicalPayload: loserKey,
        )) {
          db.conflictCopies.add(ConflictCopy(
            id: 'cf_${now.microsecondsSinceEpoch}_${db.conflictCopies.length}',
            entityType: 'song',
            entityId: localSong.id,
            originalTitle: localSong.title,
            payload: loserJson,
            createdAt: now,
            conflictWithUser:
                remoteWins ? localSong.updatedBy : remoteSong.updatedBy,
          ));
          result.conflictsCreated++;
          result.changeDetails
              .add('Konfliktkopie gesichert (Song): "${localSong.title}"');
        }
      }

      if (remoteWins) {
        db.songs[remoteSong.id] = Song.fromJson(remoteSong.toJson());
        result.songsUpdated++;
        result.changeDetails.add('Song aktualisiert: "${remoteSong.title}"');
      } else {
        result.songsKeptLocal++;
      }
    }

    // 6. Setlists (LWW + automatic ConflictCopy)
    for (final remoteSl in setlists) {
      if (remoteSl.id.isEmpty) continue;
      final idx = db.setlists.indexWhere((s) => s.id == remoteSl.id);
      if (idx < 0) {
        db.setlists.add(Setlist.fromJson(remoteSl.toJson()));
        result.setlistsInserted++;
        result.changeDetails.add('Setlist neu: "${remoteSl.name}"');
        continue;
      }
      final localSl = db.setlists[idx];
      final localKey = _canonicalContentKey(localSl.toJson());
      final remoteKey = _canonicalContentKey(remoteSl.toJson());
      if (localKey == remoteKey) {
        result.setlistsKeptLocal++;
        continue;
      }
      final bothChanged = lastSyncedAt != null &&
          localSl.updatedAt.isAfter(lastSyncedAt) &&
          remoteSl.updatedAt.isAfter(lastSyncedAt);
      final remoteWins = remoteSl.updatedAt.isAfter(localSl.updatedAt);

      if (bothChanged) {
        final loserJson = remoteWins ? localSl.toJson() : remoteSl.toJson();
        final loserKey = remoteWins ? localKey : remoteKey;
        if (!_hasUnresolvedConflictMatching(
          entityType: 'setlist',
          entityId: localSl.id,
          canonicalPayload: loserKey,
        )) {
          db.conflictCopies.add(ConflictCopy(
            id: 'cf_${now.microsecondsSinceEpoch}_${db.conflictCopies.length}',
            entityType: 'setlist',
            entityId: localSl.id,
            originalTitle: localSl.name,
            payload: loserJson,
            createdAt: now,
            conflictWithUser:
                remoteWins ? localSl.updatedBy : remoteSl.updatedBy,
          ));
          result.conflictsCreated++;
          result.changeDetails
              .add('Konfliktkopie gesichert (Setlist): "${localSl.name}"');
        }
      }

      if (remoteWins) {
        db.setlists[idx] = Setlist.fromJson(remoteSl.toJson());
        result.setlistsUpdated++;
        result.changeDetails.add('Setlist aktualisiert: "${remoteSl.name}"');
      } else {
        result.setlistsKeptLocal++;
      }
    }

    // 7. UserSongSettings (LWW per userId::songId + ConflictCopy)
    for (final remoteUss in userSongSettings) {
      if (remoteUss.userId.isEmpty || remoteUss.songId.isEmpty) continue;
      final key = remoteUss.compositeKey;
      final localUss = db.userSongSettings[key];
      final songTitle = db.songs[remoteUss.songId]?.title ?? remoteUss.songId;
      if (localUss == null) {
        db.userSongSettings[key] =
            UserSongSettings.fromJson(remoteUss.toJson());
        result.userSongSettingsMerged++;
        result.changeDetails.add(
          'Persönliche Einstellungen aktualisiert: "$songTitle" (${remoteUss.userId})',
        );
        continue;
      }
      final localKey = _canonicalContentKey(localUss.toJson());
      final remoteKey = _canonicalContentKey(remoteUss.toJson());
      if (localKey == remoteKey) continue;

      final bothChanged = lastSyncedAt != null &&
          localUss.updatedAt.isAfter(lastSyncedAt) &&
          remoteUss.updatedAt.isAfter(lastSyncedAt);
      final remoteWins = remoteUss.updatedAt.isAfter(localUss.updatedAt);

      if (bothChanged) {
        final loserJson = remoteWins ? localUss.toJson() : remoteUss.toJson();
        final loserKey = remoteWins ? localKey : remoteKey;
        if (!_hasUnresolvedConflictMatching(
          entityType: 'userSongSettings',
          entityId: key,
          canonicalPayload: loserKey,
        )) {
          db.conflictCopies.add(ConflictCopy(
            id: 'cf_${now.microsecondsSinceEpoch}_${db.conflictCopies.length}',
            entityType: 'userSongSettings',
            entityId: key,
            originalTitle: '$songTitle (${remoteUss.userId})',
            payload: loserJson,
            createdAt: now,
            conflictWithUser: remoteUss.userId,
          ));
          result.conflictsCreated++;
          result.changeDetails.add(
            'Konfliktkopie gesichert (Notizen): "$songTitle" (${remoteUss.userId})',
          );
        }
      }

      if (remoteWins) {
        db.userSongSettings[key] =
            UserSongSettings.fromJson(remoteUss.toJson());
        result.userSongSettingsMerged++;
        result.changeDetails.add(
          'Persönliche Einstellungen aktualisiert: "$songTitle" (${remoteUss.userId})',
        );
      }
    }

    if (result.midiDevicesMerged > 0) {
      result.changeDetails
          .add('${result.midiDevicesMerged} MIDI-/OSC-Gerät(e) aktualisiert');
    }
    if (result.midiPresetsMerged > 0) {
      result.changeDetails
          .add('${result.midiPresetsMerged} MIDI-/OSC-Preset(s) aktualisiert');
    }
    if (result.masterDataMerged > 0) {
      result.changeDetails
          .add('${result.masterDataMerged} Stammdateneintrag/-einträge ergänzt');
    }

    result.missingAssetSha256s.addAll(missingShas);
    if (masterChanged) {
      _syncParameterRegistry();
    }
    if (result.hasChanges) {
      await save();
      if (notify) notifyListeners();
    }
    return result;
  }
}
