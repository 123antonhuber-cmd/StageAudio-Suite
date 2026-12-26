import 'package:flutter/widgets.dart';

/// Immutable character-level style used for WYSIWYG rich lyrics editing.
@immutable
class CharStyle {
  const CharStyle({
    this.bold = false,
    this.italic = false,
    this.underline = false,
    this.color,
  });

  static const CharStyle plain = CharStyle();

  final bool bold;
  final bool italic;
  final bool underline;
  final Color? color;

  bool get isPlain => !bold && !italic && !underline && color == null;

  CharStyle copyWith({
    bool? bold,
    bool? italic,
    bool? underline,
    Color? color,
    bool clearColor = false,
  }) {
    return CharStyle(
      bold: bold ?? this.bold,
      italic: italic ?? this.italic,
      underline: underline ?? this.underline,
      color: clearColor ? null : (color ?? this.color),
    );
  }

  TextStyle toTextStyle({
    required double fontSize,
    required Color defaultColor,
    required bool preserveInlineColors,
    double lineHeight = 1.32,
  }) {
    return TextStyle(
      fontSize: fontSize,
      height: lineHeight,
      fontWeight: bold ? FontWeight.w800 : FontWeight.w500,
      fontStyle: italic ? FontStyle.italic : FontStyle.normal,
      decoration: underline ? TextDecoration.underline : TextDecoration.none,
      color: (preserveInlineColors && color != null) ? color : defaultColor,
    );
  }

  @override
  bool operator ==(Object other) =>
      identical(this, other) ||
      (other is CharStyle &&
          other.bold == bold &&
          other.italic == italic &&
          other.underline == underline &&
          other.color == color);

  @override
  int get hashCode => Object.hash(bold, italic, underline, color);
}

class ParsedStyledText {
  const ParsedStyledText({required this.plainText, required this.styles});

  final String plainText;
  final List<CharStyle> styles;
}

/// Parses CSS hex colors (`#RGB`, `#RRGGBB`, `#AARRGGBB`) from BandHelper HTML spans.
Color? parseCssHexColor(String cssColor) {
  var hex = cssColor.trim().replaceAll('#', '');
  if (hex.length == 3) {
    hex = hex.split('').map((c) => '$c$c').join();
  }
  if (hex.length == 6) {
    hex = 'FF$hex';
  }
  if (hex.length != 8) return null;
  final parsed = int.tryParse(hex, radix: 16);
  return parsed != null ? Color(parsed) : null;
}

String _colorToCssHex(Color color) {
  final r = ((color.r * 255.0).round().clamp(0, 255))
      .toRadixString(16)
      .padLeft(2, '0');
  final g = ((color.g * 255.0).round().clamp(0, 255))
      .toRadixString(16)
      .padLeft(2, '0');
  final b = ((color.b * 255.0).round().clamp(0, 255))
      .toRadixString(16)
      .padLeft(2, '0');
  return '#${r.toUpperCase()}${g.toUpperCase()}${b.toUpperCase()}';
}

String _decodeHtmlEntities(String input) {
  return input
      .replaceAll('&nbsp;', ' ')
      .replaceAll('&amp;', '&')
      .replaceAll('&lt;', '<')
      .replaceAll('&gt;', '>')
      .replaceAll('&quot;', '"')
      .replaceAll('&#39;', "'")
      .replaceAll('&apos;', "'");
}

String _escapeHtml(String input) {
  return input
      .replaceAll('&', '&amp;')
      .replaceAll('<', '&lt;')
      .replaceAll('>', '&gt;');
}

class _SpanStyleFrame {
  const _SpanStyleFrame({
    this.tag = '',
    this.bold,
    this.italic,
    this.underline,
    this.color,
  });

  final String tag;
  final bool? bold;
  final bool? italic;
  final bool? underline;
  final Color? color;
}

void _popLastTag(List<_SpanStyleFrame> stack, String tag) {
  for (var i = stack.length - 1; i >= 0; i--) {
    if (stack[i].tag == tag) {
      stack.removeAt(i);
      return;
    }
  }
}

