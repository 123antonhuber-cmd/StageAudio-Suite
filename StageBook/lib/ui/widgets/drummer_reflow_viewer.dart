import 'dart:async';

import 'package:flutter/material.dart';

import '../../models/stagebook_models.dart';
import '../../utils/rich_lyrics_parser.dart';
import '../theme/stage_theme.dart';
import 'empty_sheet_background.dart';

/// Accessibility-first reflow lyrics viewer designed for the drummer (Fuegi / Jörg):
/// - Seamless font zoom (16–84 pt) with automatic word-wrap and zero horizontal scrolling
/// - Preserves BandHelper HTML formatting (`<strong>`, `<u>`, `<span style="color:...">`)
/// - Toggleable inline colors (`Text-Farben`) + 4 high-contrast presets
/// - Personal notes banner + formatting toolbar inside the text editor
/// - Autoscroll synced to StagePlayer Pro playhead (`pos` / `duration`) or timer fallback
class DrummerReflowViewer extends StatefulWidget {
  const DrummerReflowViewer({
    super.key,
    required this.song,
    required this.user,
    required this.settings,
    required this.stagePlayerConnected,
    required this.stagePlayerPlaying,
    required this.stagePlayerPosSec,
    required this.stagePlayerDurationSec,
    this.personalNotesFontSizePt = 16.0,
    this.personalNotesColorScheme = PersonalNotesColorScheme.globalTheme,
    this.emptyBackgroundMode = EmptySheetBackgroundMode.editPrompt,
    required this.onSaveSettings,
  });

  final Song song;
  final BandUser user;
  final UserSongSettings settings;
  final bool stagePlayerConnected;
  final bool stagePlayerPlaying;
  final double stagePlayerPosSec;
  final double stagePlayerDurationSec;
  final double personalNotesFontSizePt;
  final PersonalNotesColorScheme personalNotesColorScheme;
  final EmptySheetBackgroundMode emptyBackgroundMode;
  final ValueChanged<UserSongSettings> onSaveSettings;

  @override
  State<DrummerReflowViewer> createState() => _DrummerReflowViewerState();
}

class _DrummerReflowViewerState extends State<DrummerReflowViewer> {
  final ScrollController _scrollController = ScrollController();
  Timer? _timerScroll;
  double _basePinchFont = 34.0;
  double _localFontSize = 34.0;
  bool _preserveInlineColors = true;
  bool _showToolbar = false;
  bool _userOverridePaused = false;
  DateTime _timerStartedAt = DateTime.now();

  @override
  void initState() {
    super.initState();
    _syncFontFromWidget();
    _configureTimer();
  }

  @override
  void didUpdateWidget(covariant DrummerReflowViewer oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (oldWidget.song.id != widget.song.id ||
        oldWidget.user.id != widget.user.id) {
      _syncFontFromWidget();
      _userOverridePaused = false;
      _timerStartedAt = DateTime.now();
      if (_scrollController.hasClients) {
        _scrollController.jumpTo(0);
      }
      _configureTimer();
      return;
    }

    if (oldWidget.settings.autoscrollMode != widget.settings.autoscrollMode) {
      _userOverridePaused = false;
      _timerStartedAt = DateTime.now();
      _configureTimer();
    }

    // StagePlayer Pro synchronized autoscroll
    if (widget.settings.autoscrollMode == AutoscrollMode.stagePlayerSync &&
        widget.stagePlayerConnected &&
        widget.stagePlayerPlaying &&
        !_userOverridePaused &&
        _scrollController.hasClients) {
      final totalDur = widget.stagePlayerDurationSec > 1.0
          ? widget.stagePlayerDurationSec
          : widget.song.durationSec.toDouble();
      if (totalDur > 1.0) {
        final effectivePos =
            (widget.stagePlayerPosSec - widget.settings.autoscrollDelaySec)
                .clamp(0.0, totalDur);
        final effectiveSpan =
            (totalDur - widget.settings.autoscrollDelaySec).clamp(1.0, totalDur);
        final ratio = (effectivePos / effectiveSpan).clamp(0.0, 1.0);
        final target = _scrollController.position.maxScrollExtent * ratio;
        if ((target - _scrollController.offset).abs() > 2.0) {
          _scrollController.jumpTo(target);
        }
      }
    }
  }

