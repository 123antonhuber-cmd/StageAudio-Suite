import 'dart:io';

import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';

import '../models/stagebook_models.dart';
import 'midi_input_service.dart';

/// Encodes a single [MidiCommandStep] into raw MIDI 1.0 byte messages in
/// standard transmission order:
/// - Program Change: Bank Select MSB (CC 0) -> Bank Select LSB (CC 32) -> PC
/// - Control Change: CC #number = value
/// - Delay: empty list (handled asynchronously by [MidiOutputService])
///
/// When [numbering] is `'1-128'` and `step.number >= 1`, the PC number is
/// converted to 0-based MIDI wire format (`number - 1`).
List<List<int>> encodeMidiStepBytes(
  MidiCommandStep step, {
  String numbering = '0-127',
}) {
  if (step.type == MidiStepType.delayMs) {
    return const <List<int>>[];
  }
  final ch0 = (step.channel - 1).clamp(0, 15);

  switch (step.type) {
    case MidiStepType.bankMsb:
      return [
        [0xB0 | ch0, 0, step.value.clamp(0, 127)],
      ];
    case MidiStepType.bankLsb:
      return [
        [0xB0 | ch0, 32, step.value.clamp(0, 127)],
      ];
    case MidiStepType.programChange:
      final packets = <List<int>>[];
      if (step.bankMsb != null) {
        packets.add([0xB0 | ch0, 0, step.bankMsb!.clamp(0, 127)]);
      }
      if (step.bankLsb != null) {
        packets.add([0xB0 | ch0, 32, step.bankLsb!.clamp(0, 127)]);
      }
      final rawPc = (numbering == '1-128' && step.number >= 1)
          ? (step.number - 1)
          : step.number;
      packets.add([0xC0 | ch0, rawPc.clamp(0, 127)]);
      return packets;
    case MidiStepType.controlChange:
      return [
        [0xB0 | ch0, step.number.clamp(0, 127), step.value.clamp(0, 127)],
      ];
    case MidiStepType.delayMs:
      return const <List<int>>[];
  }
}

class MidiSendReport {
  const MidiSendReport({
    required this.messagesSent,
    required this.targetPorts,
    this.skippedPassiveDevices = const <String>[],
    this.error = '',
  });

  final int messagesSent;
  final List<String> targetPorts;
  final List<String> skippedPassiveDevices;
  final String error;

  bool get ok => messagesSent > 0 && error.isEmpty;

  String toUserMessage() {
    if (error.isNotEmpty) return error;
    if (messagesSent == 0) {
      if (skippedPassiveDevices.isNotEmpty) {
        return 'Übersprungen (Passiv): ${skippedPassiveDevices.join(', ')}.';
      }
      return 'Kein passender MIDI-Ausgangsport gefunden (Gerät/CME WIDI verbinden).';
    }
    final portsText =
        targetPorts.isNotEmpty ? ' → ${targetPorts.join(', ')}' : '';
    final skippedText = skippedPassiveDevices.isNotEmpty
        ? ' (Passiv übersprungen: ${skippedPassiveDevices.join(', ')})'
        : '';
    return '$messagesSent MIDI-Befehl(e) gesendet$portsText.$skippedText';
  }
}

/// Cross-platform MIDI output & Bluetooth-MIDI (CME WIDI) pairing service.
/// Uses native CoreMIDI on macOS & iPadOS via `de.stageaudio.stagebook/midi`.
class MidiOutputService {
  MidiOutputService({
    Future<List<String>> Function(List<int> bytes, String portHint)? customSender,
  }) : _customSender = customSender;

  final Future<List<String>> Function(List<int> bytes, String portHint)?
      _customSender;

  bool get isSupported =>
      _customSender != null || (!kIsWeb && (Platform.isMacOS || Platform.isIOS));

  Future<List<String>> listOutputPorts() async {
    if (!isSupported || _customSender != null) return const <String>[];
    try {
      final raw = await kStageBookMidiMethodChannel
          .invokeListMethod<dynamic>('listOutputPorts');
      return (raw ?? const <dynamic>[]).map((e) => e.toString()).toList();
    } on MissingPluginException {
      return const <String>[];
    } catch (e) {
      debugPrint('MidiOutputService: listOutputPorts failed: $e');
      return const <String>[];
    }
  }

