import 'dart:math';

import 'package:flutter_test/flutter_test.dart';
import 'package:stagebook/models/stagebook_models.dart';
import 'package:stagebook/utils/pin_security.dart';

void main() {
  group('pin_security', () {
    test('validates 4-digit PIN format', () {
      expect(isValidFourDigitPin('0000'), isTrue);
      expect(isValidFourDigitPin('1234'), isTrue);
      expect(isValidFourDigitPin('123'), isFalse);
      expect(isValidFourDigitPin('12345'), isFalse);
      expect(isValidFourDigitPin('12ab'), isFalse);
      expect(isValidFourDigitPin(''), isFalse);
    });

    test('hashes and verifies user switch PIN', () {
      final hash = hashUserSwitchPin('4821');
      expect(hash, isNot('4821'));
      expect(verifyUserSwitchPin('4821', hash), isTrue);
      expect(verifyUserSwitchPin('4822', hash), isFalse);
      expect(verifyUserSwitchPin('4821', ''), isFalse);
    });

    test('generates, normalizes, and verifies recovery code', () {
      final code = generateRecoveryCode(Random(42));
      expect(RegExp(r'^[A-Z2-9]{4}-[A-Z2-9]{4}$').hasMatch(code), isTrue);

      final hash = hashRecoveryCode(code);
      expect(verifyRecoveryCode(code, hash), isTrue);
      expect(
        verifyRecoveryCode(code.toLowerCase().replaceAll('-', ' '), hash),
        isTrue,
      );
      expect(verifyRecoveryCode('AAAA-BBBB', hash), isFalse);
      expect(verifyRecoveryCode('', hash), isFalse);
      expect(verifyRecoveryCode(code, ''), isFalse);
    });

    test('matches emergency reset phrase with umlaut or ASCII fallback', () {
      expect(matchesEmergencyResetPhrase('PIN ZURÜCKSETZEN'), isTrue);
      expect(matchesEmergencyResetPhrase('  pin zurücksetzen  '), isTrue);
      expect(matchesEmergencyResetPhrase('pin zuruecksetzen'), isTrue);
      expect(matchesEmergencyResetPhrase('RESET'), isFalse);
    });

    test('AppSettings round-trips PIN hashes and removes legacy midiPreview', () {
      final original = AppSettings(
        userSwitchPinHash: hashUserSwitchPin('1357'),
        userSwitchRecoveryHash: hashRecoveryCode('ABCD-2345'),
        bottomBarFields: const ['clock', 'midiPreview', 'setRemaining'],
      );
      expect(original.hasUserSwitchPin, isTrue);

      final restored = AppSettings.fromJson(original.toJson());
      expect(restored.hasUserSwitchPin, isTrue);
      expect(verifyUserSwitchPin('1357', restored.userSwitchPinHash), isTrue);
      expect(
        verifyRecoveryCode('abcd2345', restored.userSwitchRecoveryHash),
        isTrue,
      );
      expect(restored.bottomBarFields, ['clock', 'setRemaining']);
      expect(kDefaultBottomBarFields, isNot(contains('midiPreview')));
    });
  });
}