  void _syncFontFromWidget() {
    _localFontSize =
        (widget.settings.fontSizePt ?? widget.user.defaultFontSizePt)
            .clamp(16.0, 84.0);
  }

  void _configureTimer() {
    _timerScroll?.cancel();
    _timerScroll = null;
    if (widget.settings.autoscrollMode == AutoscrollMode.timer) {
      _timerScroll = Timer.periodic(const Duration(milliseconds: 120), (_) {
        if (!mounted ||
            _userOverridePaused ||
            !_scrollController.hasClients ||
            widget.song.durationSec <= 0) {
          return;
        }
        final elapsedSec =
            DateTime.now().difference(_timerStartedAt).inMilliseconds / 1000.0;
        final shifted = elapsedSec - widget.settings.autoscrollDelaySec;
        if (shifted <= 0) return;
        final span =
            (widget.song.durationSec - widget.settings.autoscrollDelaySec)
                .clamp(5.0, 3600.0);
        final ratio = (shifted / span).clamp(0.0, 1.0);
        final target = _scrollController.position.maxScrollExtent * ratio;
        _scrollController.jumpTo(target);
      });
    }
  }

  void _updateFontSize(double newSize, {bool persist = true}) {
    final clamped = newSize.clamp(16.0, 84.0);
    setState(() => _localFontSize = clamped);
    if (persist) {
      widget.settings.fontSizePt = clamped;
      widget.onSaveSettings(widget.settings);
    }
  }

