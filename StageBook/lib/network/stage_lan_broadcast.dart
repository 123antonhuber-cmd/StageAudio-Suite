import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:flutter/foundation.dart';

class LanPeerInfo {
  const LanPeerInfo({
    required this.deviceId,
    required this.deviceName,
    required this.userName,
    required this.address,
    required this.isMaster,
    required this.masterEpoch,
    required this.lastSeen,
  });

  final String deviceId;
  final String deviceName;
  final String userName;
  final String address;
  final bool isMaster;
  final int masterEpoch;
  final DateTime lastSeen;
}

class LanSongSelectEvent {
  const LanSongSelectEvent({
    required this.deviceId,
    required this.masterEpoch,
    required this.seq,
    required this.setlistId,
    required this.entryId,
    required this.songId,
    required this.stagePlayerSongName,
  });

  final String deviceId;
  final int masterEpoch;
  final int seq;
  final String setlistId;
  final String entryId;
  final String songId;
  final String stagePlayerSongName;
}

/// Pure anti-split-brain state machine for master epoch election & deduplication,
/// separated from sockets for deterministic unit testing.
class MasterEpochTracker {
  MasterEpochTracker({required this.localDeviceId});

  final String localDeviceId;
  bool isMaster = false;
  int masterEpoch = 0;
  int localSeq = 0;
  String activeMasterDeviceId = '';
  String activeMasterName = '';

  final Set<String> _seenSongEvents = <String>{};

  int claimLocalMaster(String localUserName) {
    masterEpoch += 1;
    localSeq = 0;
    isMaster = true;
    activeMasterDeviceId = localDeviceId;
    activeMasterName = localUserName;
    return masterEpoch;
  }

  void releaseLocalMaster() {
    isMaster = false;
    if (activeMasterDeviceId == localDeviceId) {
      activeMasterDeviceId = '';
      activeMasterName = '';
    }
  }

  /// Returns `true` if a remote claim demoted the local master or updated the active master.
  bool applyRemoteClaim({
    required String remoteDeviceId,
    required String remoteUserName,
    required int remoteEpoch,
  }) {
    if (remoteDeviceId == localDeviceId) return false;
    if (remoteEpoch > masterEpoch ||
        (remoteEpoch == masterEpoch &&
            remoteEpoch > 0 &&
            remoteDeviceId.compareTo(activeMasterDeviceId) > 0)) {
      masterEpoch = remoteEpoch;
      isMaster = false;
      activeMasterDeviceId = remoteDeviceId;
      activeMasterName = remoteUserName;
      return true;
    }
    return false;
  }

  int nextSequence() => ++localSeq;

  /// Returns `true` if this song event should be applied (from current/newer epoch & not duplicate).
  bool shouldAcceptSongEvent({
    required String remoteDeviceId,
    required int remoteEpoch,
    required int seq,
  }) {
    if (remoteDeviceId == localDeviceId) return false;
    if (remoteEpoch < masterEpoch) return false;
    final key = '$remoteEpoch:$seq';
    if (_seenSongEvents.contains(key)) return false;
    _seenSongEvents.add(key);
    if (_seenSongEvents.length > 256) {
      _seenSongEvents.remove(_seenSongEvents.first);
    }
    if (remoteEpoch > masterEpoch) {
      masterEpoch = remoteEpoch;
      isMaster = false;
      activeMasterDeviceId = remoteDeviceId;
    }
    return true;
  }
}

/// UDP-based StageBook LAN broadcast (default port 45460) for internet-free
/// 1-Master -> N-Slaves live song synchronization with instant switchable Master.
class StageLanBroadcast extends ChangeNotifier {
  StageLanBroadcast({
    required this.deviceId,
    required this.deviceName,
    required this.userName,
    this.port = 45460,
  }) : tracker = MasterEpochTracker(localDeviceId: deviceId);

  final String deviceId;
  String deviceName;
  String userName;
  int port;

  final MasterEpochTracker tracker;

