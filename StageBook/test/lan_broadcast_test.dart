import 'package:flutter_test/flutter_test.dart';
import 'package:stagebook/network/stage_lan_broadcast.dart';

void main() {
  group('MasterEpochTracker (anti-split-brain)', () {
    test('higher remote epoch demotes local master immediately', () {
      final tracker = MasterEpochTracker(localDeviceId: 'dev_a');
      final e1 = tracker.claimLocalMaster('toni');
      expect(e1, 1);
      expect(tracker.isMaster, isTrue);

      final demoted = tracker.applyRemoteClaim(
        remoteDeviceId: 'dev_b',
        remoteUserName: 'Wolfi',
        remoteEpoch: 2,
      );
      expect(demoted, isTrue);
      expect(tracker.isMaster, isFalse);
      expect(tracker.masterEpoch, 2);
      expect(tracker.activeMasterName, 'Wolfi');
    });

    test('lower remote epoch is ignored by current master', () {
      final tracker = MasterEpochTracker(localDeviceId: 'dev_a');
      tracker.claimLocalMaster('toni');
      tracker.claimLocalMaster('toni'); // epoch 2

      final changed = tracker.applyRemoteClaim(
        remoteDeviceId: 'dev_b',
        remoteUserName: 'Wolfi',
        remoteEpoch: 1,
      );
      expect(changed, isFalse);
      expect(tracker.isMaster, isTrue);
      expect(tracker.masterEpoch, 2);
    });

    test('deduplicates select_song events by epoch and seq', () {
      final tracker = MasterEpochTracker(localDeviceId: 'dev_slave');
      expect(
        tracker.shouldAcceptSongEvent(
          remoteDeviceId: 'dev_master',
          remoteEpoch: 3,
          seq: 10,
        ),
        isTrue,
      );
      // Duplicate packet
      expect(
        tracker.shouldAcceptSongEvent(
          remoteDeviceId: 'dev_master',
          remoteEpoch: 3,
          seq: 10,
        ),
        isFalse,
      );
      // Stale epoch
      expect(
        tracker.shouldAcceptSongEvent(
          remoteDeviceId: 'dev_old',
          remoteEpoch: 2,
          seq: 99,
        ),
        isFalse,
      );
      // Next valid seq
      expect(
        tracker.shouldAcceptSongEvent(
          remoteDeviceId: 'dev_master',
          remoteEpoch: 3,
          seq: 11,
        ),
        isTrue,
      );
    });

    test('releaseLocalMaster demotes local master and clears active master', () {
      final tracker = MasterEpochTracker(localDeviceId: 'dev_a');
      tracker.claimLocalMaster('toni');
      expect(tracker.isMaster, isTrue);
      expect(tracker.activeMasterDeviceId, 'dev_a');

      tracker.releaseLocalMaster();
      expect(tracker.isMaster, isFalse);
      expect(tracker.activeMasterDeviceId, isEmpty);
      expect(tracker.activeMasterName, isEmpty);
    });
  });
}
