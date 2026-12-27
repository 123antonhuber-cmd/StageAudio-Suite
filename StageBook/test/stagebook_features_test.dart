import 'dart:io';

import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:stagebook/data/stagebook_repository.dart';
import 'package:stagebook/models/stagebook_models.dart';
import 'package:stagebook/ui/theme/stage_theme.dart';

void main() {
  tearDown(() {
    StageParameterRegistry.resetDefaults();
    StageColors.applyPreset(StageThemePreset.stageDark);
  });

  test('liveActiveSongs returns only active non-deleted songs', () async {
    final tmpDir = await Directory.systemTemp.createTemp('stagebook_active_');
    try {
      final repo = StageBookRepository(customRootDir: tmpDir);
      await repo.initialize();

      await repo.upsertSong(Song(id: 's1', title: 'Aktiver Song', active: true));
      await repo.upsertSong(Song(id: 's2', title: 'Archiv Song', active: false));
      await repo.upsertSong(Song(id: 's3', title: 'Gelöschter Song', active: true));
      await repo.softDeleteSong('s3');

      expect(repo.liveActiveSongs.map((s) => s.id), ['s1']);
      expect(repo.activeSongs.map((s) => s.id), ['s1', 's2']);
    } finally {
      if (await tmpDir.exists()) {
        await tmpDir.delete(recursive: true);
      }
    }
  });

  test('MidiCommandStep formats PC blocks in MSB -> LSB -> PC order with device', () {
    const step = MidiCommandStep(
      type: MidiStepType.programChange,
      deviceId: 'dev_fm9',
      deviceName: 'FM9',
      channel: 7,
      bankMsb: 0,
      bankLsb: 2,
      number: 15,
    );

    final text = step.toReadableString();
    expect(text, 'FM9 • Ch7 • MSB:0 / LSB:2 / PC:15');
    expect(text.indexOf('MSB:0'), lessThan(text.indexOf('LSB:2')));
    expect(text.indexOf('LSB:2'), lessThan(text.indexOf('PC:15')));
  });

  test('MidiPreset persists OSC device targeting and lists referenced devices', () {
    final oscPreset = MidiPreset(
      id: 'p_osc',
      name: 'Load Song',
      deviceId: 'osc_sp',
      deviceName: 'StagePlayer Pro',
      oscAddress: '/stageplayer/song',
      oscArg: 'Gianna',
    );
    final restored = MidiPreset.fromJson(oscPreset.toJson());
    expect(restored.deviceId, 'osc_sp');
    expect(restored.deviceName, 'StagePlayer Pro');
    expect(restored.referencedDeviceNames, ['StagePlayer Pro']);
    expect(restored.toSummaryString(), contains('StagePlayer Pro'));
  });

  test('Configurable parameters, themes, and OSC/MIDI devices persist cleanly', () async {
    final tmpDir = await Directory.systemTemp.createTemp('stagebook_params_');
    try {
      final repo = StageBookRepository(customRootDir: tmpDir);
      await repo.initialize();

      await repo.replaceParameterLists(
        singers: [
          ...repo.db.singers,
          NamedColorOption(
            id: 'singer_gast',
            name: 'Gast',
            colorValue: 0xFF22D3EE,
          ),
        ],
        keysOptions: [
          NamedColorOption(
            id: 'keys_moog',
            name: 'Moog Lead',
            colorValue: 0xFFF472B6,
          ),
        ],
      );

      expect(singerColorFor('Gast'), const Color(0xFF22D3EE));
      expect(keysColorFor('Moog Lead'), const Color(0xFFF472B6));

      await repo.upsertMidiDevice(MidiDevice(
        id: 'osc_wing',
        name: 'Behringer WING',
        protocol: DeviceProtocol.osc,
        host: '192.168.1.50',
        port: 2223,
      ));

      final settings = repo.db.settings
        ..themePreset = StageThemePreset.daylightContrast
        ..displayDensity = StageDisplayDensity.compact
        ..emptySheetBackground = EmptySheetBackgroundMode.soundCelebrationLogo
        ..personalNotesFontSizePt = 22.0
        ..personalNotesColorScheme = PersonalNotesColorScheme.cyan;
      await repo.updateSettings(settings);
      expect(StageColors.isLight, isTrue);

      // Default USB-MIDI devices for Wolfi (Keys) and Fuegi (E-Drum) exist
      expect(repo.db.midiDevices['usb_wolfi_keys']?.channel, 1);
      expect(repo.db.midiDevices['usb_wolfi_keys']?.portHint, '');
      expect(repo.db.midiDevices['usb_wolfi_keys']?.users, contains('Wolfi'));
      expect(repo.db.midiDevices['usb_fuegi_edrum']?.channel, 10);
      expect(repo.db.midiDevices['usb_fuegi_edrum']?.portHint, '');
      expect(repo.db.midiDevices['usb_fuegi_edrum']?.users, contains('Fuegi'));

      // Reload from disk and verify persistence
      final reloaded = StageBookRepository(customRootDir: tmpDir);
      await reloaded.initialize();
      expect(reloaded.db.settings.themePreset, StageThemePreset.daylightContrast);
      expect(reloaded.db.settings.displayDensity, StageDisplayDensity.compact);
      expect(
        reloaded.db.settings.emptySheetBackground,
        EmptySheetBackgroundMode.soundCelebrationLogo,
      );
      expect(reloaded.db.settings.personalNotesFontSizePt, 22.0);
      expect(
        reloaded.db.settings.personalNotesColorScheme,
        PersonalNotesColorScheme.cyan,
      );
      expect(
        AppSettings.fromJson({'personalNotesFontSizePt': 99.0})
            .personalNotesFontSizePt,
        36.0,
      );
      expect(
        AppSettings.fromJson({'personalNotesFontSizePt': 4.0})
            .personalNotesFontSizePt,
        10.0,
      );
      expect(reloaded.db.singers.any((s) => s.name == 'Gast'), isTrue);
      expect(reloaded.db.keysOptions.any((k) => k.name == 'Moog Lead'), isTrue);
      expect(reloaded.db.midiDevices['osc_wing']?.isOsc, isTrue);
      expect(reloaded.db.midiDevices['osc_wing']?.port, 2223);

      // Genre auto-discovery from Song.tags + setlist field persistence
      await reloaded.upsertSong(Song(
        id: 's_genre',
        title: 'Discofox Hit',
        tags: ['Fox', 'Party Hits'],
      ));
      expect(reloaded.db.genres.any((g) => g.name == 'Fox'), isTrue);
      expect(reloaded.db.genres.any((g) => g.name == 'Party Hits'), isTrue);
      expect(genreColorFor('Fox'), isNotNull);
      expect(kAllSetlistRowFields, contains('genre'));
      final withGenre = AppSettings(
        userSetlistFields: {
          'toni': ['singer', 'genre', 'guitar'],
        },
      );
      final withGenreRestored = AppSettings.fromJson(withGenre.toJson());
      expect(withGenreRestored.setlistFieldsForUser('toni'),
          ['singer', 'genre', 'guitar']);
    } finally {
      if (await tmpDir.exists()) {
        await tmpDir.delete(recursive: true);
      }
    }
  });
}
