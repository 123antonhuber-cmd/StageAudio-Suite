import 'dart:convert';
import 'dart:io';

import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:pdfrx/pdfrx.dart';

import '../../models/stagebook_models.dart';
import '../../utils/scroll_anchor_logic.dart';
import '../dialogs/scroll_anchors_dialog.dart';
import '../theme/stage_theme.dart';
import 'empty_sheet_background.dart';
import 'vector_annotation_overlay.dart';

typedef PageTurnEvent = ({int delta, int seq});

/// Unified sheet viewer optimized for MAXIMUM live-stage visibility:
/// - NO permanent document/page/edit top bar
/// - Floating translucent document switcher pill ONLY when user has > 1 document
/// - Floating translucent page pill (`< 1 / N >`) ONLY when PDF has > 1 page
/// - Slim, temporarily dismissible personal notes banner (when non-empty)
/// - Invisible left/right edge tap zones & keyboard/pedal navigation
class DocumentSheetViewer extends StatefulWidget {
  const DocumentSheetViewer({
    super.key,
    required this.song,
    required this.user,
    required this.userDocuments,
    required this.otherBandDocumentCount,
    required this.selectedDocumentId,
    required this.personalNotes,
    this.personalNotesFontSizePt = 14.0,
    this.personalNotesColorScheme = PersonalNotesColorScheme.globalTheme,
    this.emptyBackgroundMode = EmptySheetBackgroundMode.editPrompt,
    this.userSongSettings,
    this.onSaveUserSongSettings,
    this.stagePlayerPlaying = false,
    this.stagePlayerPosSec = 0.0,
    this.pageTurnSignal,
    required this.resolveFile,
    required this.onSelectDocument,
    required this.onAttachDocument,
    required this.onOpenAssignment,
    required this.onEditPersonalNotes,
    required this.onSwitchToReflow,
  });

  final Song song;
  final BandUser user;
  final List<DocumentAsset> userDocuments;
  final int otherBandDocumentCount;
  final String? selectedDocumentId;
  final String personalNotes;
  final double personalNotesFontSizePt;
  final PersonalNotesColorScheme personalNotesColorScheme;
  final EmptySheetBackgroundMode emptyBackgroundMode;
  final UserSongSettings? userSongSettings;
  final ValueChanged<UserSongSettings>? onSaveUserSongSettings;
  final bool stagePlayerPlaying;
  final double stagePlayerPosSec;
  final ValueNotifier<PageTurnEvent>? pageTurnSignal;
  final File? Function(DocumentAsset doc) resolveFile;
  final ValueChanged<String> onSelectDocument;
  final VoidCallback onAttachDocument;
  final VoidCallback onOpenAssignment;
  final VoidCallback onEditPersonalNotes;
  final VoidCallback onSwitchToReflow;

  @override
  State<DocumentSheetViewer> createState() => _DocumentSheetViewerState();
}

class _DocumentSheetViewerState extends State<DocumentSheetViewer> {
  static const List<Color> _annotationColors = [
    Color(0xFFFF4D4D), // Rot
    Color(0xFFFDE047), // Gelb
    Color(0xFF38BDF8), // Cyan
    Color(0xFF4ADE80), // Grün
  ];

  final PdfViewerController _pdfController = PdfViewerController();
  final FocusNode _focusNode = FocusNode();
  int _currentPage = 1;
  int _totalPages = 0;
  bool _noteDismissedForSong = false;
  bool _annotationMode = false;
  AnnotationTool _activeTool = AnnotationTool.pen;
  Color _activeColor = const Color(0xFFFF4D4D);
  double _activeStrokeWidth = 0.004;
  bool _manualPageOverride = false;
  int? _lastAnchorPage;
  String? _lastDocIdForUndo;
  final List<DocumentAnnotations> _undoStack = <DocumentAnnotations>[];
  final List<DocumentAnnotations> _redoStack = <DocumentAnnotations>[];

  @override
  void initState() {
    super.initState();
    widget.pageTurnSignal?.addListener(_onExternalPageTurn);
  }

  void _onExternalPageTurn() {
    final evt = widget.pageTurnSignal?.value;
    if (evt == null || evt.delta == 0) return;
    _stepPage(evt.delta, fromUser: true);
  }

