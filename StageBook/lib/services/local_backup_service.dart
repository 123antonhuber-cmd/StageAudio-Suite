import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';

import 'package:path/path.dart' as p;
import 'package:path_provider/path_provider.dart';

import '../data/stagebook_repository.dart';
import '../models/stagebook_models.dart';

class LocalBackupRestoreReport {
  const LocalBackupRestoreReport({
    required this.songCount,
    required this.setlistCount,
    required this.documentCount,
    required this.restoredAssetCount,
    required this.midiPresetCount,
    this.createdAt,
  });

  final int songCount;
  final int setlistCount;
  final int documentCount;
  final int restoredAssetCount;
  final int midiPresetCount;
  final String? createdAt;
}

/// Pure-Dart ZIP (Store method 0 + IEEE 802.3 CRC-32) backup & restore service
/// for portable `.stagebook` archive files containing `stagebook_db.json`,
/// `manifest.json`, and all files under `assets/`.
class LocalBackupService {
  static const String dbEntryName = 'stagebook_db.json';
  static const String manifestEntryName = 'manifest.json';

  static String suggestedFileName([DateTime? now]) {
    final dt = (now ?? DateTime.now()).toLocal();
    String two(int v) => v.toString().padLeft(2, '0');
    return 'StageBook_Backup_'
        '${dt.year}-${two(dt.month)}-${two(dt.day)}_'
        '${two(dt.hour)}${two(dt.minute)}.stagebook';
  }

  /// Sandbox-safe backup directory inside the app's Documents folder.
  /// Visible in iPadOS Files app under "Auf meinem iPad → Stagebook → StageBook_Backups".
  static Future<Directory> getLocalBackupDirectory() async {
    final docs = await getApplicationDocumentsDirectory();
    final dir = Directory(p.join(docs.path, 'StageBook_Backups'));
    if (!await dir.exists()) {
      await dir.create(recursive: true);
    }
    return dir;
  }

  /// Saves a complete `.stagebook` backup directly into the app's Documents backup folder
  /// (works 100% offline with zero folder-permission prompts on iPadOS & macOS).
  static Future<File> saveBackupToLocalFolder(StageBookRepository repo) async {
    final dir = await getLocalBackupDirectory();
    final bytes = await buildBackupBytes(repo);
    final file = File(p.join(dir.path, suggestedFileName()));
    await file.writeAsBytes(bytes, flush: true);
    return file;
  }

  /// Lists `.stagebook`/`.zip` backup files inside the app's Documents backup folder (newest first).
  static Future<List<File>> listLocalBackups() async {
    final dir = await getLocalBackupDirectory();
    final files = <File>[];
    await for (final entity in dir.list(followLinks: false)) {
      if (entity is! File) continue;
      final lower = p.basename(entity.path).toLowerCase();
      if (lower.endsWith('.stagebook') || lower.endsWith('.zip')) {
        files.add(entity);
      }
    }
    files.sort((a, b) => b.statSync().modified.compareTo(a.statSync().modified));
    return files;
  }

  /// Builds a complete `.stagebook` ZIP archive containing DB, manifest, and assets.
  static Future<Uint8List> buildBackupBytes(StageBookRepository repo) async {
    final entries = <String, Uint8List>{};
    final dbBytes = Uint8List.fromList(utf8.encode(repo.db.toPrettyJson()));
    entries[dbEntryName] = dbBytes;

    var assetCount = 0;
    var assetBytesTotal = 0;
    if (await repo.assetsDir.exists()) {
      await for (final entity in repo.assetsDir.list(followLinks: false)) {
        if (entity is! File) continue;
        final name = p.basename(entity.path);
        if (name.isEmpty || name.startsWith('.')) continue;
        final bytes = await entity.readAsBytes();
        entries['assets/$name'] = bytes;
        assetCount++;
        assetBytesTotal += bytes.length;
      }
    }

    final manifest = {
      'format': 'stagebook-backup',
      'version': 1,
      'schemaVersion': repo.db.schemaVersion,
      'createdAt': DateTime.now().toUtc().toIso8601String(),
      'deviceName': repo.db.settings.deviceName,
      'counts': {
        'songs': repo.db.songs.length,
        'setlists': repo.db.setlists.length,
        'documents': repo.db.documents.length,
        'midiPresets': repo.db.midiPresets.length,
        'midiDevices': repo.db.midiDevices.length,
        'assets': assetCount,
        'assetBytes': assetBytesTotal,
      },
    };
    entries[manifestEntryName] = Uint8List.fromList(
      utf8.encode(const JsonEncoder.withIndent('  ').convert(manifest)),
    );

    return encodeZipArchive(entries);
  }

