import 'dart:convert';
import 'dart:math';

import 'package:crypto/crypto.dart';

const String kEmergencyPinResetPhrase = 'PIN ZURÜCKSETZEN';
const String _kRecoveryAlphabet = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789';

bool isValidFourDigitPin(String pin) => RegExp(r'^\d{4}$').hasMatch(pin);

String hashUserSwitchPin(String pin) =>
    sha256.convert(utf8.encode('stagebook_pin_v1:$pin')).toString();

bool verifyUserSwitchPin(String pin, String storedHash) =>
    storedHash.isNotEmpty && hashUserSwitchPin(pin) == storedHash;

/// Generates an 8-character recovery code formatted as `XXXX-XXXX`.
String generateRecoveryCode([Random? random]) {
  final rng = random ?? Random.secure();
  final chars = List.generate(
    8,
    (_) => _kRecoveryAlphabet[rng.nextInt(_kRecoveryAlphabet.length)],
  ).join();
  return '${chars.substring(0, 4)}-${chars.substring(4, 8)}';
}

String normalizeRecoveryCode(String raw) =>
    raw.replaceAll(RegExp(r'[\s-]+'), '').toUpperCase();

String hashRecoveryCode(String code) => sha256
    .convert(utf8.encode('stagebook_recovery_v1:${normalizeRecoveryCode(code)}'))
    .toString();

bool verifyRecoveryCode(String input, String storedHash) {
  if (storedHash.isEmpty) return false;
  final normalized = normalizeRecoveryCode(input);
  if (normalized.isEmpty) return false;
  return hashRecoveryCode(normalized) == storedHash;
}

bool matchesEmergencyResetPhrase(String input) {
  final normalized = input.trim().toUpperCase();
  return normalized == kEmergencyPinResetPhrase ||
      normalized == 'PIN ZURUECKSETZEN';
}