/// Converts BandHelper HTML (`<p>`, `<br>`, `<strong>`, `<b>`, `<em>`, `<i>`,
/// `<u>`, `<span style="color:#...; text-decoration:underline;">`) into plain
/// text + per-UTF16-code-unit [CharStyle] list.
ParsedStyledText parseHtmlToStyledText(String rawText) {
  if (!rawText.contains('<')) {
    final decoded = _decodeHtmlEntities(rawText);
    return ParsedStyledText(
      plainText: decoded,
      styles: List<CharStyle>.filled(decoded.length, CharStyle.plain, growable: true),
    );
  }

  final buffer = StringBuffer();
  final styles = <CharStyle>[];
  final stack = <_SpanStyleFrame>[];
  final tagRegex = RegExp(r'<(/?)([a-zA-Z0-9]+)([^>]*)>');
  final colorRegex = RegExp(r'color\s*:\s*([^;"]+)', caseSensitive: false);
  final underlineRegex = RegExp(
    r'text-decoration\s*:\s*[^;"]*underline',
    caseSensitive: false,
  );

  CharStyle currentStyle() {
    var bold = false;
    var italic = false;
    var underline = false;
    Color? color;
    for (final frame in stack) {
      if (frame.bold == true) bold = true;
      if (frame.italic == true) italic = true;
      if (frame.underline == true) underline = true;
      if (frame.color != null) color = frame.color;
    }
    return CharStyle(
      bold: bold,
      italic: italic,
      underline: underline,
      color: color,
    );
  }

  void append(String text, CharStyle style) {
    if (text.isEmpty) return;
    buffer.write(text);
    for (var i = 0; i < text.length; i++) {
      styles.add(style);
    }
  }

  var cursor = 0;
  var wroteParagraph = false;

  for (final match in tagRegex.allMatches(rawText)) {
    if (match.start > cursor) {
      final chunk = _decodeHtmlEntities(
        rawText
            .substring(cursor, match.start)
            .replaceAll('\r\n', '')
            .replaceAll('\n', '')
            .replaceAll('\r', ''),
      );
      append(chunk, currentStyle());
    }

    final isClosing = match.group(1) == '/';
    final tag = match.group(2)!.toLowerCase();
    final attrs = match.group(3) ?? '';

    if (tag == 'br') {
      append('\n', CharStyle.plain);
    } else if (tag == 'p' || tag == 'div') {
      if (isClosing) {
        wroteParagraph = true;
      } else if (wroteParagraph && buffer.isNotEmpty) {
        append('\n\n', CharStyle.plain);
      }
    } else if (tag == 'strong' || tag == 'b') {
      if (isClosing) {
        _popLastTag(stack, tag);
      } else {
        stack.add(_SpanStyleFrame(tag: tag, bold: true));
      }
    } else if (tag == 'em' || tag == 'i') {
      if (isClosing) {
        _popLastTag(stack, tag);
      } else {
        stack.add(_SpanStyleFrame(tag: tag, italic: true));
      }
    } else if (tag == 'u') {
      if (isClosing) {
        _popLastTag(stack, tag);
      } else {
        stack.add(_SpanStyleFrame(tag: tag, underline: true));
      }
    } else if (tag == 'span') {
      if (isClosing) {
        _popLastTag(stack, tag);
      } else {
        final cMatch = colorRegex.firstMatch(attrs);
        final parsedColor =
            cMatch != null ? parseCssHexColor(cMatch.group(1)!) : null;
        final hasUnderline = underlineRegex.hasMatch(attrs);
        stack.add(_SpanStyleFrame(
          tag: tag,
          color: parsedColor,
          underline: hasUnderline ? true : null,
        ));
      }
    }

    cursor = match.end;
  }

  if (cursor < rawText.length) {
    final tail = _decodeHtmlEntities(
      rawText
          .substring(cursor)
          .replaceAll('\r\n', '')
          .replaceAll('\n', '')
          .replaceAll('\r', ''),
    );
    append(tail, currentStyle());
  }

  var text = buffer.toString();
  while (text.endsWith('\n') || text.endsWith(' ')) {
    text = text.substring(0, text.length - 1);
    styles.removeLast();
  }

  return ParsedStyledText(plainText: text, styles: styles);
}

