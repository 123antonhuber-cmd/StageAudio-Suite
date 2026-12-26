import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:flutter/foundation.dart';
import 'package:http/http.dart' as http;
import 'package:web_socket_channel/web_socket_channel.dart';

import 'osc_encoder.dart';

class StagePlayerStatus {
  const StagePlayerStatus({
    this.connected = false,
    this.loadedSongTitle = '',
    this.loadedSongFolder = '',
    this.programNumber = 0,
    this.playing = false,
    this.positionSec = 0.0,
    this.durationSec = 0.0,
    this.remainingSec = 0.0,
    this.stopArmSec = 0.0,
    this.cpuPercent = 0.0,
    this.xruns = 0,
    this.limiterActive = false,
    this.clipLatched = false,
    this.havarieTrackLoaded = false,
    this.havarieActive = false,
    this.activePlaylistName = '',
    this.lastNotice = '',
    this.lastError = '',
    this.librarySongNames = const <String>[],
  });

  final bool connected;
  final String loadedSongTitle;
  final String loadedSongFolder;
  final int programNumber;
  final bool playing;
  final double positionSec;
  final double durationSec;
  final double remainingSec;
  final double stopArmSec;
  final double cpuPercent;
  final int xruns;
  final bool limiterActive;
  final bool clipLatched;
  final bool havarieTrackLoaded;
  final bool havarieActive;
  final String activePlaylistName;
  final String lastNotice;
  final String lastError;
  final List<String> librarySongNames;

  bool get hasSongLoaded =>
      loadedSongTitle.isNotEmpty &&
      loadedSongTitle.toLowerCase() != 'kein song geladen';

  bool matchesSongName(String expectedName) {
    if (!connected || !hasSongLoaded || expectedName.trim().isEmpty) {
      return false;
    }
    final exp = expectedName.trim().toLowerCase();
    final title = loadedSongTitle.trim().toLowerCase();
    final folder = loadedSongFolder.trim().toLowerCase();
    return title == exp ||
        folder == exp ||
        title.contains(exp) ||
        folder.contains(exp);
  }

  StagePlayerStatus copyWith({
    bool? connected,
    String? loadedSongTitle,
    String? loadedSongFolder,
    int? programNumber,
    bool? playing,
    double? positionSec,
    double? durationSec,
    double? remainingSec,
    double? stopArmSec,
    double? cpuPercent,
    int? xruns,
    bool? limiterActive,
    bool? clipLatched,
    bool? havarieTrackLoaded,
    bool? havarieActive,
    String? activePlaylistName,
    String? lastNotice,
    String? lastError,
    List<String>? librarySongNames,
  }) {
    return StagePlayerStatus(
      connected: connected ?? this.connected,
      loadedSongTitle: loadedSongTitle ?? this.loadedSongTitle,
      loadedSongFolder: loadedSongFolder ?? this.loadedSongFolder,
      programNumber: programNumber ?? this.programNumber,
      playing: playing ?? this.playing,
      positionSec: positionSec ?? this.positionSec,
      durationSec: durationSec ?? this.durationSec,
      remainingSec: remainingSec ?? this.remainingSec,
      stopArmSec: stopArmSec ?? this.stopArmSec,
      cpuPercent: cpuPercent ?? this.cpuPercent,
      xruns: xruns ?? this.xruns,
      limiterActive: limiterActive ?? this.limiterActive,
      clipLatched: clipLatched ?? this.clipLatched,
      havarieTrackLoaded: havarieTrackLoaded ?? this.havarieTrackLoaded,
      havarieActive: havarieActive ?? this.havarieActive,
      activePlaylistName: activePlaylistName ?? this.activePlaylistName,
      lastNotice: lastNotice ?? this.lastNotice,
      lastError: lastError ?? this.lastError,
      librarySongNames: librarySongNames ?? this.librarySongNames,
    );
  }
}

/// 2-way client for StagePlayer Pro:
/// - Outgoing UDP-OSC 1.0 (:9000) -> `/stageplayer/song`, `/stageplayer/startstop`, `/stageplayer/havarie`
/// - Incoming HTTP `/api/state` & WebSocket `/ws` (:8080) -> live song state & 25 Hz telemetry
class StagePlayerClient extends ChangeNotifier {
  StagePlayerClient({
    this.host = '127.0.0.1',
    this.oscPort = 9000,
    this.webPort = 8080,
  });

