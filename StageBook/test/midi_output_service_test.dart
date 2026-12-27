import 'package:flutter_test/flutter_test.dart';
import 'package:stagebook/models/stagebook_models.dart';
import 'package:stagebook/network/stage_lan_broadcast.dart';
import 'package:stagebook/services/midi_output_service.dart';

void main() {
  group('encodeMidiStepBytes (MSB -> LSB -> PC order)', () {
    test('encodes PC block with MSB, LSB, PC in exact MIDI wire order (0-127)', () {
      const step = MidiCommandStep(
        type: MidiStepType.programChange,
        deviceId: 'dev_motif',
        deviceName: 'Motif Rack',
        channel: 1,
        bankMsb: 63,
        bankLsb: 68,
        number: 93,
      );

      final packets = encodeMidiStepBytes(step, numbering: '0-127');
      expect(packets, [
        [0xB0, 0, 63], // CC 0 = Bank Select MSB
        [0xB0, 32, 68], // CC 32 = Bank Select LSB
        [0xC0, 93], // Program Change 93 on Ch 1
      ]);
    });

    test('converts 1-128 numbering to 0-based MIDI PC byte', () {
      const step = MidiCommandStep(
        type: MidiStepType.programChange,
        deviceId: 'dev_fm9',
        deviceName: 'FM9',
        channel: 7,
        bankLsb: 2,
        number: 1,
      );

      final packets = encodeMidiStepBytes(step, numbering: '1-128');
      expect(packets, [
        [0xB6, 32, 2], // Ch 7 (index 6) LSB = 2
        [0xC6, 0], // PC #1 -> wire byte 0
      ]);
    });

    test('encodes Control Change accurately', () {
      const step = MidiCommandStep(
        type: MidiStepType.controlChange,
        deviceId: 'dev_fm9',
        deviceName: 'FM9',
        channel: 7,
        number: 20,
        value: 3,
      );

      expect(encodeMidiStepBytes(step), [
        [0xB6, 20, 3],
      ]);
    });
  });

  group('MidiOutputService.sendPreset', () {
    test('sends full sequence with device portHint and honors delays', () async {
      final sent = <(List<int>, String)>[];
      final service = MidiOutputService(
        customSender: (bytes, portHint) async {
          sent.add((bytes, portHint));
          return ['WIDI Master'];
        },
      );

      final devices = {
        'dev_fm9': MidiDevice(
          id: 'dev_fm9',
          name: 'FM9',
          channel: 7,
          numbering: '0-127',
          portHint: 'WIDI',
        ),
      };

      final preset = MidiPreset(
        id: 'p1',
        name: 'Rock Lead',
        users: ['toni'],
        steps: const [
          MidiCommandStep(
            type: MidiStepType.programChange,
            deviceId: 'dev_fm9',
            deviceName: 'FM9',
            channel: 7,
            bankMsb: 0,
            bankLsb: 1,
            number: 28,
          ),
          MidiCommandStep(type: MidiStepType.delayMs, delayMs: 10),
          MidiCommandStep(
            type: MidiStepType.controlChange,
            deviceId: 'dev_fm9',
            deviceName: 'FM9',
            channel: 7,
            number: 20,
            value: 2,
          ),
        ],
      );

      final report = await service.sendPreset(preset, devices);
      expect(report.ok, isTrue);
      expect(report.messagesSent, 4);
      expect(report.targetPorts, ['WIDI Master']);
      expect(sent.map((e) => e.$1).toList(), [
        [0xB6, 0, 0],
        [0xB6, 32, 1],
        [0xC6, 28],
        [0xB6, 20, 2],
      ]);
      expect(sent.every((e) => e.$2 == 'WIDI'), isTrue);
    });

    test('skips steps targeting passive (active: false) devices', () async {
      final sent = <List<int>>[];
      final service = MidiOutputService(
        customSender: (bytes, portHint) async {
          sent.add(bytes);
          return ['WIDI Master'];
        },
      );

      final devices = {
        'dev_passive': MidiDevice(
          id: 'dev_passive',
          name: 'FM9 Passive',
          channel: 7,
          active: false,
        ),
        'dev_active': MidiDevice(
          id: 'dev_active',
          name: 'Nord Active',
          channel: 2,
          active: true,
        ),
      };

      final preset = MidiPreset(
        id: 'p2',
        name: 'Mixed Preset',
        users: ['toni'],
        steps: const [
          MidiCommandStep(
            type: MidiStepType.programChange,
            deviceId: 'dev_passive',
            deviceName: 'FM9 Passive',
            channel: 7,
            number: 10,
          ),
          MidiCommandStep(
            type: MidiStepType.controlChange,
            deviceId: 'dev_active',
            deviceName: 'Nord Active',
            channel: 2,
            number: 7,
            value: 100,
          ),
        ],
      );

      final report = await service.sendPreset(preset, devices);
      expect(report.ok, isTrue);
      expect(report.messagesSent, 1);
      expect(report.skippedPassiveDevices, ['FM9 Passive']);
      expect(sent, [
        [0xB1, 7, 100],
      ]);
      expect(report.toUserMessage(), contains('FM9 Passive'));
    });
  });

  group('ipv4Slash24Broadcast', () {
    test('computes /24 broadcast for LAN IPs and skips loopback/link-local', () {
      expect(ipv4Slash24Broadcast('192.168.178.42'), '192.168.178.255');
      expect(ipv4Slash24Broadcast('10.0.1.5'), '10.0.1.255');
      expect(ipv4Slash24Broadcast('127.0.0.1'), isNull);
      expect(ipv4Slash24Broadcast('169.254.12.3'), isNull);
      expect(ipv4Slash24Broadcast('not-an-ip'), isNull);
    });
  });
}