/// Converts plain text + per-character [CharStyle] list back into clean BandHelper-compatible HTML.
String styledTextToHtml(String plainText, List<CharStyle> styles) {
  if (plainText.isEmpty) return '';

  String wrapRun(String text, CharStyle style) {
    var out = _escapeHtml(text);
    if (style.underline) out = '<u>$out</u>';
    if (style.italic) out = '<em>$out</em>';
    if (style.bold) out = '<strong>$out</strong>';
    if (style.color != null) {
      out = '<span style="color: ${_colorToCssHex(style.color!)};">$out</span>';
    }
    return out;
  }

  final out = StringBuffer('<p>');
  var i = 0;
  while (i < plainText.length) {
    if (plainText[i] == '\n') {
      if (i + 1 < plainText.length && plainText[i + 1] == '\n') {
        out.write('</p>\n<p>');
        i += 2;
      } else {
        out.write('<br />');
        i += 1;
      }
      continue;
    }

    final st = i < styles.length ? styles[i] : CharStyle.plain;
    final runStart = i;
    i++;
    while (i < plainText.length &&
        plainText[i] != '\n' &&
        (i < styles.length ? styles[i] : CharStyle.plain) == st) {
      i++;
    }
    out.write(wrapRun(plainText.substring(runStart, i), st));
  }
  out.write('</p>');
  return out.toString();
}

/// Builds a styled [TextSpan] directly from HTML or plain text for read-only display.
TextSpan parseRichLyricsToTextSpan(
  String rawText, {
  required double fontSize,
  required Color defaultColor,
  required bool preserveInlineColors,
  double lineHeight = 1.32,
}) {
  final parsed = parseHtmlToStyledText(rawText);
  final baseStyle = TextStyle(
    fontSize: fontSize,
    height: lineHeight,
    fontWeight: FontWeight.w500,
    color: defaultColor,
  );
  if (parsed.plainText.isEmpty) {
    return TextSpan(style: baseStyle, text: '');
  }

  final children = <InlineSpan>[];
  var i = 0;
  while (i < parsed.plainText.length) {
    final st = parsed.styles[i];
    final start = i;
    i++;
    while (i < parsed.plainText.length && parsed.styles[i] == st) {
      i++;
    }
    children.add(TextSpan(
      text: parsed.plainText.substring(start, i),
      style: st.toTextStyle(
        fontSize: fontSize,
        defaultColor: defaultColor,
        preserveInlineColors: preserveInlineColors,
        lineHeight: lineHeight,
      ),
    ));
  }

  return TextSpan(style: baseStyle, children: children);
}

/// Removes empty leading/trailing `<p></p>` blocks while preserving all HTML styling.
String cleanBandHelperHtmlKeepFormatting(String raw) {
  var s = raw.trim();
  if (s.isEmpty) return '';
  s = s.replaceAll(
    RegExp(r'^(\s*<p>\s*(?:&nbsp;|\s|<br\s*/?>)*</p>\s*)+', caseSensitive: false),
    '',
  );
  s = s.replaceAll(
    RegExp(r'(\s*<p>\s*(?:&nbsp;|\s|<br\s*/?>)*</p>\s*)+$', caseSensitive: false),
    '',
  );
  return s.trim();
}

/// WYSIWYG [TextEditingController] that renders bold, underline, italic, and
/// BandHelper inline colors live inside a [TextField] without exposing raw HTML!
class StyledLyricsController extends TextEditingController {
  StyledLyricsController._({
    required String text,
    required List<CharStyle> styles,
    this.preserveInlineColors = true,
  })  : _styles = styles,
        _lastText = text,
        super(text: text);

  factory StyledLyricsController.fromHtml(
    String html, {
    bool preserveInlineColors = true,
  }) {
    final parsed = parseHtmlToStyledText(html);
    return StyledLyricsController._(
      text: parsed.plainText,
      styles: List<CharStyle>.from(parsed.styles),
      preserveInlineColors: preserveInlineColors,
    );
  }

  final bool preserveInlineColors;
  final List<CharStyle> _styles;
  String _lastText;

