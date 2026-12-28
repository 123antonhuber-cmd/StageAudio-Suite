import 'dart:async';
import 'dart:ffi';
import 'dart:io';

import 'package:ffi/ffi.dart';
import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';

import '../models/stagebook_models.dart';

const MethodChannel kStageBookMidiMethodChannel =
    MethodChannel('de.stageaudio.stagebook/midi');
const EventChannel kStageBookMidiEventChannel =
    EventChannel('de.stageaudio.stagebook/midi_events');

// WinMM MIDI Input FFI definitions (Windows x64)
const int _kMimData = 0x3C3;
const int _kCallbackFunction = 0x00030000;
const int _kMidiInCapsSize =
    76; // wMid(2) + wPid(2) + vDriverVersion(4) + szPname[32](64) + dwSupport(4)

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

/// Cross-platform MIDI input listener:
/// - **macOS & iPadOS**: native CoreMIDI + Bluetooth-MIDI (CME WIDI) via PlatformChannel
/// - **Windows**: native WinMM via `dart:ffi`
/// Supports listing MIDI input ports, live MIDI Learn, and debounced toggling
/// of the StageBook setlist sidebar.
class MidiInputService extends ChangeNotifier {
  MidiInputService({
    MidiSidebarTriggerConfig? initialConfig,
    MidiSidebarTriggerConfig? initialPageNextConfig,
    MidiSidebarTriggerConfig? initialPagePrevConfig,
  })  : _config = initialConfig?.copy() ?? MidiSidebarTriggerConfig(),
        _pageNextConfig =
            initialPageNextConfig?.copy() ?? MidiSidebarTriggerConfig(number: 66),
        _pagePrevConfig =
            initialPagePrevConfig?.copy() ?? MidiSidebarTriggerConfig(number: 67);

  MidiSidebarTriggerConfig _config;
  MidiSidebarTriggerConfig _pageNextConfig;
  MidiSidebarTriggerConfig _pagePrevConfig;
  MidiSidebarTriggerConfig get config => _config;
  MidiSidebarTriggerConfig get pageNextConfig => _pageNextConfig;
  MidiSidebarTriggerConfig get pagePrevConfig => _pagePrevConfig;

  void Function(MidiIncomingMessage msg)? onMessage;
  void Function()? onSidebarToggleTriggered;
  VoidCallback? onPageNextTriggered;
  VoidCallback? onPagePrevTriggered;
  void Function()? onPortsChanged;

  MidiIncomingMessage? _lastMessage;
  MidiIncomingMessage? get lastMessage => _lastMessage;

  List<String> _openPortNames = <String>[];
  List<String> get openPortNames => List<String>.unmodifiable(_openPortNames);

  List<String> _cachedAppleInputPorts = <String>[];

  bool _listening = false;
  bool get isListening => _listening;

  bool _disposed = false;
  DateTime _lastToggleAt = DateTime.fromMillisecondsSinceEpoch(0);
  DateTime _lastPageNextAt = DateTime.fromMillisecondsSinceEpoch(0);
  DateTime _lastPagePrevAt = DateTime.fromMillisecondsSinceEpoch(0);

  // Apple CoreMIDI EventChannel subscription
  StreamSubscription<dynamic>? _appleEventSub;

  // Windows WinMM FFI handles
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

  bool get _isAppleCoreMidi => !kIsWeb && (Platform.isMacOS || Platform.isIOS);

