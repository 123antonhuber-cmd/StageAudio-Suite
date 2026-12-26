import 'dart:ffi';
import 'dart:io';

import 'package:ffi/ffi.dart';
import 'package:flutter/foundation.dart';

import '../models/stagebook_models.dart';

// WinMM MIDI Input FFI definitions (Windows x64)
const int _kMimData = 0x3C3;
const int _kCallbackFunction = 0x00030000;
const int _kMidiInCapsSize = 76; // wMid(2) + wPid(2) + vDriverVersion(4) + szPname[32](64) + dwSupport(4)

typedef _MidiInGetNumDevsNative = Uint32 Function();
typedef _MidiInGetNumDevsDart = int Function();

typedef _MidiInGetDevCapsWNative = Uint32 Function(
  IntPtr uDeviceID,
  Pointer<Uint8> pmic,
  Uint32 cbmic,
);
typedef _MidiInGetDevCapsWDart = int Function(
  int uDeviceID,
  Pointer<Uint8> pmic,
  int cbmic,
);

typedef _MidiInProcNative = Void Function(
  IntPtr hMidiIn,
  Uint32 wMsg,
  IntPtr dwInstance,
  IntPtr dwParam1,
  IntPtr dwParam2,
);

typedef _MidiInOpenNative = Uint32 Function(
  Pointer<IntPtr> lphMidiIn,
  Uint32 uDeviceID,
  Pointer<NativeFunction<_MidiInProcNative>> dwCallback,
  IntPtr dwInstance,
  Uint32 fdwOpen,
);
typedef _MidiInOpenDart = int Function(
  Pointer<IntPtr> lphMidiIn,
  int uDeviceID,
  Pointer<NativeFunction<_MidiInProcNative>> dwCallback,
  int dwInstance,
  int fdwOpen,
);

typedef _MidiInHandleNative = Uint32 Function(IntPtr hMidiIn);
typedef _MidiInHandleDart = int Function(int hMidiIn);

/// Decodes a raw WinMM `MIM_DATA` `dwParam1` short MIDI message.
MidiIncomingMessage? decodeRawMidiShortMessage(
  int dwParam1, {
  String portName = '',
}) {
  final status = dwParam1 & 0xFF;
  final data1 = (dwParam1 >> 8) & 0x7F;
  final data2 = (dwParam1 >> 16) & 0x7F;
  final msgType = status & 0xF0;
  final channel = (status & 0x0F) + 1;

  if (msgType == 0xB0) {
    return MidiIncomingMessage(
      type: MidiInTriggerType.controlChange,
      channel: channel,
      number: data1,
      value: data2,
      portName: portName,
    );
  }
  if (msgType == 0x90 && data2 > 0) {
    return MidiIncomingMessage(
      type: MidiInTriggerType.noteOn,
      channel: channel,
      number: data1,
      value: data2,
      portName: portName,
    );
  }
  if (msgType == 0xC0) {
    return MidiIncomingMessage(
      type: MidiInTriggerType.programChange,
      channel: channel,
      number: data1,
      value: 127,
      portName: portName,
    );
  }
  return null;
}

/// Cross-platform MIDI input listener (real WinMM via `dart:ffi` on Windows).
/// Supports listing MIDI input ports, live MIDI Learn, and debounced toggling
/// of the StageBook setlist sidebar.
class MidiInputService extends ChangeNotifier {
  MidiInputService({MidiSidebarTriggerConfig? initialConfig})
      : _config = initialConfig?.copy() ?? MidiSidebarTriggerConfig();

  MidiSidebarTriggerConfig _config;
  MidiSidebarTriggerConfig get config => _config;

  void Function(MidiIncomingMessage msg)? onMessage;
  void Function()? onSidebarToggleTriggered;

  MidiIncomingMessage? _lastMessage;
  MidiIncomingMessage? get lastMessage => _lastMessage;

  List<String> _openPortNames = <String>[];
  List<String> get openPortNames => List<String>.unmodifiable(_openPortNames);

  bool _listening = false;
  bool get isListening => _listening;

  bool _disposed = false;
  DateTime _lastToggleAt = DateTime.fromMillisecondsSinceEpoch(0);

  DynamicLibrary? _winmm;
  _MidiInGetNumDevsDart? _getNumDevs;
  _MidiInGetDevCapsWDart? _getDevCapsW;
  _MidiInOpenDart? _midiInOpen;
  _MidiInHandleDart? _midiInStart;
  _MidiInHandleDart? _midiInStop;
  _MidiInHandleDart? _midiInClose;

  final List<int> _openHandles = <int>[];
  final Map<int, String> _deviceNamesByIndex = <int, String>{};
  NativeCallable<_MidiInProcNative>? _nativeCallback;