  static Future<LocalBackupRestoreReport> restoreFromFile(
    File file,
    StageBookRepository repo,
  ) async {
    final bytes = await file.readAsBytes();
    return restoreFromBytes(bytes, repo);
  }

  static Future<LocalBackupRestoreReport> restoreFromBytes(
    Uint8List archiveBytes,
    StageBookRepository repo,
  ) async {
    final entries = decodeZipArchive(archiveBytes);
    final dbBytes = entries[dbEntryName];
    if (dbBytes == null) {
      throw const FormatException(
        'Ungültiges StageBook-Backup: stagebook_db.json fehlt im Archiv.',
      );
    }

    final rawDb = utf8.decode(dbBytes);
    final decodedDb = jsonDecode(rawDb);
    if (decodedDb is! Map<String, dynamic>) {
      throw const FormatException(
        'Ungültiges StageBook-Backup: Datenbank-JSON ist fehlerhaft.',
      );
    }
    final newDb = StageBookDatabase.fromJson(decodedDb);

    String? createdAt;
    final manifestBytes = entries[manifestEntryName];
    if (manifestBytes != null) {
      try {
        final manifest =
            jsonDecode(utf8.decode(manifestBytes)) as Map<String, dynamic>;
        createdAt = manifest['createdAt'] as String?;
      } catch (_) {}
    }

    if (!await repo.assetsDir.exists()) {
      await repo.assetsDir.create(recursive: true);
    }

    var restoredAssets = 0;
    for (final entry in entries.entries) {
      final normalized = entry.key.replaceAll('\\', '/');
      if (!normalized.startsWith('assets/')) continue;
      final rel = normalized.substring('assets/'.length);
      if (rel.isEmpty ||
          rel.contains('/') ||
          rel.contains('..') ||
          rel.startsWith('.')) {
        continue;
      }
      final dest = File(p.join(repo.assetsDir.path, rel));
      await dest.writeAsBytes(entry.value, flush: true);
      restoredAssets++;
    }

    await repo.replaceDatabase(newDb);

    return LocalBackupRestoreReport(
      songCount: newDb.songs.values.where((s) => !s.isDeleted).length,
      setlistCount: newDb.setlists.where((s) => !s.isDeleted).length,
      documentCount: newDb.documents.length,
      restoredAssetCount: restoredAssets,
      midiPresetCount: newDb.midiPresets.length,
      createdAt: createdAt,
    );
  }

  /// Validates a ZIP entry path to prevent Zip-Slip path traversal.
  static bool isSafeEntryPath(String name) {
    if (name.isEmpty) return false;
    final normalized = name.replaceAll('\\', '/');
    if (normalized.startsWith('/') || RegExp(r'^[a-zA-Z]:').hasMatch(normalized)) {
      return false;
    }
    final segments = normalized.split('/');
    return !segments.any((s) => s == '..');
  }