  String host;
  int oscPort;
  int webPort;

  StagePlayerStatus _status = const StagePlayerStatus();
  StagePlayerStatus get status => _status;

  WebSocketChannel? _wsChannel;
  StreamSubscription<dynamic>? _wsSub;
  Timer? _reconnectTimer;
  bool _running = false;
  bool _disposed = false;

  void configure({
    required String host,
    required int oscPort,
    required int webPort,
  }) {
    final changed =
        this.host != host || this.oscPort != oscPort || this.webPort != webPort;
    this.host = host.trim().isEmpty ? '127.0.0.1' : host.trim();
    this.oscPort = oscPort;
    this.webPort = webPort;
    if (changed && _running) {
      restart();
    }
  }

  void start() {
    if (_running) return;
    _running = true;
    _connectWebSocket();
  }

  void stop() {
    _running = false;
    _reconnectTimer?.cancel();
    _reconnectTimer = null;
    _wsSub?.cancel();
    _wsSub = null;
    _wsChannel?.sink.close();
    _wsChannel = null;
    if (_status.connected) {
      _status = _status.copyWith(connected: false);
      if (!_disposed) notifyListeners();
    }
  }

  void restart() {
    stop();
    start();
  }

  void _scheduleReconnect() {
    if (!_running || _disposed) return;
    _reconnectTimer?.cancel();
    _reconnectTimer = Timer(const Duration(seconds: 2), () {
      if (_running && !_disposed) {
        _connectWebSocket();
      }
    });
  }

  Future<void> _connectWebSocket() async {
    _wsSub?.cancel();
    _wsChannel?.sink.close();
    final uri = Uri.parse('ws://$host:$webPort/ws');
    try {
      final channel = WebSocketChannel.connect(uri);
      _wsChannel = channel;
      await channel.ready.timeout(const Duration(seconds: 3));
      if (!_running || _disposed) {
        channel.sink.close();
        return;
      }
      _status = _status.copyWith(connected: true, lastError: '');
      notifyListeners();

      _wsSub = channel.stream.listen(
        (dynamic data) {
          if (data is String) {
            _handleIncomingJson(data);
          }
        },
        onError: (Object err) {
          _status = _status.copyWith(connected: false, lastError: err.toString());
          if (!_disposed) notifyListeners();
          _scheduleReconnect();
        },
        onDone: () {
          _status = _status.copyWith(connected: false);
          if (!_disposed) notifyListeners();
          _scheduleReconnect();
        },
      );
    } catch (e) {
      _status = _status.copyWith(connected: false, lastError: e.toString());
      if (!_disposed) notifyListeners();
      _scheduleReconnect();
    }
  }

  /// Exposed for unit tests to verify JSON state/telemetry parsing.
  @visibleForTesting
  void applyJsonForTest(String raw) => _handleIncomingJson(raw);