  @override
  void didUpdateWidget(covariant DocumentSheetViewer oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (oldWidget.pageTurnSignal != widget.pageTurnSignal) {
      oldWidget.pageTurnSignal?.removeListener(_onExternalPageTurn);
      widget.pageTurnSignal?.addListener(_onExternalPageTurn);
    }
    if (oldWidget.song.id != widget.song.id ||
        oldWidget.user.id != widget.user.id) {
      _currentPage = 1;
      _totalPages = 0;
      _noteDismissedForSong = false;
      _annotationMode = false;
      _manualPageOverride = false;
      _lastAnchorPage = null;
      _undoStack.clear();
      _redoStack.clear();
      _lastDocIdForUndo = null;
      return;
    } else if (oldWidget.personalNotes != widget.personalNotes) {
      _noteDismissedForSong = false;
    }

    // PDF page jump anchor sync
    final uss = widget.userSongSettings;
    if (uss != null &&
        uss.autoscrollMode == AutoscrollMode.stagePlayerSync &&
        widget.stagePlayerPlaying &&
        !_manualPageOverride &&
        _pdfController.isReady &&
        _totalPages > 1) {
      final target = computeAnchoredPdfPage(
        currentTimeSec: widget.stagePlayerPosSec,
        anchors: uss.scrollAnchors,
      );
      if (target != null && target != _lastAnchorPage) {
        final clamped = target.clamp(1, _totalPages);
        _lastAnchorPage = target;
        if (clamped != _currentPage) {
          _pdfController.goToPage(pageNumber: clamped);
        }
      }
    }
    if (!widget.stagePlayerPlaying && oldWidget.stagePlayerPlaying) {
      _lastAnchorPage = null;
      _manualPageOverride = false;
    }
  }

  @override
  void dispose() {
    widget.pageTurnSignal?.removeListener(_onExternalPageTurn);
    _focusNode.dispose();
    super.dispose();
  }

  void _stepPage(int delta, {bool fromUser = true}) {
    if (!_pdfController.isReady || _totalPages <= 0) return;
    final target = (_currentPage + delta).clamp(1, _totalPages);
    if (target != _currentPage) {
      if (fromUser && widget.stagePlayerPlaying) {
        _manualPageOverride = true;
      }
      _pdfController.goToPage(pageNumber: target);
    }
  }

  DocumentAnnotations _annotationsForDoc(String docId) {
    final map = widget.userSongSettings?.documentAnnotations;
    if (map == null) return DocumentAnnotations();
    return map[docId] ?? DocumentAnnotations();
  }

  void _ensureUndoScope(String docId) {
    if (_lastDocIdForUndo != docId) {
      _undoStack.clear();
      _redoStack.clear();
      _lastDocIdForUndo = docId;
    }
  }

  void _commitPageAnnotations(
    String docId,
    int pageNumber,
    List<VectorAnnotationItem> nextItems,
  ) {
    final uss = widget.userSongSettings;
    final onSave = widget.onSaveUserSongSettings;
    if (uss == null || onSave == null) return;
    _ensureUndoScope(docId);

    final prev = _annotationsForDoc(docId).copy();
    _undoStack.add(prev);
    if (_undoStack.length > 30) _undoStack.removeAt(0);
    _redoStack.clear();

    final updated = prev.copy();
    final key = pageNumber.toString();
    if (nextItems.isEmpty) {
      updated.pages.remove(key);
    } else {
      updated.pages[key] = nextItems.map((e) => e.copy()).toList();
    }
    if (updated.isEmpty) {
      uss.documentAnnotations.remove(docId);
    } else {
      uss.documentAnnotations[docId] = updated;
    }
    setState(() {});
    onSave(uss);
  }

  void _undoAnnotations(String docId) {
    final uss = widget.userSongSettings;
    final onSave = widget.onSaveUserSongSettings;
    if (uss == null || onSave == null || _undoStack.isEmpty) return;
    final current = _annotationsForDoc(docId).copy();
    final prev = _undoStack.removeLast();
    _redoStack.add(current);
    if (prev.isEmpty) {
      uss.documentAnnotations.remove(docId);
    } else {
      uss.documentAnnotations[docId] = prev;
    }
    setState(() {});
    onSave(uss);
  }