  /// Encodes a map of relative UTF-8 paths to bytes as a standard ZIP (Store, method 0).
  static Uint8List encodeZipArchive(Map<String, Uint8List> files) {
    final out = BytesBuilder(copy: false);
    final centralDir = BytesBuilder(copy: false);
    var entryCount = 0;

    final sortedKeys = files.keys.toList()..sort();
    for (final rawName in sortedKeys) {
      final name = rawName.replaceAll('\\', '/');
      if (!isSafeEntryPath(name)) {
        throw FormatException('Unsicherer Archiv-Pfad abgelehnt: $rawName');
      }
      final nameBytes = utf8.encode(name);
      final data = files[rawName]!;
      final crc = crc32(data);
      final localHeaderOffset = out.length;

      // Local file header (30 bytes + name)
      final localHeader = ByteData(30);
      localHeader.setUint32(0, 0x04034b50, Endian.little);
      localHeader.setUint16(4, 20, Endian.little); // version needed
      localHeader.setUint16(6, 0x0800, Endian.little); // UTF-8 flag
      localHeader.setUint16(8, 0, Endian.little); // Store (no compression)
      localHeader.setUint16(10, 0, Endian.little); // mod time
      localHeader.setUint16(12, 0x5421, Endian.little); // mod date
      localHeader.setUint32(14, crc, Endian.little);
      localHeader.setUint32(18, data.length, Endian.little);
      localHeader.setUint32(22, data.length, Endian.little);
      localHeader.setUint16(26, nameBytes.length, Endian.little);
      localHeader.setUint16(28, 0, Endian.little); // extra length
      out.add(localHeader.buffer.asUint8List());
      out.add(nameBytes);
      out.add(data);

      // Central directory file header (46 bytes + name)
      final cdHeader = ByteData(46);
      cdHeader.setUint32(0, 0x02014b50, Endian.little);
      cdHeader.setUint16(4, 20, Endian.little); // version made by
      cdHeader.setUint16(6, 20, Endian.little); // version needed
      cdHeader.setUint16(8, 0x0800, Endian.little); // UTF-8 flag
      cdHeader.setUint16(10, 0, Endian.little); // Store
      cdHeader.setUint16(12, 0, Endian.little); // mod time
      cdHeader.setUint16(14, 0x5421, Endian.little); // mod date
      cdHeader.setUint32(16, crc, Endian.little);
      cdHeader.setUint32(20, data.length, Endian.little);
      cdHeader.setUint32(24, data.length, Endian.little);
      cdHeader.setUint16(28, nameBytes.length, Endian.little);
      cdHeader.setUint16(30, 0, Endian.little); // extra length
      cdHeader.setUint16(32, 0, Endian.little); // comment length
      cdHeader.setUint16(34, 0, Endian.little); // disk number
      cdHeader.setUint16(36, 0, Endian.little); // internal attrs
      cdHeader.setUint32(38, 0, Endian.little); // external attrs
      cdHeader.setUint32(42, localHeaderOffset, Endian.little);
      centralDir.add(cdHeader.buffer.asUint8List());
      centralDir.add(nameBytes);
      entryCount++;
    }

    final cdOffset = out.length;
    final cdBytes = centralDir.toBytes();
    out.add(cdBytes);

    // End of central directory record (22 bytes)
    final eocd = ByteData(22);
    eocd.setUint32(0, 0x06054b50, Endian.little);
    eocd.setUint16(4, 0, Endian.little);
    eocd.setUint16(6, 0, Endian.little);
    eocd.setUint16(8, entryCount, Endian.little);
    eocd.setUint16(10, entryCount, Endian.little);
    eocd.setUint32(12, cdBytes.length, Endian.little);
    eocd.setUint32(16, cdOffset, Endian.little);
    eocd.setUint16(20, 0, Endian.little);
    out.add(eocd.buffer.asUint8List());

    return out.toBytes();
  }