  Future<void> _openTextEditor() async {
    final lyricsCtrl = StyledLyricsController.fromHtml(
      widget.settings.reflowLyricsText,
    );
    final notesCtrl = TextEditingController(text: widget.settings.personalNotes);

    final saved = await showDialog<bool>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: Text('Persönlicher Text & Notizen (${widget.user.displayName})'),
        content: SizedBox(
          width: 680,
          child: SingleChildScrollView(
            child: Column(
              mainAxisSize: MainAxisSize.min,
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                TextField(
                  controller: notesCtrl,
                  maxLines: 2,
                  decoration: const InputDecoration(
                    labelText: 'Persönliche Bühnen-Notiz (oben eingeblendet)',
                    hintText: 'z.B. Count-in 4 Takte auf Hi-Hat!',
                  ),
                ),
                const SizedBox(height: 12),
                Text(
                  'Text markieren und Formatierung wählen (kein HTML-Code sichtbar):',
                  style: TextStyle(fontSize: 12, color: StageColors.textMuted),
                ),
                const SizedBox(height: 6),
                Wrap(
                  spacing: 6,
                  runSpacing: 4,
                  children: [
                    ActionChip(
                      label: const Text('Fett'),
                      onPressed: lyricsCtrl.toggleBold,
                    ),
                    ActionChip(
                      label: const Text('Unterstr.'),
                      onPressed: lyricsCtrl.toggleUnderline,
                    ),
                    ActionChip(
                      label: const Text(
                        'Grün',
                        style: TextStyle(color: Color(0xFF51D43E)),
                      ),
                      onPressed: () =>
                          lyricsCtrl.setColor(const Color(0xFF51D43E)),
                    ),
                    ActionChip(
                      label: const Text(
                        'Gelb',
                        style: TextStyle(color: Color(0xFFF0BE03)),
                      ),
                      onPressed: () =>
                          lyricsCtrl.setColor(const Color(0xFFF0BE03)),
                    ),
                    ActionChip(
                      label: const Text(
                        'Cyan',
                        style: TextStyle(color: Color(0xFF32C1F1)),
                      ),
                      onPressed: () =>
                          lyricsCtrl.setColor(const Color(0xFF32C1F1)),
                    ),
                    ActionChip(
                      label: const Text(
                        'Orange',
                        style: TextStyle(color: Color(0xFFF68B27)),
                      ),
                      onPressed: () =>
                          lyricsCtrl.setColor(const Color(0xFFF68B27)),
                    ),
                    ActionChip(
                      label: const Text('Standardfarbe'),
                      onPressed: () => lyricsCtrl.setColor(null),
                    ),
                    ActionChip(
                      label: const Text('Format löschen'),
                      onPressed: lyricsCtrl.clearFormatting,
                    ),
                  ],
                ),
                const SizedBox(height: 8),
                TextField(
                  controller: lyricsCtrl,
                  maxLines: 14,
                  style: const TextStyle(fontSize: 17, height: 1.38),
                  decoration: const InputDecoration(
                    labelText: 'Persönlicher Songtext',
                    alignLabelWithHint: true,
                  ),
                ),
              ],
            ),
          ),
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.pop(ctx, false),
            child: const Text('Abbrechen'),
          ),
          FilledButton(
            onPressed: () => Navigator.pop(ctx, true),
            child: const Text('Speichern'),
          ),
        ],
      ),
    );

    if (saved == true) {
      widget.settings.personalNotes = notesCtrl.text.trim();
      widget.settings.reflowLyricsText = lyricsCtrl.toHtml();
      widget.onSaveSettings(widget.settings);
    }
    lyricsCtrl.dispose();
    notesCtrl.dispose();
  }

  @override
  void dispose() {
    _timerScroll?.cancel();
    _scrollController.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final activePreset =
        widget.settings.contrastPreset ?? widget.user.contrastPreset;
    final palette = contrastColorsFor(activePreset);
    final displayText = widget.settings.reflowLyricsText;

    return Container(
      color: palette.background,
      child: Column(
        children: [
          // Collapsible accessibility toolbar (hidden by default for maximum text height!)
          if (_showToolbar)
            Container(
              padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 6),
              decoration: BoxDecoration(
                color: StageColors.bgElevated,
                border: Border(bottom: BorderSide(color: StageColors.border)),
              ),
              child: Wrap(
                spacing: 8,
                runSpacing: 6,
                crossAxisAlignment: WrapCrossAlignment.center,
                children: [
                  FilledButton.tonalIcon(
                    onPressed: () => _updateFontSize(_localFontSize - 4),
                    icon: const Icon(Icons.text_decrease, size: 18),
                    label: const Text('A-'),
                  ),
                  SizedBox(
                    width: 120,
                    child: Slider(
                      min: 16,
                      max: 84,
                      value: _localFontSize,
                      onChanged: (v) => _updateFontSize(v, persist: false),
                      onChangeEnd: (v) => _updateFontSize(v, persist: true),
                    ),
                  ),
                  FilledButton.tonalIcon(
                    onPressed: () => _updateFontSize(_localFontSize + 4),
                    icon: const Icon(Icons.text_increase, size: 18),
                    label: const Text('A+'),
                  ),
                  Text(
                    '${_localFontSize.round()} pt',
                    style: TextStyle(
                      fontWeight: FontWeight.w700,
                      color: StageColors.cyan,
                    ),
                  ),
                  FilterChip(
                    label: const Text('Text-Farben'),
                    selected: _preserveInlineColors,
                    onSelected: (v) =>
                        setState(() => _preserveInlineColors = v),
                  ),
                  ...ContrastPreset.values.map((preset) {
                    final colors = contrastColorsFor(preset);
                    final selected = preset == activePreset;
                    return ChoiceChip(
                      label: Text(colors.label),
                      selected: selected,
                      onSelected: (_) {
                        widget.settings.contrastPreset = preset;
                        widget.onSaveSettings(widget.settings);
                      },
                    );
                  }),
                  OutlinedButton.icon(
                    onPressed: _openTextEditor,
                    icon: const Icon(Icons.edit, size: 16),
                    label: const Text('Text / Notiz'),
                  ),
                ],
              ),
            ),

          // Optional dynamic-height personal stage cue banner (never truncated!)
          if (widget.settings.personalNotes.isNotEmpty)
            Builder(
              builder: (_) {
                final noteColors =
                    personalNotesPaletteFor(widget.personalNotesColorScheme);
                return Container(
                  width: double.infinity,
                  padding: const EdgeInsets.symmetric(
                    horizontal: 14,
                    vertical: 7,
                  ),
                  decoration: BoxDecoration(
                    color: noteColors.background,
                    border: Border(
                      bottom: BorderSide(color: noteColors.border),
                    ),
                  ),
                  child: Row(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Padding(
                        padding: const EdgeInsets.only(top: 1),
                        child: Icon(
                          Icons.sticky_note_2,
                          size: (widget.personalNotesFontSizePt + 2)
                              .clamp(14.0, 26.0),
                          color: noteColors.icon,
                        ),
                      ),
                      const SizedBox(width: 8),
                      Expanded(
                        child: Text(
                          widget.settings.personalNotes,
                          softWrap: true,
                          style: TextStyle(
                            fontSize: widget.personalNotesFontSizePt,
                            height: 1.25,
                            fontWeight: FontWeight.w700,
                            color: noteColors.text,
                          ),
                        ),
                      ),
                    ],
                  ),
                );
              },
            ),

          // Full-height reflow rich text body + compact floating Aa toggle
          Expanded(
            child: Stack(
              children: [
                Positioned.fill(
                  child: GestureDetector(
                    onScaleStart: (_) => _basePinchFont = _localFontSize,
                    onScaleUpdate: (details) {
                      if (details.pointerCount >= 2) {
                        _updateFontSize(
                          _basePinchFont * details.scale,
                          persist: false,
                        );
                      }
                    },
                    onScaleEnd: (_) =>
                        _updateFontSize(_localFontSize, persist: true),
                    child: NotificationListener<UserScrollNotification>(
                      onNotification: (n) {
                        if (widget.settings.autoscrollMode !=
                                AutoscrollMode.off &&
                            !_userOverridePaused) {
                          setState(() => _userOverridePaused = true);
                        }
                        return false;
                      },
                      child: displayText.trim().isEmpty
                          ? LayoutBuilder(
                              builder: (ctx, constraints) =>
                                  ConstrainedBox(
                                constraints: BoxConstraints(
                                  minHeight: constraints.maxHeight,
                                ),
                                child: EmptySheetBackground(
                                  mode: widget.emptyBackgroundMode,
                                  song: widget.song,
                                  foregroundColor: palette.foreground,
                                  editContent: Center(
                                    child: Padding(
                                      padding: const EdgeInsets.all(24),
                                      child: Column(
                                        mainAxisSize: MainAxisSize.min,
                                        children: [
                                          Text(
                                            'Noch kein persönlicher Songtext für "${widget.song.title}" vorhanden.',
                                            textAlign: TextAlign.center,
                                            style: TextStyle(
                                              fontSize: 22,
                                              color: palette.foreground
                                                  .withValues(alpha: 0.7),
                                            ),
                                          ),
                                          const SizedBox(height: 16),
                                          FilledButton.icon(
                                            onPressed: _openTextEditor,
                                            icon: const Icon(Icons.add),
                                            label: const Text(
                                              'Songtext / Notiz eintragen',
                                            ),
                                          ),
                                        ],
                                      ),
                                    ),
                                  ),
                                ),
                              ),
                            )
                          : SingleChildScrollView(
                              controller: _scrollController,
                              padding:
                                  const EdgeInsets.fromLTRB(16, 14, 52, 24),
                              child: SelectableText.rich(
                                parseRichLyricsToTextSpan(
                                  displayText,
                                  fontSize: _localFontSize,
                                  defaultColor: palette.foreground,
                                  preserveInlineColors: _preserveInlineColors,
                                ),
                              ),
                            ),
                    ),
                  ),
                ),

                // Floating `Aa` button to show/hide text controls
                Positioned(
                  top: 8,
                  right: 8,
                  child: InkWell(
                    onTap: () => setState(() => _showToolbar = !_showToolbar),
                    borderRadius: BorderRadius.circular(18),
                    child: Container(
                      padding: const EdgeInsets.symmetric(
                        horizontal: 10,
                        vertical: 6,
                      ),
                      decoration: BoxDecoration(
                        color: const Color(0xCC12151C),
                        borderRadius: BorderRadius.circular(18),
                        border: Border.all(
                          color: _showToolbar
                              ? StageColors.cyan
                              : Colors.white30,
                          width: 1,
                        ),
                      ),
                      child: Text(
                        'Aa',
                        style: TextStyle(
                          fontSize: 13,
                          fontWeight: FontWeight.w800,
                          color: _showToolbar ? StageColors.cyan : Colors.white,
                        ),
                      ),
                    ),
                  ),
                ),

                if (_userOverridePaused &&
                    widget.settings.autoscrollMode != AutoscrollMode.off)
                  Positioned(
                    right: 10,
                    bottom: 10,
                    child: FilledButton.icon(
                      onPressed: () =>
                          setState(() => _userOverridePaused = false),
                      icon: const Icon(Icons.play_arrow, size: 16),
                      label: const Text('AutoScroll fortsetzen'),
                    ),
                  ),
              ],
            ),
          ),
        ],
      ),
    );
  }
}