  void _handleIncomingJson(String raw) {
    try {
      final obj = jsonDecode(raw);
      if (obj is! Map<String, dynamic>) return;
      final type = obj['type']?.toString() ?? '';

      if (type == 'telemetry') {
        _status = _status.copyWith(
          connected: true,
          positionSec: (obj['pos'] as num?)?.toDouble() ?? _status.positionSec,
          remainingSec: (obj['rem'] as num?)?.toDouble() ?? _status.remainingSec,
          playing: obj['playing'] as bool? ?? _status.playing,
          stopArmSec: (obj['stopArm'] as num?)?.toDouble() ?? 0.0,
          cpuPercent: (obj['cpu'] as num?)?.toDouble() ?? _status.cpuPercent,
          xruns: (obj['xruns'] as num?)?.toInt() ?? _status.xruns,
          limiterActive: obj['lim'] as bool? ?? false,
          clipLatched: obj['clip'] as bool? ?? false,
        );
        if (!_disposed) notifyListeners();
      } else if (type == 'notice') {
        final msg = obj['message']?.toString() ??
            obj['text']?.toString() ??
            obj['notice']?.toString() ??
            '';
        _status = _status.copyWith(connected: true, lastNotice: msg);
        if (!_disposed) notifyListeners();
      } else if (type == 'state' || obj.containsKey('songTitle')) {
        final lib = <String>[];
        final libRaw = obj['library'];
        if (libRaw is List) {
          for (final item in libRaw) {
            if (item is Map<String, dynamic>) {
              final title = item['title']?.toString() ?? '';
              if (title.isNotEmpty) lib.add(title);
            }
          }
        }
        var havarieLoaded = _status.havarieTrackLoaded;
        var havarieActive = _status.havarieActive;
        final tracksRaw = obj['tracks'];
        if (tracksRaw is List) {
          for (final t in tracksRaw) {
            if (t is Map<String, dynamic>) {
              final id = (t['id']?.toString() ?? '').toLowerCase();
              final name = (t['name']?.toString() ?? '').toLowerCase();
              if (id == 'havarie' || name.contains('havarie')) {
                havarieLoaded = t['loaded'] as bool? ?? false;
                // In StagePlayer Pro, Havarie is ACTIVE when the track is UNMUTED!
                final muted = t['muted'] as bool? ?? true;
                havarieActive = !muted;
                break;
              }
            }
          }
        }
        final dur = (obj['duration'] as num?)?.toDouble() ?? _status.durationSec;
        final pos = (obj['pos'] as num?)?.toDouble() ?? _status.positionSec;
        _status = _status.copyWith(
          connected: true,
          loadedSongTitle: obj['songTitle']?.toString() ?? _status.loadedSongTitle,
          loadedSongFolder: obj['folderKey']?.toString() ?? _status.loadedSongFolder,
          programNumber: (obj['programNumber'] as num?)?.toInt() ?? _status.programNumber,
          playing: obj['playing'] as bool? ?? _status.playing,
          positionSec: pos,
          durationSec: dur,
          remainingSec: (dur - pos).clamp(0.0, dur > 0 ? dur : 99999.0),
          havarieTrackLoaded: havarieLoaded,
          havarieActive: havarieActive,
          activePlaylistName:
              obj['activePlaylistName']?.toString() ?? _status.activePlaylistName,
          librarySongNames: lib.isNotEmpty ? lib : _status.librarySongNames,
          lastError: '',
        );
        if (!_disposed) notifyListeners();
      }
    } catch (_) {}
  }

  /// Performs a one-shot HTTP GET `/api/state` check against StagePlayer Pro.
  Future<StagePlayerStatus> fetchStateOnce() async {
    final uri = Uri.parse('http://$host:$webPort/api/state');
    final resp = await http.get(uri).timeout(const Duration(seconds: 3));
    if (resp.statusCode != 200) {
      throw HttpException('HTTP ${resp.statusCode} von $uri');
    }
    _handleIncomingJson(utf8.decode(resp.bodyBytes));
    return _status;
  }

  Future<bool> _sendOscPacket(Uint8List packet) async {
    try {
      final addr = InternetAddress.tryParse(host) ??
          (await InternetAddress.lookup(host)).first;
      final socket = await RawDatagramSocket.bind(InternetAddress.anyIPv4, 0);
      socket.broadcastEnabled = true;
      final sent = socket.send(packet, addr, oscPort);
      socket.close();
      return sent > 0;
    } catch (e) {
      _status = _status.copyWith(lastError: 'OSC-Fehler: $e');
      if (!_disposed) notifyListeners();
      return false;
    }
  }

  Future<bool> sendSelectSongByName(String songName) {
    return _sendOscPacket(OscEncoder.encodeString('/stageplayer/song', songName));
  }

  Future<bool> sendSelectSongById(int songId) {
    return _sendOscPacket(OscEncoder.encodeInt('/stageplayer/song/id', songId));
  }

  Future<bool> sendStartStop() {
    return _sendOscPacket(OscEncoder.encodeNoArg('/stageplayer/startstop'));
  }

  Future<bool> sendHavarie() {
    return _sendOscPacket(OscEncoder.encodeNoArg('/stageplayer/havarie'));
  }

  @override
  void dispose() {
    _disposed = true;
    stop();
    super.dispose();
  }
}
