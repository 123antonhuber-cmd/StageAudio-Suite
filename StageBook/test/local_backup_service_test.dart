import 'dart:io';
import 'dart:typed_data';

import 'package:flutter_test/flutter_test.dart';
import 'package:path/path.dart' as p;
import 'package:stagebook/data/stagebook_repository.dart';
import 'package:stagebook/models/stagebook_models.dart';
import 'package:stagebook/services/local_backup_service.dart';

void main() {
  group('LocalBackupService ZIP & Restore', () {
    test('encodes and decodes binary assets with CRC-32 intact', () {
      final binary = Uint8List.fromList(List<int>.generate(2048, (i) => i % 251));
      final input = <String, Uint8List>{
        'manifest.json': Uint8List.fromList('{"ok":true}'.codeUnits),
        'assets/sample_äöü.bin': binary,
      };
      final archive = LocalBackupService.encodeZipArchive(input);
      final decoded = LocalBackupService.decodeZipArchive(archive);

      expect(decoded.keys.toSet(), input.keys.toSet());
      expect(decoded['manifest.json'], input['manifest.json']);
      expect(decoded['assets/sample_äöü.bin'], binary);
    });

    test('rejects path traversal entries in ZIP archive', () {
      expect(LocalBackupService.isSafeEntryPath('../evil.json'), isFalse);
      expect(LocalBackupService.isSafeEntryPath('assets/../../evil'), isFalse);
      expect(LocalBackupService.isSafeEntryPath('/etc/passwd'), isFalse);
      expect(LocalBackupService.isSafeEntryPath('C:\\Windows\\win.ini'), isFalse);
      expect(LocalBackupService.isSafeEntryPath('assets/abc.pdf'), isTrue);
      expect(
        () => LocalBackupService.encodeZipArchive({
          '../escape.txt': Uint8List.fromList([1, 2, 3]),
        }),
        throwsFormatException,
      );
    });

    test('round-trips full StageBook repository including assets', () async {
      final srcDir = await Directory.systemTemp.createTemp('sb_bak_src_');
      final dstDir = await Directory.systemTemp.createTemp('sb_bak_dst_');
      addTearDown(() async {
        if (await srcDir.exists()) await srcDir.delete(recursive: true);
        if (await dstDir.exists()) await dstDir.delete(recursive: true);
      });

      final srcRepo = StageBookRepository(customRootDir: srcDir);
      await srcRepo.initialize();
      srcRepo.db.settings.emptySheetBackground =
          EmptySheetBackgroundMode.soundCelebrationLogo;
      final song = Song(id: 's1', title: 'Test Song', artist: 'Test Band');
      await srcRepo.upsertSong(song);

      final fakePdf = File(p.join(srcDir.path, 'temp.pdf'));
      await fakePdf.writeAsBytes([0x25, 0x50, 0x44, 0x46, 0x2D, 0x31, 0x2E, 0x34]);
      await srcRepo.attachDocumentToSong(
        song: song,
        sourceFile: fakePdf,
        displayName: 'Lead Sheet',
        users: ['toni'],
      );

      final bytes = await LocalBackupService.buildBackupBytes(srcRepo);
      final archiveFile = File(p.join(srcDir.path, 'backup.stagebook'));
      await archiveFile.writeAsBytes(bytes);

      final dstRepo = StageBookRepository(customRootDir: dstDir);
      await dstRepo.initialize();
      final report =
          await LocalBackupService.restoreFromFile(archiveFile, dstRepo);

      expect(report.songCount, 1);
      expect(report.documentCount, 1);
      expect(report.restoredAssetCount, 1);
      expect(dstRepo.db.songs['s1']?.title, 'Test Song');
      expect(
        dstRepo.db.settings.emptySheetBackground,
        EmptySheetBackgroundMode.soundCelebrationLogo,
      );
      final restoredDoc = dstRepo.db.documents.values.first;
      expect(dstRepo.resolveAssetFile(restoredDoc), isNotNull);
    });
  });
}
