import 'package:flutter/painting.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:stagebook/utils/rich_lyrics_parser.dart';

void main() {
  test('parses BandHelper colored bold HTML spans into styled TextSpans', () {
    const html =
        '<p><span style="color: #51D43E;"><strong>4vor Wolfi</strong></span></p>'
        '<p>Text&nbsp;Normal<br /><u>Betont</u></p>';

    final root = parseRichLyricsToTextSpan(
      html,
      fontSize: 32,
      defaultColor: const Color(0xFFFFEA00),
      preserveInlineColors: true,
    );

    expect(root.children, isNotNull);
    final textSpans = root.children!.whereType<TextSpan>().toList();

    final greenSpan = textSpans.firstWhere((s) => s.text == '4vor Wolfi');
    expect(greenSpan.style?.color, const Color(0xFF51D43E));
    expect(greenSpan.style?.fontWeight, FontWeight.w800);

    final underlinedSpan = textSpans.firstWhere((s) => s.text == 'Betont');
    expect(underlinedSpan.style?.decoration, TextDecoration.underline);

    final plainText = root.toPlainText();
    expect(plainText, contains('4vor Wolfi'));
    expect(plainText, contains('Text Normal\nBetont'));
  });

  test('disables inline colors when preserveInlineColors is false', () {
    const html =
        '<p><span style="color: #51D43E;"><strong>4vor Wolfi</strong></span></p>';

    final root = parseRichLyricsToTextSpan(
      html,
      fontSize: 28,
      defaultColor: const Color(0xFFFFEA00),
      preserveInlineColors: false,
    );
    final greenSpan = root.children!
        .whereType<TextSpan>()
        .firstWhere((s) => s.text == '4vor Wolfi');
    expect(greenSpan.style?.color, const Color(0xFFFFEA00));
    expect(greenSpan.style?.fontWeight, FontWeight.w800);
  });

  test('StyledLyricsController hides raw HTML and round-trips formatting', () {
    const html =
        '<p><span style="color: #51D43E;"><strong>4vor Wolfi</strong></span></p>'
        '<p>Hallo Welt</p>';

    final ctrl = StyledLyricsController.fromHtml(html);
    // ZERO raw HTML tags visible in editor text!
    expect(ctrl.text, isNot(contains('<')));
    expect(ctrl.text, isNot(contains('>')));
    expect(ctrl.text, '4vor Wolfi\n\nHallo Welt');

    // Select "Hallo" and apply bold + orange
    ctrl.selection = const TextSelection(baseOffset: 12, extentOffset: 17);
    ctrl.toggleBold();
    ctrl.setColor(const Color(0xFFF68B27));

    final exported = ctrl.toHtml();
    expect(exported, contains('#51D43E'));
    expect(exported, contains('4vor Wolfi'));
    expect(exported, contains('#F68B27'));
    expect(exported, contains('<strong>Hallo</strong>'));

    // Round-trip back has no tags in text
    final reparsed = StyledLyricsController.fromHtml(exported);
    expect(reparsed.text, '4vor Wolfi\n\nHallo Welt');
    ctrl.dispose();
    reparsed.dispose();
  });
}
