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
}