  bool _ensureWinMmLoaded() {
    if (!Platform.isWindows) return false;
    if (_winmm != null) return true;
    try {
      final lib = DynamicLibrary.open('winmm.dll');
      _getNumDevs =
          lib.lookupFunction<_MidiInGetNumDevsNative, _MidiInGetNumDevsDart>(
        'midiInGetNumDevs',
      );
      _getDevCapsW = lib.lookupFunction<_MidiInGetDevCapsWNative,
          _MidiInGetDevCapsWDart>('midiInGetDevCapsW');
      _midiInOpen =
          lib.lookupFunction<_MidiInOpenNative, _MidiInOpenDart>('midiInOpen');
      _midiInStart = lib
          .lookupFunction<_MidiInHandleNative, _MidiInHandleDart>('midiInStart');
      _midiInStop = lib
          .lookupFunction<_MidiInHandleNative, _MidiInHandleDart>('midiInStop');
      _midiInClose = lib
          .lookupFunction<_MidiInHandleNative, _MidiInHandleDart>('midiInClose');
      _winmm = lib;
      return true;
    } catch (e) {
      debugPrint('MidiInputService: winmm.dll load failed: $e');
      return false;
    }
  }

  /// Lists all available hardware/virtual MIDI input ports.
  List<String> listInputPorts() {
    if (!_ensureWinMmLoaded()) return const <String>[];
    final ports = <String>[];
    try {
      final count = _getNumDevs!();
      final capsBuf = calloc<Uint8>(_kMidiInCapsSize);
      try {
        for (var i = 0; i < count; i++) {
          final rc = _getDevCapsW!(i, capsBuf, _kMidiInCapsSize);
          if (rc == 0) {
            final namePtr = (capsBuf + 8).cast<Utf16>();
            final name = namePtr.toDartString().trim();
            ports.add(name.isNotEmpty ? name : 'MIDI In #$i');
          }
        }
      } finally {
        calloc.free(capsBuf);
      }
    } catch (e) {
      debugPrint('MidiInputService: listInputPorts failed: $e');
    }
    return ports;
  }

  void _onRawMidiIn(
    int hMidiIn,
    int wMsg,
    int dwInstance,
    int dwParam1,
    int dwParam2,
  ) {
    if (_disposed || wMsg != _kMimData) return;
    final portName = _deviceNamesByIndex[dwInstance] ?? '';
    final msg = decodeRawMidiShortMessage(dwParam1, portName: portName);
    if (msg == null) return;

    _lastMessage = msg;
    onMessage?.call(msg);

    if (_config.enabled && _config.matches(msg)) {
      final now = DateTime.now();
      if (now.difference(_lastToggleAt).inMilliseconds >= 250) {
        _lastToggleAt = now;
        onSidebarToggleTriggered?.call();
      }
    }

    if (!_disposed) {
      notifyListeners();
    }
  }

  /// Opens matching Windows MIDI input ports and starts listening.
  void startListening({String? portFilter}) {
    stopListening();
    if (!_ensureWinMmLoaded()) return;

    final effectiveFilter = (portFilter ?? _config.portName).trim();
    final matchAll = effectiveFilter.isEmpty || effectiveFilter == '*ALL*';

    try {
      final ports = listInputPorts();
      if (ports.isEmpty) return;

      _nativeCallback = NativeCallable<_MidiInProcNative>.listener(_onRawMidiIn);
      final openedNames = <String>[];

      for (var i = 0; i < ports.length; i++) {
        final name = ports[i];
        if (!matchAll && name.toLowerCase() != effectiveFilter.toLowerCase()) {
          continue;
        }
        _deviceNamesByIndex[i] = name;
        final handlePtr = calloc<IntPtr>();
        try {
          final rc = _midiInOpen!(
            handlePtr,
            i,
            _nativeCallback!.nativeFunction,
            i,
            _kCallbackFunction,
          );
          if (rc == 0) {
            final handle = handlePtr.value;
            _midiInStart!(handle);
            _openHandles.add(handle);
            openedNames.add(name);
          } else {
            debugPrint('MidiInputService: midiInOpen("$name") rc=$rc');
          }
        } finally {
          calloc.free(handlePtr);
        }
      }

      _openPortNames = openedNames;
      _listening = _openHandles.isNotEmpty;
      if (!_listening) {
        _nativeCallback?.close();
        _nativeCallback = null;
      }
      if (!_disposed) notifyListeners();
    } catch (e) {
      debugPrint('MidiInputService: startListening failed: $e');
      stopListening();
    }
  }

  void stopListening() {
    if (_winmm != null) {
      for (final handle in _openHandles) {
        try {
          _midiInStop?.call(handle);
        } catch (_) {}
        try {
          _midiInClose?.call(handle);
        } catch (_) {}
      }
    }
    _openHandles.clear();
    _deviceNamesByIndex.clear();
    _openPortNames = <String>[];
    _nativeCallback?.close();
    _nativeCallback = null;
    _listening = false;
    if (!_disposed) notifyListeners();
  }

  void updateConfig(MidiSidebarTriggerConfig newConfig, {bool allowListen = true}) {
    final prevPort = _config.portName;
    final prevEnabled = _config.enabled;
    _config = newConfig.copy();
    if (!allowListen) return;

    if (_config.enabled) {
      if (!_listening || prevPort != _config.portName || !prevEnabled) {
        startListening(portFilter: _config.portName);
      }
    } else if (_listening) {
      stopListening();
    }
  }

  void triggerTestToggle() {
    onSidebarToggleTriggered?.call();
  }

  @override
  void dispose() {
    _disposed = true;
    stopListening();
    super.dispose();
  }
}