  void _redoAnnotations(String docId) {
    final uss = widget.userSongSettings;
    final onSave = widget.onSaveUserSongSettings;
    if (uss == null || onSave == null || _redoStack.isEmpty) return;
    final current = _annotationsForDoc(docId).copy();
    final next = _redoStack.removeLast();
    _undoStack.add(current);
    if (next.isEmpty) {
      uss.documentAnnotations.remove(docId);
    } else {
      uss.documentAnnotations[docId] = next;
    }
    setState(() {});
    onSave(uss);
  }

  Future<String?> _promptAnnotationText(String? initialText) async {
    final ctrl = TextEditingController(text: initialText ?? '');
    final res = await showDialog<String>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: Text(initialText == null ? 'Textnotiz einfügen' : 'Textnotiz bearbeiten'),
        content: SizedBox(
          width: 340,
          child: TextField(
            controller: ctrl,
            autofocus: true,
            maxLines: 3,
            decoration: const InputDecoration(
              hintText: 'z. B. 2× Refrain, Solo lang…',
            ),
          ),
        ),
        actions: [
          if (initialText != null)
            TextButton(
              onPressed: () => Navigator.pop(ctx, ''),
              style: TextButton.styleFrom(foregroundColor: StageColors.red),
              child: const Text('Löschen'),
            ),
          TextButton(
            onPressed: () => Navigator.pop(ctx),
            child: const Text('Abbrechen'),
          ),
          FilledButton(
            onPressed: () => Navigator.pop(ctx, ctrl.text),
            child: const Text('OK'),
          ),
        ],
      ),
    );
    ctrl.dispose();
    return res;
  }

  Future<void> _confirmClearPageAnnotations(String docId, int pageNumber) async {
    final ok = await showDialog<bool>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: const Text('Seite leeren?'),
        content: Text(
          'Alle eigenen Zeichnungen & Textnotizen auf Seite $pageNumber entfernen?',
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.pop(ctx, false),
            child: const Text('Abbrechen'),
          ),
          FilledButton(
            onPressed: () => Navigator.pop(ctx, true),
            style: FilledButton.styleFrom(backgroundColor: StageColors.red),
            child: const Text('Leeren'),
          ),
        ],
      ),
    );
    if (ok == true) {
      _commitPageAnnotations(docId, pageNumber, const <VectorAnnotationItem>[]);
    }
  }

  Future<void> _openPdfAnchorsDialog() async {
    final uss = widget.userSongSettings;
    final onSave = widget.onSaveUserSongSettings;
    if (uss == null || onSave == null) return;
    final updated = await showDialog<List<ScrollAnchor>>(
      context: context,
      builder: (_) => ScrollAnchorsDialog(
        initialAnchors: uss.scrollAnchors,
        isPdf: true,
        currentStagePlayerPosSec:
            widget.stagePlayerPosSec > 0 ? widget.stagePlayerPosSec : null,
        currentPdfPage: _currentPage,
        totalPdfPages: _totalPages > 0 ? _totalPages : 1,
      ),
    );
    if (updated != null) {
      uss.scrollAnchors = updated;
      _lastAnchorPage = null;
      _manualPageOverride = false;
      setState(() {});
      onSave(uss);
    }
  }

  Widget _buildAnnotationToolbar(DocumentAsset activeDoc) {
    final canSave = widget.userSongSettings != null &&
        widget.onSaveUserSongSettings != null;
    if (!canSave) return const SizedBox.shrink();
    final isPdf = activeDoc.format.toLowerCase() == 'pdf';
    final targetPage = isPdf ? _currentPage : 1;
    final pageItems = _annotationsForDoc(activeDoc.id).itemsForPage(targetPage);

    return _FloatingPill(
      padding: const EdgeInsets.symmetric(horizontal: 6, vertical: 4),
      child: SingleChildScrollView(
        scrollDirection: Axis.horizontal,
        child: Row(
          mainAxisSize: MainAxisSize.min,
          children: [
            _toolBtn(Icons.edit, 'Stift', AnnotationTool.pen),
            _toolBtn(Icons.border_color, 'Marker', AnnotationTool.highlighter),
            _toolBtn(Icons.text_fields, 'Text', AnnotationTool.text),
            _toolBtn(Icons.auto_fix_normal, 'Radierer', AnnotationTool.eraser),
            const SizedBox(width: 4),
            ..._annotationColors.map((c) {
              final sel = _activeColor.toARGB32() == c.toARGB32();
              return Padding(
                padding: const EdgeInsets.symmetric(horizontal: 2),
                child: InkWell(
                  onTap: () => setState(() => _activeColor = c),
                  borderRadius: BorderRadius.circular(12),
                  child: Container(
                    width: 20,
                    height: 20,
                    decoration: BoxDecoration(
                      color: c,
                      shape: BoxShape.circle,
                      border: Border.all(
                        color: sel ? Colors.white : Colors.white30,
                        width: sel ? 2.4 : 1.0,
                      ),
                    ),
                  ),
                ),
              );
            }),
            const SizedBox(width: 4),
            InkWell(
              onTap: () => setState(() {
                _activeStrokeWidth =
                    _activeStrokeWidth < 0.006 ? 0.008 : 0.004;
              }),
              borderRadius: BorderRadius.circular(8),
              child: Padding(
                padding: const EdgeInsets.symmetric(horizontal: 5, vertical: 4),
                child: Icon(
                  _activeStrokeWidth < 0.006
                      ? Icons.line_weight
                      : Icons.horizontal_rule,
                  size: 16,
                  color: Colors.white,
                ),
              ),
            ),
            IconButton(
              tooltip: 'Rückgängig',
              visualDensity: VisualDensity.compact,
              iconSize: 17,
              onPressed:
                  _undoStack.isNotEmpty ? () => _undoAnnotations(activeDoc.id) : null,
              icon: const Icon(Icons.undo, color: Colors.white),
            ),
            IconButton(
              tooltip: 'Wiederholen',
              visualDensity: VisualDensity.compact,
              iconSize: 17,
              onPressed:
                  _redoStack.isNotEmpty ? () => _redoAnnotations(activeDoc.id) : null,
              icon: const Icon(Icons.redo, color: Colors.white),
            ),
            if (pageItems.isNotEmpty)
              IconButton(
                tooltip: 'Seite leeren',
                visualDensity: VisualDensity.compact,
                iconSize: 17,
                onPressed: () =>
                    _confirmClearPageAnnotations(activeDoc.id, targetPage),
                icon: Icon(Icons.delete_outline, color: StageColors.red),
              ),
            if (isPdf)
              IconButton(
                tooltip: 'PDF-Seiten-Anker',
                visualDensity: VisualDensity.compact,
                iconSize: 17,
                onPressed: _openPdfAnchorsDialog,
                icon: Icon(Icons.push_pin_outlined, color: StageColors.cyan),
              ),
            const SizedBox(width: 2),
            FilledButton.tonal(
              onPressed: () => setState(() => _annotationMode = false),
              style: FilledButton.styleFrom(
                visualDensity: VisualDensity.compact,
                padding: const EdgeInsets.symmetric(horizontal: 10),
              ),
              child: const Text('Fertig', style: TextStyle(fontSize: 12)),
            ),
          ],
        ),
      ),
    );
  }

  Widget _toolBtn(IconData icon, String tooltip, AnnotationTool tool) {
    final active = _activeTool == tool;
    return Tooltip(
      message: tooltip,
      child: InkWell(
        onTap: () => setState(() => _activeTool = tool),
        borderRadius: BorderRadius.circular(8),
        child: Container(
          padding: const EdgeInsets.all(5),
          margin: const EdgeInsets.symmetric(horizontal: 1),
          decoration: BoxDecoration(
            color: active
                ? StageColors.cyan.withValues(alpha: 0.32)
                : Colors.transparent,
            borderRadius: BorderRadius.circular(8),
            border: active ? Border.all(color: StageColors.cyan) : null,
          ),
          child: Icon(
            icon,
            size: 17,
            color: active ? StageColors.cyan : Colors.white,
          ),
        ),
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    // STRICT: Only display documents explicitly assigned to this user!
    final availableDocs = widget.userDocuments;

    DocumentAsset? activeDoc;
    if (availableDocs.isNotEmpty) {
      activeDoc = availableDocs.firstWhere(
        (d) => d.id == widget.selectedDocumentId,
        orElse: () => availableDocs.first,
      );
    }

    final activeFile = activeDoc != null ? widget.resolveFile(activeDoc) : null;
    final isPdf = activeDoc?.format.toLowerCase() == 'pdf';
    final showNotesBanner =
        widget.personalNotes.trim().isNotEmpty && !_noteDismissedForSong;

    return Focus(
      focusNode: _focusNode,
      autofocus: true,
      onKeyEvent: (node, event) {
        if (event is KeyDownEvent && isPdf && !_annotationMode) {
          if (event.logicalKey == LogicalKeyboardKey.pageDown ||
              event.logicalKey == LogicalKeyboardKey.arrowRight ||
              event.logicalKey == LogicalKeyboardKey.arrowDown ||
              event.logicalKey == LogicalKeyboardKey.space) {
            _stepPage(1);
            return KeyEventResult.handled;
          }
          if (event.logicalKey == LogicalKeyboardKey.pageUp ||
              event.logicalKey == LogicalKeyboardKey.arrowLeft ||
              event.logicalKey == LogicalKeyboardKey.arrowUp) {
            _stepPage(-1);
            return KeyEventResult.handled;
          }
        }
        return KeyEventResult.ignored;
      },
      child: Column(
        children: [
          // Dynamic-height, dismissible personal notes banner (never truncated!)
          if (showNotesBanner)
            Builder(
              builder: (_) {
                final noteColors =
                    personalNotesPaletteFor(widget.personalNotesColorScheme);
                return Container(
                  width: double.infinity,
                  padding: const EdgeInsets.symmetric(
                    horizontal: 10,
                    vertical: 6,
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
                      const SizedBox(width: 7),
                      Expanded(
                        child: InkWell(
                          onTap: widget.onEditPersonalNotes,
                          child: Text(
                            widget.personalNotes,
                            softWrap: true,
                            style: TextStyle(
                              fontSize: widget.personalNotesFontSizePt,
                              height: 1.25,
                              fontWeight: FontWeight.w600,
                              color: noteColors.text,
                            ),
                          ),
                        ),
                      ),
                      const SizedBox(width: 4),
                      InkWell(
                        onTap: () =>
                            setState(() => _noteDismissedForSong = true),
                        borderRadius: BorderRadius.circular(10),
                        child: Padding(
                          padding: const EdgeInsets.all(2),
                          child: Icon(
                            Icons.close,
                            size: 16,
                            color: noteColors.icon,
                          ),
                        ),
                      ),
                    ],
                  ),
                );
              },
            ),

          // Full-height document canvas with 0-height floating overlays only when needed
          Expanded(
            child: Stack(
              children: [
                Positioned.fill(
                  child: activeDoc == null
                      ? _buildEmptyState()
                      : activeFile == null
                          ? _buildMissingFileState(activeDoc)
                          : _buildFileContent(activeDoc, activeFile),
                ),

                // Floating document switcher pill ONLY if user has > 1 document
                if (availableDocs.length > 1)
                  Positioned(
                    top: 8,
                    right: 8,
                    child: PopupMenuButton<String>(
                      tooltip: 'Dokument wechseln',
                      color: StageColors.bgElevated,
                      initialValue: activeDoc?.id,
                      onSelected: widget.onSelectDocument,
                      itemBuilder: (_) => availableDocs.map((doc) {
                        final exists = widget.resolveFile(doc) != null;
                        final label = doc.name.isNotEmpty
                            ? '${doc.name}.${doc.format}'
                            : doc.originalFilename;
                        return PopupMenuItem<String>(
                          value: doc.id,
                          child: Row(
                            mainAxisSize: MainAxisSize.min,
                            children: [
                              Icon(
                                _iconForFormat(doc.format),
                                size: 16,
                                color: exists
                                    ? StageColors.cyan
                                    : StageColors.amber,
                              ),
                              const SizedBox(width: 8),
                              Flexible(
                                child: Text(
                                  label,
                                  overflow: TextOverflow.ellipsis,
                                ),
                              ),
                            ],
                          ),
                        );
                      }).toList(),
                      child: _FloatingPill(
                        child: Row(
                          mainAxisSize: MainAxisSize.min,
                          children: [
                            Icon(
                              Icons.layers_outlined,
                              size: 14,
                              color: StageColors.cyan,
                            ),
                            const SizedBox(width: 5),
                            Text(
                              '${availableDocs.indexWhere((d) => d.id == activeDoc?.id) + 1}/${availableDocs.length}',
                              style: const TextStyle(
                                fontSize: 12,
                                fontWeight: FontWeight.w700,
                                color: Colors.white,
                              ),
                            ),
                            const Icon(
                              Icons.arrow_drop_down,
                              size: 16,
                              color: Colors.white,
                            ),
                          ],
                        ),
                      ),
                    ),
                  ),

                // Subtle button to re-show dismissed note banner
                if (widget.personalNotes.trim().isNotEmpty &&
                    _noteDismissedForSong)
                  Positioned(
                    top: 8,
                    left: 8,
                    child: InkWell(
                      onTap: () =>
                          setState(() => _noteDismissedForSong = false),
                      borderRadius: BorderRadius.circular(16),
                      child: _FloatingPill(
                        child: Icon(
                          Icons.sticky_note_2,
                          size: 15,
                          color: StageColors.amber,
                        ),
                      ),
                    ),
                  ),

                // Floating annotation toggle / toolbar (PDF & Images only)
                if (activeDoc != null &&
                    activeFile != null &&
                    (isPdf ||
                        activeDoc.format == 'jpg' ||
                        activeDoc.format == 'jpeg' ||
                        activeDoc.format == 'png') &&
                    widget.userSongSettings != null &&
                    widget.onSaveUserSongSettings != null)
                  Positioned(
                    left: 10,
                    bottom: 10,
                    right: _annotationMode ? 10 : null,
                    child: _annotationMode
                        ? _buildAnnotationToolbar(activeDoc)
                        : InkWell(
                            onTap: () =>
                                setState(() => _annotationMode = true),
                            borderRadius: BorderRadius.circular(18),
                            child: _FloatingPill(
                              child: Row(
                                mainAxisSize: MainAxisSize.min,
                                children: [
                                  Icon(
                                    Icons.draw_outlined,
                                    size: 16,
                                    color: StageColors.cyan,
                                  ),
                                  if (_annotationsForDoc(activeDoc.id)
                                          .totalCount >
                                      0) ...[
                                    const SizedBox(width: 4),
                                    Text(
                                      '${_annotationsForDoc(activeDoc.id).totalCount}',
                                      style: TextStyle(
                                        fontSize: 11.5,
                                        fontWeight: FontWeight.w800,
                                        color: StageColors.cyan,
                                      ),
                                    ),
                                  ],
                                ],
                              ),
                            ),
                          ),
                  ),

                // Floating page pill ONLY if PDF has > 1 page
                if (isPdf && _totalPages > 1 && !_annotationMode)
                  Positioned(
                    right: 10,
                    bottom: 10,
                    child: _FloatingPill(
                      padding: const EdgeInsets.symmetric(
                        horizontal: 4,
                        vertical: 2,
                      ),
                      child: Row(
                        mainAxisSize: MainAxisSize.min,
                        children: [
                          InkWell(
                            onTap: _currentPage > 1 ? () => _stepPage(-1) : null,
                            borderRadius: BorderRadius.circular(12),
                            child: Padding(
                              padding: const EdgeInsets.all(4),
                              child: Icon(
                                Icons.chevron_left,
                                size: 18,
                                color: _currentPage > 1
                                    ? Colors.white
                                    : Colors.white30,
                              ),
                            ),
                          ),
                          Padding(
                            padding: const EdgeInsets.symmetric(horizontal: 4),
                            child: Text(
                              '$_currentPage / $_totalPages',
                              style: const TextStyle(
                                fontSize: 12,
                                fontWeight: FontWeight.w700,
                                color: Colors.white,
                              ),
                            ),
                          ),
                          InkWell(
                            onTap: _currentPage < _totalPages
                                ? () => _stepPage(1)
                                : null,
                            borderRadius: BorderRadius.circular(12),
                            child: Padding(
                              padding: const EdgeInsets.all(4),
                              child: Icon(
                                Icons.chevron_right,
                                size: 18,
                                color: _currentPage < _totalPages
                                    ? Colors.white
                                    : Colors.white30,
                              ),
                            ),
                          ),
                        ],
                      ),
                    ),
                  ),
              ],
            ),
          ),
        ],
      ),
    );
  }

  IconData _iconForFormat(String fmt) {
    switch (fmt.toLowerCase()) {
      case 'pdf':
        return Icons.picture_as_pdf_outlined;
      case 'jpg':
      case 'jpeg':
      case 'png':
        return Icons.image_outlined;
      default:
        return Icons.description_outlined;
    }
  }

  Widget _buildFileContent(DocumentAsset doc, File file) {
    final fmt = doc.format.toLowerCase();
    if (fmt == 'pdf') {
      return Stack(
        children: [
          PdfViewer.file(
            file.path,
            key: ValueKey('pdf_${doc.id}_${file.path}'),
            controller: _pdfController,
            params: PdfViewerParams(
              backgroundColor: const Color(0xFF0E1117),
              panEnabled: !_annotationMode,
              scaleEnabled: !_annotationMode,
              pageOverlaysBuilder: (ctx, pageRect, page) {
                final pageItems =
                    _annotationsForDoc(doc.id).itemsForPage(page.pageNumber);
                if (!_annotationMode && pageItems.isEmpty) {
                  return const <Widget>[];
                }
                return [
                  Positioned.fill(
                    child: VectorAnnotationCanvas(
                      items: pageItems,
                      editEnabled: _annotationMode,
                      activeTool: _activeTool,
                      activeColor: _activeColor,
                      activeStrokeWidth: _activeStrokeWidth,
                      onRequestText: _promptAnnotationText,
                      onChanged: (next) => _commitPageAnnotations(
                        doc.id,
                        page.pageNumber,
                        next,
                      ),
                    ),
                  ),
                ];
              },
              onViewerReady: (document, controller) {
                if (mounted) {
                  setState(() {
                    _totalPages = document.pages.length;
                    _currentPage = controller.pageNumber ?? 1;
                  });
                }
              },
              onPageChanged: (pageNumber) {
                if (mounted && pageNumber != null) {
                  setState(() => _currentPage = pageNumber);
                }
              },
            ),
          ),
          if (_totalPages > 1 && !_annotationMode) ...[
            Positioned(
              left: 0,
              top: 0,
              bottom: 0,
              width: 56,
              child: GestureDetector(
                behavior: HitTestBehavior.translucent,
                onTap: () => _stepPage(-1),
                child: const SizedBox.expand(),
              ),
            ),
            Positioned(
              right: 0,
              top: 0,
              bottom: 0,
              width: 56,
              child: GestureDetector(
                behavior: HitTestBehavior.translucent,
                onTap: () => _stepPage(1),
                child: const SizedBox.expand(),
              ),
            ),
          ],
        ],
      );
    }

    if (fmt == 'jpg' || fmt == 'jpeg' || fmt == 'png') {
      final pageItems = _annotationsForDoc(doc.id).itemsForPage(1);
      return Container(
        color: const Color(0xFF0E1117),
        alignment: Alignment.center,
        child: InteractiveViewer(
          minScale: 0.5,
          maxScale: 4.0,
          panEnabled: !_annotationMode,
          scaleEnabled: !_annotationMode,
          child: Stack(
            fit: StackFit.passthrough,
            children: [
              Image.file(
                file,
                key: ValueKey('img_${doc.id}'),
                fit: BoxFit.contain,
                errorBuilder: (ctx, err, _) => Center(
                  child: Text(
                    'Bild konnte nicht geladen werden:\n$err',
                    textAlign: TextAlign.center,
                    style: TextStyle(color: StageColors.red),
                  ),
                ),
              ),
              if (_annotationMode || pageItems.isNotEmpty)
                Positioned.fill(
                  child: VectorAnnotationCanvas(
                    items: pageItems,
                    editEnabled: _annotationMode,
                    activeTool: _activeTool,
                    activeColor: _activeColor,
                    activeStrokeWidth: _activeStrokeWidth,
                    onRequestText: _promptAnnotationText,
                    onChanged: (next) =>
                        _commitPageAnnotations(doc.id, 1, next),
                  ),
                ),
            ],
          ),
        ),
      );
    }

    return FutureBuilder<String>(
      future: file.readAsString(encoding: utf8),
      builder: (ctx, snap) {
        if (snap.connectionState != ConnectionState.done) {
          return const Center(child: CircularProgressIndicator());
        }
        return Container(
          color: const Color(0xFF0E1117),
          child: SingleChildScrollView(
            padding: const EdgeInsets.all(20),
            child: SelectableText(
              snap.data ?? '',
              style: TextStyle(
                fontSize: 18,
                height: 1.45,
                color: StageColors.textPrimary,
              ),
            ),
          ),
        );
      },
    );
  }

  Widget _buildEmptyState() {
    final editPrompt = Center(
      child: Padding(
        padding: const EdgeInsets.all(24),
        child: Column(
          mainAxisSize: MainAxisSize.min,
          children: [
            Icon(
              Icons.assignment_ind_outlined,
              size: 56,
              color: StageColors.textMuted,
            ),
            const SizedBox(height: 12),
            Text(
              'Kein persönliches Dokument für "${widget.user.displayName}" zugewiesen.',
              style: const TextStyle(fontSize: 18, fontWeight: FontWeight.w600),
              textAlign: TextAlign.center,
            ),
            const SizedBox(height: 8),
            Text(
              widget.otherBandDocumentCount > 0
                  ? 'Es werden ausschließlich persönliche Dokumente angezeigt.\n'
                      'Für andere Bandmitglieder sind ${widget.otherBandDocumentCount} Dokument(e) hinterlegt.'
                  : 'Weise ein bestehendes Dokument zu, hänge eine neue Datei an '
                      'oder öffne deinen persönlichen Songtext.',
              style: TextStyle(color: StageColors.textMuted),
              textAlign: TextAlign.center,
            ),
            const SizedBox(height: 18),
            Wrap(
              spacing: 10,
              runSpacing: 8,
              alignment: WrapAlignment.center,
              children: [
                if (widget.otherBandDocumentCount > 0)
                  FilledButton.icon(
                    onPressed: widget.onOpenAssignment,
                    icon: const Icon(Icons.assignment_ind_outlined),
                    label: const Text('Dokument zuweisen'),
                  ),
                FilledButton.tonalIcon(
                  onPressed: widget.onAttachDocument,
                  icon: const Icon(Icons.attach_file),
                  label: const Text('Neue Datei anhängen'),
                ),
                OutlinedButton.icon(
                  onPressed: widget.onSwitchToReflow,
                  icon: const Icon(Icons.text_fields),
                  label: const Text('Persönlicher Text'),
                ),
              ],
            ),
          ],
        ),
      ),
    );
    return EmptySheetBackground(
      mode: widget.emptyBackgroundMode,
      song: widget.song,
      editContent: editPrompt,
    );
  }

  Widget _buildMissingFileState(DocumentAsset doc) {
    return Center(
      child: Padding(
        padding: const EdgeInsets.all(24),
        child: Column(
          mainAxisSize: MainAxisSize.min,
          children: [
            Icon(
              Icons.warning_amber_rounded,
              size: 48,
              color: StageColors.amber,
            ),
            const SizedBox(height: 10),
            Text(
              'Datei lokal nicht vorhanden: "${doc.name}.${doc.format}"',
              style: const TextStyle(fontSize: 16, fontWeight: FontWeight.w600),
              textAlign: TextAlign.center,
            ),
            const SizedBox(height: 6),
            Text(
              'Prüfe beim BandHelper-Import, ob die Option „Dokumente kopieren“ aktiv war '
              'oder ob die Datei im Backup-Ordner fehlt.',
              style: TextStyle(color: StageColors.textMuted),
              textAlign: TextAlign.center,
            ),
          ],
        ),
      ),
    );
  }
}

class _FloatingPill extends StatelessWidget {
  const _FloatingPill({
    required this.child,
    this.padding = const EdgeInsets.symmetric(horizontal: 10, vertical: 5),
  });

  final Widget child;
  final EdgeInsetsGeometry padding;

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: padding,
      decoration: BoxDecoration(
        color: const Color(0xCC12151C),
        borderRadius: BorderRadius.circular(18),
        border: Border.all(color: Colors.white24, width: 1),
        boxShadow: const [
          BoxShadow(color: Color(0x66000000), blurRadius: 8),
        ],
      ),
      child: child,
    );
  }
}
