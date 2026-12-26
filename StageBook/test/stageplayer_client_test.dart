import 'dart:convert';

import 'package:flutter_test/flutter_test.dart';
import 'package:stagebook/network/stageplayer_client.dart';

void main() {
  test('StagePlayerClient parses Havarie track active state from state JSON', () {
    final client = StagePlayerClient();
    addTearDown(client.dispose);

    // Muted == true -> Havarie inactive
    client.applyJsonForTest(jsonEncode({
      'type': 'state',
      'songTitle': 'Test Song',
      'playing': false,
      'duration': 200,
      'pos': 0,
      'tracks': [
        {'id': 'click', 'name': 'Click', 'loaded': true, 'muted': false},
        {'id': 'havarie', 'name': 'Havarie', 'loaded': true, 'muted': true},
      ],
    }));
    expect(client.status.havarieTrackLoaded, isTrue);
    expect(client.status.havarieActive, isFalse);

    // Muted == false -> Havarie ACTIVE
    client.applyJsonForTest(jsonEncode({
      'type': 'state',
      'songTitle': 'Test Song',
      'playing': true,
      'duration': 200,
      'pos': 12,
      'tracks': [
        {'id': 'havarie', 'name': 'Havarie', 'loaded': true, 'muted': false},
      ],
    }));
    expect(client.status.havarieActive, isTrue);
    expect(client.status.playing, isTrue);
  });
}