  RawDatagramSocket? _socket;
  Timer? _heartbeatTimer;
  Timer? _pruneTimer;
  bool _running = false;
  bool _disposed = false;

  final Map<String, LanPeerInfo> _peers = <String, LanPeerInfo>{};
  void Function(LanSongSelectEvent event)? onRemoteSongSelected;
  VoidCallback? onDemotedToSlave;

  bool get isRunning => _running;
  bool get isMaster => tracker.isMaster;
  int get masterEpoch => tracker.masterEpoch;
  String get activeMasterName =>
      tracker.isMaster ? userName : tracker.activeMasterName;
  List<LanPeerInfo> get peers => _peers.values.toList()
    ..sort((a, b) => a.userName.compareTo(b.userName));

  Future<bool> start() async {
    if (_running) return true;
    try {
      _socket = await RawDatagramSocket.bind(
        InternetAddress.anyIPv4,
        port,
        reuseAddress: true,
      );
      _socket!.broadcastEnabled = true;
      _socket!.listen(_onSocketEvent);
      _running = true;

      _heartbeatTimer = Timer.periodic(
        const Duration(seconds: 3),
        (_) => _sendHello(),
      );
      _pruneTimer = Timer.periodic(
        const Duration(seconds: 4),
        (_) => _pruneStalePeers(),
      );
      _sendHello();
      if (!_disposed) notifyListeners();
      return true;
    } catch (e) {
      debugPrint('StageLanBroadcast: failed to bind port $port: $e');
      return false;
    }
  }

  Future<void> stop() async {
    _running = false;
    _heartbeatTimer?.cancel();
    _heartbeatTimer = null;
    _pruneTimer?.cancel();
    _pruneTimer = null;
    _socket?.close();
    _socket = null;
    _peers.clear();
    if (!_disposed) notifyListeners();
  }

  void updateIdentity({required String userName, required String deviceName}) {
    this.userName = userName;
    this.deviceName = deviceName;
    if (tracker.isMaster) {
      tracker.activeMasterName = userName;
    }
    _sendHello();
    if (!_disposed) notifyListeners();
  }

  Future<void> claimMaster() async {
    final epoch = tracker.claimLocalMaster(userName);
    final payload = {
      'type': 'claim_master',
      'deviceId': deviceId,
      'deviceName': deviceName,
      'userName': userName,
      'masterEpoch': epoch,
    };
    if (!_disposed) notifyListeners();

    // Send 3x with 50ms spacing for UDP reliability on stage Wi-Fi
    for (var i = 0; i < 3; i++) {
      _broadcastJson(payload);
      if (i < 2) await Future<void>.delayed(const Duration(milliseconds: 50));
    }
  }

  Future<void> releaseMaster() async {
    tracker.releaseLocalMaster();
    final payload = {
      'type': 'release_master',
      'deviceId': deviceId,
      'deviceName': deviceName,
      'userName': userName,
      'masterEpoch': tracker.masterEpoch,
    };
    if (!_disposed) notifyListeners();

    for (var i = 0; i < 2; i++) {
      _broadcastJson(payload);
      if (i == 0) await Future<void>.delayed(const Duration(milliseconds: 40));
    }
  }

  Future<void> broadcastSelectSong({
    required String setlistId,
    required String entryId,
    required String songId,
    required String stagePlayerSongName,
  }) async {
    if (!tracker.isMaster) return;
    final seq = tracker.nextSequence();
    final payload = {
      'type': 'select_song',
      'deviceId': deviceId,
      'masterEpoch': tracker.masterEpoch,
      'seq': seq,
      'setlistId': setlistId,
      'entryId': entryId,
      'songId': songId,
      'stagePlayerSongName': stagePlayerSongName,
    };
    _broadcastJson(payload);
    await Future<void>.delayed(const Duration(milliseconds: 30));
    _broadcastJson(payload);
  }