  void _syncStylesWithText(String newText) {
    if (newText == _lastText) return;
    final oldText = _lastText;

    // Common prefix
    var prefix = 0;
    final minLen = oldText.length < newText.length ? oldText.length : newText.length;
    while (prefix < minLen && oldText.codeUnitAt(prefix) == newText.codeUnitAt(prefix)) {
      prefix++;
    }

    // Common suffix
    var oldSuffix = oldText.length;
    var newSuffix = newText.length;
    while (oldSuffix > prefix &&
        newSuffix > prefix &&
        oldText.codeUnitAt(oldSuffix - 1) == newText.codeUnitAt(newSuffix - 1)) {
      oldSuffix--;
      newSuffix--;
    }

    final insertedLen = newSuffix - prefix;
    final inherited = prefix > 0 && prefix - 1 < _styles.length
        ? _styles[prefix - 1]
        : CharStyle.plain;

    if (oldSuffix > prefix) {
      _styles.removeRange(prefix, oldSuffix.clamp(prefix, _styles.length));
    }
    if (insertedLen > 0) {
      _styles.insertAll(prefix, List<CharStyle>.filled(insertedLen, inherited));
    }

    // Safety guarantee: lengths always match
    while (_styles.length < newText.length) {
      _styles.add(CharStyle.plain);
    }
    if (_styles.length > newText.length) {
      _styles.removeRange(newText.length, _styles.length);
    }
    _lastText = newText;
  }

  @override
  set value(TextEditingValue newValue) {
    _syncStylesWithText(newValue.text);
    super.value = newValue;
  }

  ({int start, int end})? _activeRange() {
    final sel = selection;
    if (!sel.isValid || sel.isCollapsed) return null;
    final s = sel.start.clamp(0, text.length);
    final e = sel.end.clamp(0, text.length);
    if (s >= e) return null;
    return (start: s, end: e);
  }

  void toggleBold() {
    final range = _activeRange();
    if (range == null) return;
    final allBold = _styles
        .sublist(range.start, range.end)
        .every((st) => st.bold);
    for (var i = range.start; i < range.end; i++) {
      _styles[i] = _styles[i].copyWith(bold: !allBold);
    }
    notifyListeners();
  }

  void toggleUnderline() {
    final range = _activeRange();
    if (range == null) return;
    final allUnderlined = _styles
        .sublist(range.start, range.end)
        .every((st) => st.underline);
    for (var i = range.start; i < range.end; i++) {
      _styles[i] = _styles[i].copyWith(underline: !allUnderlined);
    }
    notifyListeners();
  }

  void setColor(Color? color) {
    final range = _activeRange();
    if (range == null) return;
    for (var i = range.start; i < range.end; i++) {
      _styles[i] = color == null
          ? _styles[i].copyWith(clearColor: true)
          : _styles[i].copyWith(color: color);
    }
    notifyListeners();
  }

  void clearFormatting() {
    final range = _activeRange();
    if (range == null) return;
    for (var i = range.start; i < range.end; i++) {
      _styles[i] = CharStyle.plain;
    }
    notifyListeners();
  }

  String toHtml() {
    _syncStylesWithText(text);
    return styledTextToHtml(text, _styles);
  }

  @override
  TextSpan buildTextSpan({
    required BuildContext context,
    TextStyle? style,
    required bool withComposing,
  }) {
    _syncStylesWithText(text);
    final base = style ?? const TextStyle();
    final fontSize = base.fontSize ?? 16.0;
    final defaultColor = base.color ?? const Color(0xFFF1F5F9);
    final lineHeight = base.height ?? 1.35;

    if (text.isEmpty) {
      return TextSpan(style: base, text: '');
    }

    final children = <InlineSpan>[];
    var i = 0;
    while (i < text.length) {
      final st = i < _styles.length ? _styles[i] : CharStyle.plain;
      final start = i;
      i++;
      while (i < text.length &&
          (i < _styles.length ? _styles[i] : CharStyle.plain) == st) {
        i++;
      }
      children.add(TextSpan(
        text: text.substring(start, i),
        style: st.toTextStyle(
          fontSize: fontSize,
          defaultColor: defaultColor,
          preserveInlineColors: preserveInlineColors,
          lineHeight: lineHeight,
        ),
      ));
    }
    return TextSpan(style: base, children: children);
  }
}
