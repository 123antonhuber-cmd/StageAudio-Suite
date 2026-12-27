import 'package:flutter_test/flutter_test.dart';
import 'package:stagebook/models/stagebook_models.dart';
import 'package:stagebook/services/midi_input_service.dart';

void main() {
  group('MidiSidebarTriggerConfig', () {
    test('matches CC with channel, number, threshold, and port filters', () {
      final cfg = MidiSidebarTriggerConfig(
        enabled: true,
        portName: 'FM9_Widi',
        triggerType: MidiInTriggerType.controlChange,
        channel: 7,
        number: 64,
        minValue: 64,
      );

      expect(
        cfg.matches(const MidiIncomingMessage(
          type: MidiInTriggerType.controlChange,
          channel: 7,
          number: 64,
          value: 127,
          portName: 'FM9_Widi',
        )),
        isTrue,
      );
      // Below minValue
      expect(
        cfg.matches(const MidiIncomingMessage(
          type: MidiInTriggerType.controlChange,
          channel: 7,
          number: 64,
          value: 10,
          portName: 'FM9_Widi',
        )),
        isFalse,
      );
      // Wrong channel
      expect(
        cfg.matches(const MidiIncomingMessage(
          type: MidiInTriggerType.controlChange,
          channel: 1,
          number: 64,
          value: 127,
          portName: 'FM9_Widi',
        )),
        isFalse,
      );
      // Wrong port
      expect(
        cfg.matches(const MidiIncomingMessage(
          type: MidiInTriggerType.controlChange,
          channel: 7,
          number: 64,
          value: 127,
          portName: 'OtherPort',
        )),
        isFalse,
      );
    });

    test('decodes raw WinMM short MIDI messages accurately', () {
      // CC#64 = 127 on Ch 7 (status 0xB6)
      final cc = decodeRawMidiShortMessage(0x007F40B6, portName: 'Test');
      expect(cc, isNotNull);
      expect(cc!.type, MidiInTriggerType.controlChange);
      expect(cc.channel, 7);
      expect(cc.number, 64);
      expect(cc.value, 127);

      // NoteOn 60 vel 0 is NoteOff -> ignored
      final noteOff = decodeRawMidiShortMessage(0x00003C90);
      expect(noteOff, isNull);

      // ProgramChange 5 on Ch 2 (status 0xC1)
      final pc = decodeRawMidiShortMessage(0x000005C1);
      expect(pc, isNotNull);
      expect(pc!.type, MidiInTriggerType.programChange);
      expect(pc.channel, 2);
      expect(pc.number, 5);
    });

    test('AppSettings round-trips sidebarWidth, autoSidebar, and midiSidebarToggle', () {
      final original = AppSettings(
        sidebarWidth: 210.5,
        autoSidebarOnStagePlayerPlay: true,
        midiSidebarToggle: MidiSidebarTriggerConfig(
          enabled: true,
          portName: 'USB Pedal',
          triggerType: MidiInTriggerType.noteOn,
          channel: 10,
          number: 36,
          minValue: 1,
        ),
      );
      final restored = AppSettings.fromJson(original.toJson());
      expect(restored.sidebarWidth, 210.5);
      expect(restored.autoSidebarOnStagePlayerPlay, isTrue);
      expect(restored.midiSidebarToggle.enabled, isTrue);
      expect(restored.midiSidebarToggle.portName, 'USB Pedal');
      expect(restored.midiSidebarToggle.triggerType, MidiInTriggerType.noteOn);
      expect(restored.midiSidebarToggle.channel, 10);
      expect(restored.midiSidebarToggle.number, 36);
    });

    test('AppSettings round-trips defaultSongDurationSec and per-user setlist fields', () {
      expect(defaultSetlistFieldsForUser('toni'), contains('guitar'));
      expect(defaultSetlistFieldsForUser('Bianca'), isNot(contains('guitar')));
      expect(defaultSetlistFieldsForUser('Wolfi'), contains('keys'));

      final original = AppSettings(
        defaultSongDurationSec: 210,
        targetSetDurationMin: 50,
        userSetlistFields: {
          'toni': ['singer', 'guitar', 'duration'],
          'Bianca': ['singer', 'key'],
        },
      );
      final restored = AppSettings.fromJson(original.toJson());
      expect(restored.defaultSongDurationSec, 210);
      expect(restored.targetSetDurationMin, 50);
      expect(restored.setlistFieldsForUser('toni'), ['singer', 'guitar', 'duration']);
      expect(restored.setlistFieldsForUser('Bianca'), ['singer', 'key']);
      // Unconfigured user falls back to defaults
      expect(restored.setlistFieldsForUser('Wolfi'), contains('keys'));
    });

    test('AppSettings round-trips per-user SP and MIDI-In sidebar triggers independently', () {
      final original = AppSettings(
        activeUserId: 'toni',
        userAutoSidebarOnStagePlayerPlay: {
          'toni': true,
          'Fuegi': false,
          'Wolfi': true,
        },
        userMidiSidebarToggle: {
          'toni': MidiSidebarTriggerConfig(
            enabled: true,
            portName: 'FM9',
            triggerType: MidiInTriggerType.controlChange,
            channel: 7,
            number: 64,
            minValue: 64,
          ),
          'Fuegi': MidiSidebarTriggerConfig(
            enabled: true,
            portName: 'E-Drum',
            triggerType: MidiInTriggerType.noteOn,
            channel: 10,
            number: 42,
            minValue: 1,
          ),
        },
      );

      final restored = AppSettings.fromJson(original.toJson());
      // Per-user isolation
      expect(restored.autoSidebarOnStagePlayerPlayForUser('toni'), isTrue);
      expect(restored.autoSidebarOnStagePlayerPlayForUser('Fuegi'), isFalse);
      expect(restored.autoSidebarOnStagePlayerPlayForUser('Wolfi'), isTrue);
      expect(restored.autoSidebarOnStagePlayerPlayForUser('Bianca'), isFalse);

      // Case-insensitive lookup
      expect(restored.autoSidebarOnStagePlayerPlayForUser('TONI'), isTrue);
      expect(restored.midiSidebarToggleForUser('TONI').portName, 'FM9');
      expect(restored.midiSidebarToggleForUser('TONI').channel, 7);

      expect(restored.midiSidebarToggleForUser('Fuegi').enabled, isTrue);
      expect(restored.midiSidebarToggleForUser('Fuegi').portName, 'E-Drum');
      expect(restored.midiSidebarToggleForUser('Fuegi').number, 42);
      expect(restored.midiSidebarToggleForUser('Wolfi').enabled, isFalse);
    });

    test('Legacy global SP/MIDI sidebar trigger JSON falls back only to activeUserId', () {
      final legacy = AppSettings.fromJson({
        'activeUserId': 'toni',
        'autoSidebarOnStagePlayerPlay': true,
        'midiSidebarToggle': {
          'enabled': true,
          'portName': 'LegacyPedal',
          'triggerType': 'controlChange',
          'channel': 1,
          'number': 65,
          'minValue': 64,
        },
      });

      expect(legacy.autoSidebarOnStagePlayerPlayForUser('toni'), isTrue);
      expect(legacy.autoSidebarOnStagePlayerPlayForUser('TONI'), isTrue);
      expect(legacy.autoSidebarOnStagePlayerPlayForUser('Wolfi'), isFalse);

      expect(legacy.midiSidebarToggleForUser('toni').enabled, isTrue);
      expect(legacy.midiSidebarToggleForUser('toni').portName, 'LegacyPedal');
      expect(legacy.midiSidebarToggleForUser('Wolfi').enabled, isFalse);
    });
  });
}
