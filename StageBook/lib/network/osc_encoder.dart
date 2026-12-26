import 'dart:convert';
import 'dart:typed_data';

/// Pure Dart OSC 1.0 binary encoder matching StagePlayerPro's OscRemoteServer.cpp.
class OscEncoder {
  OscEncoder._();

  static void _appendPaddedString(BytesBuilder builder, String value) {
    final utf8Bytes = utf8.encode(value);
    builder.add(utf8Bytes);
    // Always append at least one null byte, then pad to a multiple of 4 bytes.
    final total = utf8Bytes.length + 1;
    final pad = (4 - (total % 4)) % 4;
    for (var i = 0; i < 1 + pad; i++) {
      builder.addByte(0);
    }
  }

  static Uint8List encodeNoArg(String address) {
    final builder = BytesBuilder(copy: false);
    _appendPaddedString(builder, address);
    _appendPaddedString(builder, ',');
    return builder.takeBytes();
  }

  static Uint8List encodeString(String address, String value) {
    final builder = BytesBuilder(copy: false);
    _appendPaddedString(builder, address);
    _appendPaddedString(builder, ',s');
    _appendPaddedString(builder, value);
    return builder.takeBytes();
  }

  static Uint8List encodeInt(String address, int value) {
    final builder = BytesBuilder(copy: false);
    _appendPaddedString(builder, address);
    _appendPaddedString(builder, ',i');
    final intBuf = ByteData(4)..setInt32(0, value, Endian.big);
    builder.add(intBuf.buffer.asUint8List());
    return builder.takeBytes();
  }
}