  /// Decodes a Store-method (or deflated if present) ZIP archive created by [encodeZipArchive].
  static Map<String, Uint8List> decodeZipArchive(Uint8List bytes) {
    final view = ByteData.sublistView(bytes);
    if (bytes.length < 22) {
      throw const FormatException('Datei ist kein gültiges ZIP/StageBook-Archiv.');
    }

    // Locate EOCD signature scanning backward (max comment length 65535)
    final minOffset = (bytes.length - 65557).clamp(0, bytes.length - 22);
    var eocdOffset = -1;
    for (var i = bytes.length - 22; i >= minOffset; i--) {
      if (view.getUint32(i, Endian.little) == 0x06054b50) {
        eocdOffset = i;
        break;
      }
    }
    if (eocdOffset < 0) {
      throw const FormatException(
        'ZIP-Archiv konnte nicht gelesen werden (EOCD-Signatur fehlt).',
      );
    }

    final totalEntries = view.getUint16(eocdOffset + 10, Endian.little);
    final cdOffset = view.getUint32(eocdOffset + 16, Endian.little);
    var pos = cdOffset;
    final result = <String, Uint8List>{};

    for (var i = 0; i < totalEntries; i++) {
      if (pos + 46 > bytes.length ||
          view.getUint32(pos, Endian.little) != 0x02014b50) {
        throw const FormatException('ZIP-Verzeichnis ist beschädigt.');
      }
      final method = view.getUint16(pos + 10, Endian.little);
      final expectedCrc = view.getUint32(pos + 16, Endian.little);
      final compressedSize = view.getUint32(pos + 20, Endian.little);
      final uncompressedSize = view.getUint32(pos + 24, Endian.little);
      final nameLen = view.getUint16(pos + 28, Endian.little);
      final extraLen = view.getUint16(pos + 30, Endian.little);
      final commentLen = view.getUint16(pos + 32, Endian.little);
      final localOffset = view.getUint32(pos + 42, Endian.little);

      final nameStart = pos + 46;
      final nameEnd = nameStart + nameLen;
      if (nameEnd > bytes.length) {
        throw const FormatException('ZIP-Dateiname abgeschnitten.');
      }
      final name = utf8.decode(bytes.sublist(nameStart, nameEnd));
      pos = nameEnd + extraLen + commentLen;

      if (!isSafeEntryPath(name)) {
        throw FormatException('Unsicherer Archiv-Pfad abgelehnt: $name');
      }
      if (name.endsWith('/')) continue;

      if (localOffset + 30 > bytes.length ||
          view.getUint32(localOffset, Endian.little) != 0x04034b50) {
        throw FormatException('Lokaler ZIP-Header fehlt für $name.');
      }
      final localNameLen = view.getUint16(localOffset + 26, Endian.little);
      final localExtraLen = view.getUint16(localOffset + 28, Endian.little);
      final dataStart = localOffset + 30 + localNameLen + localExtraLen;
      final dataEnd = dataStart + compressedSize;
      if (dataEnd > bytes.length) {
        throw FormatException('Archivdaten abgeschnitten für $name.');
      }

      final rawSlice = bytes.sublist(dataStart, dataEnd);
      Uint8List data;
      if (method == 0) {
        data = rawSlice;
      } else if (method == 8) {
        data = Uint8List.fromList(ZLibCodec(raw: true).decode(rawSlice));
      } else {
        throw FormatException(
          'Nicht unterstützte ZIP-Kompression ($method) für $name.',
        );
      }

      if (data.length != uncompressedSize) {
        throw FormatException('Dateigröße stimmt nicht überein für $name.');
      }
      final actualCrc = crc32(data);
      if (actualCrc != expectedCrc) {
        throw FormatException('CRC-32-Prüfsumme fehlerhaft für $name.');
      }

      result[name.replaceAll('\\', '/')] = data;
    }

    return result;
  }

  static final List<int> _crcTable = _buildCrcTable();

  static List<int> _buildCrcTable() {
    final table = List<int>.filled(256, 0);
    for (var i = 0; i < 256; i++) {
      var c = i;
      for (var j = 0; j < 8; j++) {
        c = (c & 1) != 0 ? (0xEDB88320 ^ (c >>> 1)) : (c >>> 1);
      }
      table[i] = c;
    }
    return table;
  }

  static int crc32(List<int> data) {
    var crc = 0xFFFFFFFF;
    for (var i = 0; i < data.length; i++) {
      crc = _crcTable[(crc ^ data[i]) & 0xFF] ^ (crc >>> 8);
    }
    return (crc ^ 0xFFFFFFFF) & 0xFFFFFFFF;
  }
}
