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

class LanSetlistOfferEvent {
  const LanSetlistOfferEvent({
    required this.offerId,
    required this.deviceId,
    required this.userName,
    required this.deviceName,
    required this.senderAddress,
    required this.httpPort,
    required this.token,
    required this.setlistId,
    required this.setlistName,
    required this.masterEpoch,
  });

  final String offerId;
  final String deviceId;
  final String userName;
  final String deviceName;
  final String senderAddress;
  final int httpPort;
  final String token;
  final String setlistId;
  final String setlistName;
  final int masterEpoch;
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

/// Computes a `/24` subnet broadcast address (e.g. `192.168.1.42` -> `192.168.1.255`)
/// for BSD/macOS/iPadOS LAN reliability when `255.255.255.255` hits `EHOSTUNREACH`.
String? ipv4Slash24Broadcast(String ipv4Address) {
  final parts = ipv4Address.trim().split('.');
  if (parts.length != 4) return null;
  final octets = parts.map(int.tryParse).toList();
  if (octets.any((o) => o == null || o < 0 || o > 255)) return null;
  if (octets[0] == 127 || octets[0] == 169 && octets[1] == 254) {
    return null; // skip loopback & link-local
  }
  return '${octets[0]}.${octets[1]}.${octets[2]}.255';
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
  Timer? _ifaceTimer;
  bool _running = false;
  bool _disposed = false;
  String? _lastSendError;
  List<InternetAddress> _broadcastTargets = <InternetAddress>[
    InternetAddress('255.255.255.255'),
  ];

  final Map<String, LanPeerInfo> _peers = <String, LanPeerInfo>{};
  final Set<String> _seenOfferIds = <String>{};
  void Function(LanSongSelectEvent event)? onRemoteSongSelected;
  void Function(LanSetlistOfferEvent event)? onLanSetlistOffer;
  VoidCallback? onDemotedToSlave;

  bool get isRunning => _running;
  bool get isMaster => tracker.isMaster;
  int get masterEpoch => tracker.masterEpoch;
  String get activeMasterName =>
      tracker.isMaster ? userName : tracker.activeMasterName;

  /// Currently reachable Master peer when running as Slave (`null` if Master or no Master seen).
  LanPeerInfo? get connectedMasterPeer {
    if (tracker.isMaster) return null;
    if (tracker.activeMasterDeviceId.isNotEmpty) {
      final exact = _peers[tracker.activeMasterDeviceId];
      if (exact != null && exact.isMaster) return exact;
    }
    for (final peer in _peers.values) {
      if (peer.isMaster) return peer;
    }
    return null;
  }

  bool get hasConnectedMaster => connectedMasterPeer != null;

  String get connectedMasterDisplayName {
    final peer = connectedMasterPeer;
    if (peer == null) return '';
    final u = peer.userName.trim();
    if (u.isNotEmpty) return u;
    return peer.deviceName.trim();
  }

  List<LanPeerInfo> get peers => _peers.values.toList()
    ..sort((a, b) => a.userName.compareTo(b.userName));

  Future<bool> start() async {
    if (_running) return true;
    try {
      _socket = await RawDatagramSocket.bind(
        InternetAddress.anyIPv4,
        port,
        reuseAddress: true,
        reusePort: !Platform.isWindows,
      );
      _socket!.broadcastEnabled = true;
      _socket!.listen(
        _onSocketEvent,
        onError: (Object error) {
          debugPrint('StageLanBroadcast: socket stream error: $error');
        },
        cancelOnError: false,
      );
      _running = true;
      await _refreshBroadcastTargets();

      _heartbeatTimer = Timer.periodic(
        const Duration(seconds: 3),
        (_) => _sendHello(),
      );
      _pruneTimer = Timer.periodic(
        const Duration(seconds: 4),
        (_) => _pruneStalePeers(),
      );
      _ifaceTimer = Timer.periodic(
        const Duration(seconds: 30),
        (_) => _refreshBroadcastTargets(),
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
    _ifaceTimer?.cancel();
    _ifaceTimer = null;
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

  /// Announces a temporary HTTP setlist bundle hosted by this Master device.
  Future<void> broadcastLanSetlistOffer({
    required String offerId,
    required int httpPort,
    required String token,
    required String setlistId,
    required String setlistName,
  }) async {
    final payload = {
      'type': 'lan_setlist_offer',
      'offerId': offerId,
      'deviceId': deviceId,
      'deviceName': deviceName,
      'userName': userName,
      'masterEpoch': tracker.masterEpoch,
      'httpPort': httpPort,
      'token': token,
      'setlistId': setlistId,
      'setlistName': setlistName,
    };
    _broadcastJson(payload);
    await Future<void>.delayed(const Duration(milliseconds: 40));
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

  Future<void> _refreshBroadcastTargets() async {
    final unique = <String>{};
    final targets = <InternetAddress>[];
    try {
      final ifaces = await NetworkInterface.list(
        type: InternetAddressType.IPv4,
        includeLoopback: false,
      );
      for (final iface in ifaces) {
        for (final addr in iface.addresses) {
          final bcast = ipv4Slash24Broadcast(addr.address);
          if (bcast != null && unique.add(bcast)) {
            targets.add(InternetAddress(bcast));
          }
        }
      }
    } catch (_) {}

    // On macOS/iOS prefer subnet-directed broadcasts when interfaces are known
    // to avoid BSD EHOSTUNREACH (errno 65) on 255.255.255.255; keep global
    // broadcast as fallback (or always on Windows/Linux/Android).
    if (targets.isEmpty || (!Platform.isMacOS && !Platform.isIOS)) {
      if (unique.add('255.255.255.255')) {
        targets.add(InternetAddress('255.255.255.255'));
      }
    }
    _broadcastTargets = targets;
  }

  void _broadcastJson(Map<String, dynamic> payload) {
    final sock = _socket;
    if (sock == null) return;
    final bytes = utf8.encode(jsonEncode(payload));
    for (final target in _broadcastTargets) {
      try {
        sock.send(bytes, target, port);
        _lastSendError = null;
      } on SocketException catch (e) {
        final msg = e.toString();
        if (_lastSendError != msg) {
          _lastSendError = msg;
          debugPrint(
            'StageLanBroadcast: broadcast send to ${target.address} failed: $e',
          );
        }
      } catch (e) {
        final msg = e.toString();
        if (_lastSendError != msg) {
          _lastSendError = msg;
          debugPrint('StageLanBroadcast: unexpected broadcast error: $e');
        }
      }
    }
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
        } else if (type == 'hello' && tracker.activeMasterDeviceId == remoteId) {
          tracker.activeMasterDeviceId = '';
          tracker.activeMasterName = '';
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
      } else if (type == 'lan_setlist_offer') {
        final offerId = obj['offerId']?.toString() ?? '';
        final httpPort = (obj['httpPort'] as num?)?.toInt() ?? 0;
        final token = obj['token']?.toString() ?? '';
        if (offerId.isEmpty || httpPort <= 0 || token.isEmpty) return;
        if (_seenOfferIds.contains(offerId)) return;
        _seenOfferIds.add(offerId);
        if (_seenOfferIds.length > 128) {
          _seenOfferIds.remove(_seenOfferIds.first);
        }
        onLanSetlistOffer?.call(LanSetlistOfferEvent(
          offerId: offerId,
          deviceId: remoteId,
          userName: remoteUser,
          deviceName: remoteDevice,
          senderAddress: datagram.address.address,
          httpPort: httpPort,
          token: token,
          setlistId: obj['setlistId']?.toString() ?? '',
          setlistName: obj['setlistName']?.toString() ?? '',
          masterEpoch: remoteEpoch,
        ));
      }
    } catch (_) {}
  }

  void _pruneStalePeers() {
    final cutoff = DateTime.now().subtract(const Duration(seconds: 10));
    final prevLen = _peers.length;
    _peers.removeWhere((_, peer) => peer.lastSeen.isBefore(cutoff));
    var masterCleared = false;
    if (tracker.activeMasterDeviceId.isNotEmpty &&
        !_peers.containsKey(tracker.activeMasterDeviceId)) {
      tracker.activeMasterDeviceId = '';
      tracker.activeMasterName = '';
      masterCleared = true;
    }
    if ((_peers.length != prevLen || masterCleared) && !_disposed) {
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