  /// Opens the native Bluetooth-MIDI pairing UI (CABTMIDICentralViewController on iPadOS,
  /// Audio MIDI Setup on macOS) for connecting CME WIDI adapters.
  Future<String> openBluetoothMidiPicker() async {
    if (kIsWeb || (!Platform.isMacOS && !Platform.isIOS)) {
      return 'Bluetooth-MIDI-Dialog ist unter macOS und iPadOS verfügbar.';
    }
    try {
      final raw = await kStageBookMidiMethodChannel
          .invokeMapMethod<String, dynamic>('openBluetoothMidiPicker');
      return raw?['message']?.toString() ?? 'Bluetooth-MIDI geöffnet.';
    } on MissingPluginException {
      return 'CoreMIDI-Bridge ist in dieser Umgebung nicht verfügbar.';
    } catch (e) {
      return 'Bluetooth-MIDI-Dialog fehlgeschlagen: $e';
    }
  }

  Future<List<String>> _sendRawBytes(List<int> bytes, String portHint) async {
    if (_customSender != null) {
      return _customSender(bytes, portHint);
    }
    if (!isSupported) return const <String>[];
    try {
      final resp = await kStageBookMidiMethodChannel
          .invokeMapMethod<String, dynamic>('sendMidiBytes', {
        'portHint': portHint,
        'bytes': bytes,
      });
      final ports = (resp?['ports'] as List<dynamic>?)
              ?.map((e) => e.toString())
              .toList() ??
          const <String>[];
      return ports;
    } on MissingPluginException {
      return const <String>[];
    } catch (e) {
      debugPrint('MidiOutputService: sendMidiBytes failed: $e');
      return const <String>[];
    }
  }

  /// Executes all MIDI steps of [preset] in exact order, honoring delays,
  /// target device port hints, and device 0-127 vs 1-128 numbering.
  Future<MidiSendReport> sendPreset(
    MidiPreset preset,
    Map<String, MidiDevice> devicesById,
  ) async {
    if (preset.steps.isEmpty) {
      return const MidiSendReport(
        messagesSent: 0,
        targetPorts: <String>[],
        error: 'Dieses Preset enthält keine MIDI-Befehle.',
      );
    }
    if (!isSupported) {
      return const MidiSendReport(
        messagesSent: 0,
        targetPorts: <String>[],
        error: 'MIDI-Out wird aktuell unter macOS & iPadOS (CoreMIDI) unterstützt.',
      );
    }

    var sentMessages = 0;
    final usedPorts = <String>{};
    final skippedPassive = <String>{};

    for (final step in preset.steps) {
      if (step.type == MidiStepType.delayMs) {
        if (step.delayMs > 0) {
          await Future<void>.delayed(Duration(milliseconds: step.delayMs));
        }
        continue;
      }

      final dev = devicesById[step.deviceId];
      if (dev != null && !dev.active) {
        skippedPassive.add(dev.name.isNotEmpty ? dev.name : dev.id);
        continue;
      }
      final numbering = dev?.numbering ?? '0-127';
      final portHint = dev?.portHint.trim() ?? '';
      final packets = encodeMidiStepBytes(step, numbering: numbering);

      for (final bytes in packets) {
        final ports = await _sendRawBytes(bytes, portHint);
        if (ports.isNotEmpty) {
          sentMessages += 1;
          usedPorts.addAll(ports);
        }
      }
    }

    return MidiSendReport(
      messagesSent: sentMessages,
      targetPorts: usedPorts.toList(),
      skippedPassiveDevices: skippedPassive.toList(),
    );
  }

  /// Sends all active MIDI-only presets assigned to [userId] for [song].
  Future<MidiSendReport> sendPresetsForSong(
    Song song,
    String userId,
    StageBookDatabase db,
  ) async {
    final presets = song.midiPresetIds
        .map((id) => db.midiPresets[id])
        .whereType<MidiPreset>()
        .where((p) => p.active && !p.isOscPreset && p.appliesToUser(userId))
        .toList();
    if (presets.isEmpty) {
      return const MidiSendReport(messagesSent: 0, targetPorts: <String>[]);
    }

    var totalSent = 0;
    final usedPorts = <String>{};
    final skippedPassive = <String>{};
    for (final preset in presets) {
      final report = await sendPreset(preset, db.midiDevices);
      totalSent += report.messagesSent;
      usedPorts.addAll(report.targetPorts);
      skippedPassive.addAll(report.skippedPassiveDevices);
    }
    return MidiSendReport(
      messagesSent: totalSent,
      targetPorts: usedPorts.toList(),
      skippedPassiveDevices: skippedPassive.toList(),
    );
  }
}
