import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:stagebook/ui/theme/stage_theme.dart';

void main() {
  test('singerColorFor maps real band singers deterministically', () {
    expect(singerColorFor('Frau'), const Color(0xFFEC4899));
    expect(singerColorFor('Sängerin'), const Color(0xFFEC4899));
    expect(singerColorFor('Toni'), const Color(0xFF38BDF8));
    expect(singerColorFor('Jörg'), const Color(0xFFF59E0B));
    expect(singerColorFor('Jörg / Frau'), const Color(0xFFF59E0B));
    expect(singerColorFor('Wolfi'), const Color(0xFF22C55E));
    expect(singerColorFor('Frank'), const Color(0xFFA78BFA));
    expect(singerColorFor('Instrumental'), const Color(0xFF94A3B8));
    expect(singerColorFor('Intrumental'), const Color(0xFF94A3B8));
    expect(singerColorFor(''), isNull);
  });

  test('guitarColorFor maps real BandHelper guitar names deterministically', () {
    expect(guitarColorFor('Acoustik'), const Color(0xFFF59E0B));
    expect(guitarColorFor('Acoustic'), const Color(0xFFF59E0B));
    expect(guitarColorFor('Akustik'), const Color(0xFFF59E0B));
    expect(guitarColorFor('Akoustik'), const Color(0xFFF59E0B));
    expect(guitarColorFor('acoustik'), const Color(0xFFF59E0B));
    expect(guitarColorFor('12er'), const Color(0xFFFF7A1A));
    expect(guitarColorFor('Tele'), const Color(0xFF38BDF8));
    expect(guitarColorFor('Strat'), const Color(0xFFF87171));
    expect(guitarColorFor('Cort'), const Color(0xFF2DD4BF));
    expect(guitarColorFor('Godin'), const Color(0xFFC084FC));
    expect(guitarColorFor(''), isNull);
    expect(guitarColorFor('   '), isNull);
    // Deterministic fallback for unknown custom guitar names
    expect(guitarColorFor('Gibson'), isNotNull);
    expect(guitarColorFor('Gibson'), guitarColorFor('gibson'));
  });
}