  void _sendHello() {
    if (!_running) return;
    _broadcastJson({
      'type': 'hello',
      'deviceId': deviceId,
      'deviceName': deviceName,
      'userName': userName,
      'isMaster': tracker.isMaster,
      'masterEpoch': tracker.masterEpoch,
    });
  }

  void _broadcastJson(Map<String, dynamic> payload) {
    final sock = _socket;
    if (sock == null) return;
    try {
      final bytes = utf8.encode(jsonEncode(payload));
      sock.send(bytes, InternetAddress('255.255.255.255'), port);
    } catch (_) {}
  }

  void _onSocketEvent(RawSocketEvent event) {
    if (event != RawSocketEvent.read) return;
    final datagram = _socket?.receive();
    if (datagram == null) return;
    try {
      final raw = utf8.decode(datagram.data);
      final obj = jsonDecode(raw);
      if (obj is! Map<String, dynamic>) return;
      final remoteId = obj['deviceId']?.toString() ?? '';
      if (remoteId.isEmpty || remoteId == deviceId) return;

      final type = obj['type']?.toString() ?? '';
      final remoteEpoch = (obj['masterEpoch'] as num?)?.toInt() ?? 0;
      final remoteUser = obj['userName']?.toString() ?? '';
      final remoteDevice = obj['deviceName']?.toString() ?? '';

      if (type == 'hello' || type == 'claim_master') {
        final isRemoteMaster =
            type == 'claim_master' || (obj['isMaster'] as bool? ?? false);
        _peers[remoteId] = LanPeerInfo(
          deviceId: remoteId,
          deviceName: remoteDevice,
          userName: remoteUser,
          address: datagram.address.address,
          isMaster: isRemoteMaster,
          masterEpoch: remoteEpoch,
          lastSeen: DateTime.now(),
        );
        if (isRemoteMaster) {
          final wasMaster = tracker.isMaster;
          final demoted = tracker.applyRemoteClaim(
            remoteDeviceId: remoteId,
            remoteUserName: remoteUser,
            remoteEpoch: remoteEpoch,
          );
          if (wasMaster && demoted) {
            onDemotedToSlave?.call();
          }
        }
        if (!_disposed) notifyListeners();
      } else if (type == 'release_master') {
        final existing = _peers[remoteId];
        if (existing != null) {
          _peers[remoteId] = LanPeerInfo(
            deviceId: existing.deviceId,
            deviceName: existing.deviceName,
            userName: existing.userName,
            address: existing.address,
            isMaster: false,
            masterEpoch: remoteEpoch,
            lastSeen: DateTime.now(),
          );
        }
        if (tracker.activeMasterDeviceId == remoteId) {
          tracker.activeMasterDeviceId = '';
          tracker.activeMasterName = '';
        }
        if (!_disposed) notifyListeners();
      } else if (type == 'select_song') {
        final seq = (obj['seq'] as num?)?.toInt() ?? 0;
        final accepted = tracker.shouldAcceptSongEvent(
          remoteDeviceId: remoteId,
          remoteEpoch: remoteEpoch,
          seq: seq,
        );
        if (accepted && onRemoteSongSelected != null) {
          onRemoteSongSelected!(LanSongSelectEvent(
            deviceId: remoteId,
            masterEpoch: remoteEpoch,
            seq: seq,
            setlistId: obj['setlistId']?.toString() ?? '',
            entryId: obj['entryId']?.toString() ?? '',
            songId: obj['songId']?.toString() ?? '',
            stagePlayerSongName: obj['stagePlayerSongName']?.toString() ?? '',
          ));
          if (!_disposed) notifyListeners();
        }
      }
    } catch (_) {}
  }

  void _pruneStalePeers() {
    final cutoff = DateTime.now().subtract(const Duration(seconds: 10));
    final prevLen = _peers.length;
    _peers.removeWhere((_, peer) => peer.lastSeen.isBefore(cutoff));
    if (_peers.length != prevLen && !_disposed) {
      notifyListeners();
    }
  }

  @override
  void dispose() {
    _disposed = true;
    stop();
    super.dispose();
  }
}