  bool _ensureWinMmLoaded() {
    if (kIsWeb || !Platform.isWindows) return false;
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

  /// Synchronously lists cached/available MIDI input ports.
  /// Call [refreshInputPorts] on macOS/iPadOS to query live CoreMIDI endpoints.
  List<String> listInputPorts() {
    if (_isAppleCoreMidi) {
      return List<String>.unmodifiable(_cachedAppleInputPorts);
    }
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

  /// Queries live MIDI input ports asynchronously (CoreMIDI on macOS/iPadOS, WinMM on Windows).
  Future<List<String>> refreshInputPorts() async {
    if (!_isAppleCoreMidi) {
      return listInputPorts();
    }
    try {
      final raw = await kStageBookMidiMethodChannel
          .invokeListMethod<dynamic>('listInputPorts');
      _cachedAppleInputPorts =
          (raw ?? const <dynamic>[]).map((e) => e.toString()).toList();
      if (!_disposed) notifyListeners();
      return List<String>.unmodifiable(_cachedAppleInputPorts);
    } on MissingPluginException {
      return const <String>[];
    } catch (e) {
      debugPrint('MidiInputService: CoreMIDI listInputPorts failed: $e');
      return List<String>.unmodifiable(_cachedAppleInputPorts);
    }
  }

  void _handleDecodedMessage(MidiIncomingMessage msg) {
    if (_disposed) return;
    _lastMessage = msg;
    onMessage?.call(msg);

    if (_config.enabled && _config.matches(msg)) {
      final now = DateTime.now();
      if (now.difference(_lastToggleAt).inMilliseconds >= 250) {
        _lastToggleAt = now;
        onSidebarToggleTriggered?.call();
      }
    }
    if (_pageNextConfig.enabled && _pageNextConfig.matches(msg)) {
      final now = DateTime.now();
      if (now.difference(_lastPageNextAt).inMilliseconds >= 250) {
        _lastPageNextAt = now;
        onPageNextTriggered?.call();
      }
    }
    if (_pagePrevConfig.enabled && _pagePrevConfig.matches(msg)) {
      final now = DateTime.now();
      if (now.difference(_lastPagePrevAt).inMilliseconds >= 250) {
        _lastPagePrevAt = now;
        onPagePrevTriggered?.call();
      }
    }

    if (!_disposed) {
      notifyListeners();
    }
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
    if (msg != null) {
      _handleDecodedMessage(msg);
    }
  }

  void _ensureAppleEventStream() {
    if (_appleEventSub != null || !_isAppleCoreMidi) return;
    try {
      _appleEventSub = kStageBookMidiEventChannel.receiveBroadcastStream().listen(
        (dynamic event) {
          if (_disposed || event is! Map) return;
          final kind = event['kind']?.toString() ?? '';
          if (kind == 'ports_changed') {
            refreshInputPorts();
            onPortsChanged?.call();
            return;
          }
          if (kind == 'midi') {
            final typeStr = event['type']?.toString() ?? '';
            MidiInTriggerType? type;
            if (typeStr == 'controlChange') {
              type = MidiInTriggerType.controlChange;
            } else if (typeStr == 'noteOn') {
              type = MidiInTriggerType.noteOn;
            } else if (typeStr == 'programChange') {
              type = MidiInTriggerType.programChange;
            }
            if (type == null) return;
            _handleDecodedMessage(MidiIncomingMessage(
              type: type,
              channel: (event['channel'] as num?)?.toInt() ?? 1,
              number: (event['number'] as num?)?.toInt() ?? 0,
              value: (event['value'] as num?)?.toInt() ?? 0,
              portName: event['portName']?.toString() ?? '',
            ));
          }
        },
        onError: (Object err) {
          debugPrint('MidiInputService: CoreMIDI event stream error: $err');
        },
        cancelOnError: false,
      );
    } catch (e) {
      debugPrint('MidiInputService: failed to attach CoreMIDI stream: $e');
    }
  }

  /// Opens matching MIDI input ports and starts listening (CoreMIDI or WinMM).
  void startListening({String? portFilter}) {
    stopListening();
    final effectiveFilter = (portFilter ?? _config.portName).trim();

    if (_isAppleCoreMidi) {
      _ensureAppleEventStream();
      _listening = true;
      kStageBookMidiMethodChannel
          .invokeListMethod<dynamic>('startListening', {
        'portFilter': effectiveFilter.isEmpty ? '*ALL*' : effectiveFilter,
      }).then((opened) {
        if (_disposed) return;
        _openPortNames =
            (opened ?? const <dynamic>[]).map((e) => e.toString()).toList();
        refreshInputPorts();
        notifyListeners();
      }).catchError((Object e) {
        if (!_disposed) {
          _listening = false;
          debugPrint('MidiInputService: CoreMIDI startListening failed: $e');
          notifyListeners();
        }
      });
      return;
    }

    if (!_ensureWinMmLoaded()) return;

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
    if (_isAppleCoreMidi) {
      if (_listening) {
        kStageBookMidiMethodChannel
            .invokeMethod<dynamic>('stopListening')
            .catchError((_) {});
      }
      _openPortNames = <String>[];
      _listening = false;
      if (!_disposed) notifyListeners();
      return;
    }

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

  String _combinedPortFilter() {
    final activePorts = <String>{};
    for (final cfg in [_config, _pageNextConfig, _pagePrevConfig]) {
      if (!cfg.enabled) continue;
      final p = cfg.portName.trim();
      if (p.isEmpty || p == '*ALL*') return '*ALL*';
      activePorts.add(p);
    }
    if (activePorts.length == 1) return activePorts.first;
    return '*ALL*';
  }

  void updateTriggers({
    required MidiSidebarTriggerConfig sidebar,
    required MidiSidebarTriggerConfig pageNext,
    required MidiSidebarTriggerConfig pagePrev,
    bool allowListen = true,
  }) {
    final prevCombined = _combinedPortFilter();
    final prevAnyEnabled =
        _config.enabled || _pageNextConfig.enabled || _pagePrevConfig.enabled;
    _config = sidebar.copy();
    _pageNextConfig = pageNext.copy();
    _pagePrevConfig = pagePrev.copy();
    if (!allowListen) return;

    final anyEnabled =
        _config.enabled || _pageNextConfig.enabled || _pagePrevConfig.enabled;
    final nextCombined = _combinedPortFilter();
    if (anyEnabled) {
      if (!_listening || nextCombined != prevCombined || !prevAnyEnabled) {
        startListening(portFilter: nextCombined);
      }
    } else if (_listening) {
      stopListening();
    }
  }

  void updateConfig(MidiSidebarTriggerConfig newConfig, {bool allowListen = true}) {
    updateTriggers(
      sidebar: newConfig,
      pageNext: _pageNextConfig,
      pagePrev: _pagePrevConfig,
      allowListen: allowListen,
    );
  }

  void triggerTestToggle() {
    onSidebarToggleTriggered?.call();
  }

  void triggerTestPageNext() {
    onPageNextTriggered?.call();
  }

  void triggerTestPagePrev() {
    onPagePrevTriggered?.call();
  }

  @override
  void dispose() {
    _disposed = true;
    _appleEventSub?.cancel();
    _appleEventSub = null;
    stopListening();
    super.dispose();
  }
}
