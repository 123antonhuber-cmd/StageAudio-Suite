import 'dart:convert';
import 'dart:typed_data';

import 'package:flutter_test/flutter_test.dart';
import 'package:stagebook/network/osc_encoder.dart';

void main() {
  group('OscEncoder (OSC 1.0)', () {
    test('encodes no-arg message with 4-byte alignment', () {
      final bytes = OscEncoder.encodeNoArg('/stageplayer/havarie');
      expect(bytes.length % 4, 0);
      // "/stageplayer/havarie" = 20 chars -> +4 null bytes = 24
      // "," = 1 char -> +3 null bytes = 4
      expect(bytes.length, 28);
      expect(utf8.decode(bytes.sublist(0, 20)), '/stageplayer/havarie');
      expect(bytes.sublist(20, 24), [0, 0, 0, 0]);
      expect(bytes.sublist(24, 28), [0x2C, 0, 0, 0]); // ',' + 0,0,0
    });

    test('encodes string argument matching StagePlayerPro OscRemoteServer', () {
      final bytes = OscEncoder.encodeString('/stageplayer/song', '99 Luftballons');
      expect(bytes.length % 4, 0);
      // "/stageplayer/song" = 17 chars -> +3 nulls = 20
      expect(utf8.decode(bytes.sublist(0, 17)), '/stageplayer/song');
      expect(bytes.sublist(17, 20), [0, 0, 0]);
      // ",s" = 2 chars -> +2 nulls = 4
      expect(bytes.sublist(20, 24), [0x2C, 0x73, 0, 0]);
      // "99 Luftballons" = 14 chars -> +2 nulls = 16
      expect(utf8.decode(bytes.sublist(24, 38)), '99 Luftballons');
      expect(bytes.sublist(38, 40), [0, 0]);
    });

    test('encodes big-endian int32 argument', () {
      final bytes = OscEncoder.encodeInt('/stageplayer/song/id', 42);
      expect(bytes.length % 4, 0);
      // "/stageplayer/song/id" = 20 chars -> +4 nulls = 24
      // ",i" = 2 chars -> +2 nulls = 4
      // int32 = 4 bytes -> total 32
      expect(bytes.length, 32);
      expect(bytes.sublist(24, 28), [0x2C, 0x69, 0, 0]);
      final val = ByteData.sublistView(Uint8List.fromList(bytes), 28, 32)
          .getInt32(0, Endian.big);
      expect(val, 42);
    });
  });
}
