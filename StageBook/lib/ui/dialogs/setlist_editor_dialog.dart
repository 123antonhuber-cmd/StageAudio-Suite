import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:uuid/uuid.dart';

import '../../models/stagebook_models.dart';
import '../../utils/setlist_editor_logic.dart';
import '../../utils/setlist_timing.dart';
import '../theme/stage_theme.dart';
import '../widgets/setlist_board_view.dart';

enum _EditorViewMode { list, board }

class SetlistEditorDialog extends StatefulWidget {
  const SetlistEditorDialog({
    super.key,
    this.existingSetlist,
    required this.allSongs,
    required this.songsById,
    this.allSetlists = const <Setlist>[],
    this.defaultSongDurationSec = kDefaultSongDurationSec,
    this.initialTargetSetDurationMin = 45,
    this.onTargetSetDurationChanged,
    required this.onSave,
    this.onDelete,
  });

  final Setlist? existingSetlist;
  final List<Song> allSongs;
  final Map<String, Song> songsById;
  final List<Setlist> allSetlists;
  final int defaultSongDurationSec;
  final int initialTargetSetDurationMin;
  final ValueChanged<int>? onTargetSetDurationChanged;
  final Future<void> Function(Setlist setlist) onSave;
  final Future<void> Function()? onDelete;

  @override
  State<SetlistEditorDialog> createState() => _SetlistEditorDialogState();
}

class _SetlistEditorDialogState extends State<SetlistEditorDialog> {
  static const String _endTargetId = '__END__';
  static const int _maxHistory = 40;
  static const List<int> _targetMinutePresets = [0, 30, 40, 45, 50, 60];
  static const List<String> _singerFilters = [
    'Alle',
    'Frau',
    'Toni',
    'Jörg',
    'Wolfi',
    'Frank',
    'Instrumental',
  ];

  final _uuid = const Uuid();
  late final TextEditingController _nameCtrl;
  late final TextEditingController _searchCtrl;
  final FocusNode _searchFocusNode = FocusNode();

  late List<SetlistEntry> _entries;
  late bool _isFavorite;
  late int _targetSetDurationMin;
  final Set<String> _collapsedSetIds = <String>{};
  String _targetSetEntryId = _endTargetId;
  bool _compactRows = false;
  bool _showWarnings = true;
  bool _showPoolInBoard = true;
  _EditorViewMode _viewMode = _EditorViewMode.list;
  double _splitRatio = 0.55;

  // Multi-select state
  bool _leftMultiSelect = false;
  final Set<String> _selectedLeftEntryIds = <String>{};
  int? _lastLeftSelectedVisIdx;

  bool _rightMultiSelect = false;
  final Set<String> _selectedRightSongIds = <String>{};
  int? _lastRightSelectedIdx;

  // Undo / Redo stacks of deep-copied entry lists
  final List<List<SetlistEntry>> _undoStack = <List<SetlistEntry>>[];
  final List<List<SetlistEntry>> _redoStack = <List<SetlistEntry>>[];

  // Right-pane filters
  String _addSongFilter = '';
  bool _onlyUnassigned = false;
  bool _onlyActiveSongs = true;
  String _singerFilter = 'Alle';

  @override
  void initState() {
    super.initState();
    _nameCtrl = TextEditingController(text: widget.existingSetlist?.name ?? '');
    _searchCtrl = TextEditingController();
    _isFavorite = widget.existingSetlist?.isFavorite ?? false;
    _targetSetDurationMin = widget.initialTargetSetDurationMin.clamp(0, 180);
    _entries = widget.existingSetlist != null
        ? _deepCopyEntries(widget.existingSetlist!.entries)
        : <SetlistEntry>[];

    final firstSet = _entries.cast<SetlistEntry?>().firstWhere(
          (e) => e?.entryType == SetlistEntryType.setBreak,
          orElse: () => null,
        );
    if (firstSet != null) {
      _targetSetEntryId = firstSet.id;
    }
  }

  @override
  void dispose() {
    _nameCtrl.dispose();
    _searchCtrl.dispose();
    _searchFocusNode.dispose();
    super.dispose();
  }

  List<SetlistEntry> _deepCopyEntries(List<SetlistEntry> source) {
    return source
        .map((e) => SetlistEntry(
              id: e.id,
              entryType: e.entryType,
              songId: e.songId,
              label: e.label,
            ))
        .toList();
  }

  void _pushUndoSnapshot() {
    _undoStack.add(_deepCopyEntries(_entries));
    if (_undoStack.length > _maxHistory) {
      _undoStack.removeAt(0);
    }
    _redoStack.clear();
  }

  void _undo() {
    if (_undoStack.isEmpty) return;
    setState(() {
      _redoStack.add(_deepCopyEntries(_entries));
      _entries = _undoStack.removeLast();
      _sanitizeStateAfterEntriesChange();
    });
  }

  void _redo() {
    if (_redoStack.isEmpty) return;
    setState(() {
      _undoStack.add(_deepCopyEntries(_entries));
      _entries = _redoStack.removeLast();
      _sanitizeStateAfterEntriesChange();
    });
  }

  void _sanitizeStateAfterEntriesChange() {
    final existingSetIds = _entries
        .where((e) => e.entryType == SetlistEntryType.setBreak)
        .map((e) => e.id)
        .toSet();
    final existingEntryIds = _entries.map((e) => e.id).toSet();
    _collapsedSetIds.removeWhere((id) => !existingSetIds.contains(id));
    _selectedLeftEntryIds.removeWhere((id) => !existingEntryIds.contains(id));
    if (_targetSetEntryId != _endTargetId &&
        !existingSetIds.contains(_targetSetEntryId)) {
      _targetSetEntryId = _endTargetId;
    }
  }

  String _effectiveTargetId() {
    if (_targetSetEntryId == _endTargetId) return _endTargetId;
    final exists = _entries.any(
      (e) =>
          e.entryType == SetlistEntryType.setBreak &&
          e.id == _targetSetEntryId,
    );
    return exists ? _targetSetEntryId : _endTargetId;
  }

  String? _nullableTargetId() {
    final eff = _effectiveTargetId();
    return eff == _endTargetId ? null : eff;
  }

  int _nextSetNumber() =>
      _entries.where((e) => e.entryType == SetlistEntryType.setBreak).length + 1;

  Future<void> _addMarker(SetlistEntryType type) async {
    final labelCtrl = TextEditingController(
      text: type == SetlistEntryType.pause
          ? 'Pause'
          : 'Set ${_nextSetNumber()}',
    );
    final ok = await showDialog<bool>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: Text(
          type == SetlistEntryType.pause ? 'Pause hinzufügen' : 'Set-Platzhalter',
        ),
        content: TextField(
          controller: labelCtrl,
          autofocus: true,
          decoration: const InputDecoration(labelText: 'Bezeichnung'),
          onSubmitted: (_) => Navigator.pop(ctx, true),
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.pop(ctx, false),
            child: const Text('Abbrechen'),
          ),
          FilledButton(
            onPressed: () => Navigator.pop(ctx, true),
            child: const Text('Hinzufügen'),
          ),
        ],
      ),
    );
    final label = labelCtrl.text.trim();
    labelCtrl.dispose();
    if (ok == true && label.isNotEmpty && mounted) {
      final newId = _uuid.v4();
      setState(() {
        _pushUndoSnapshot();
        _entries.add(SetlistEntry(
          id: newId,
          entryType: type,
          label: label,
        ));
        if (type == SetlistEntryType.setBreak) {
          _targetSetEntryId = newId;
        }
      });
    }
  }

  Future<void> _renameMarker(SetlistEntry entry) async {
    final labelCtrl = TextEditingController(text: entry.label);
    final ok = await showDialog<bool>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: Text(
          entry.entryType == SetlistEntryType.pause
              ? 'Pause umbenennen'
              : 'Setnamen bearbeiten',
        ),
        content: TextField(
          controller: labelCtrl,
          autofocus: true,
          decoration: const InputDecoration(labelText: 'Neuer Name'),
          onSubmitted: (_) => Navigator.pop(ctx, true),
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
    final label = labelCtrl.text.trim();
    labelCtrl.dispose();
    if (ok == true && label.isNotEmpty && mounted) {
      setState(() {
        _pushUndoSnapshot();
        entry.label = label;
      });
    }
  }

  Future<void> _openImportSetDialog() async {
    final candidates = widget.allSetlists
        .where((sl) => !sl.isDeleted && sl.id != widget.existingSetlist?.id)
        .toList();

    final selected = await showDialog<List<SetlistEntry>>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: const Row(
          children: [
            Icon(Icons.playlist_add_check, color: StageColors.cyan),
            SizedBox(width: 8),
            Text('Set aus anderer Setlist importieren'),
          ],
        ),
        content: SizedBox(
          width: 540,
          height: 440,
          child: candidates.isEmpty
              ? const Center(
                  child: Text(
                    'Keine weiteren Setlists vorhanden.',
                    style: TextStyle(color: StageColors.textMuted),
                  ),
                )
              : ListView(
                  children: [
                    for (final sl in candidates) ...[
                      Padding(
                        padding: const EdgeInsets.fromLTRB(4, 10, 4, 4),
                        child: Text(
                          sl.name,
                          style: const TextStyle(
                            fontSize: 13,
                            fontWeight: FontWeight.w800,
                            color: StageColors.cyan,
                          ),
                        ),
                      ),
                      ...extractSetSections(
                        sl.entries,
                        widget.songsById,
                        defaultSongDurationSec: widget.defaultSongDurationSec,
                      ).where((sec) => !sec.isPause).map((sec) {
                        return ListTile(
                          dense: true,
                          shape: RoundedRectangleBorder(
                            borderRadius: BorderRadius.circular(8),
                          ),
                          leading: const Icon(
                            Icons.layers_outlined,
                            size: 18,
                            color: Color(0xFF93C5FD),
                          ),
                          title: Text(sec.label),
                          subtitle: Text(
                            '${sec.songCount} Songs • ${formatDurationClock(sec.durationSec)}',
                            style: const TextStyle(fontSize: 11),
                          ),
                          trailing: const Icon(
                            Icons.download_outlined,
                            size: 18,
                            color: StageColors.cyan,
                          ),
                          onTap: () {
                            final cloned = extractSetBlockEntries(
                              entries: sl.entries,
                              setHeaderIndex: sec.headerIndex,
                              idGenerator: () => _uuid.v4(),
                            );
                            Navigator.pop(ctx, cloned);
                          },
                        );
                      }),
                      const Divider(height: 1),
                    ],
                  ],
                ),
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.pop(ctx),
            child: const Text('Schließen'),
          ),
        ],
      ),
    );

    if (selected != null && selected.isNotEmpty && mounted) {
      setState(() {
        _pushUndoSnapshot();
        _entries.addAll(selected);
        final first = selected.first;
        if (first.entryType == SetlistEntryType.setBreak) {
          _targetSetEntryId = first.id;
        }
      });
    }
  }

  void _toggleCollapseSet(String setId) {
    setState(() {
      if (_collapsedSetIds.contains(setId)) {
        _collapsedSetIds.remove(setId);
      } else {
        _collapsedSetIds.add(setId);
      }
    });
  }

  void _toggleAllMiniView(List<SetlistSectionInfo> setBreaks) {
    setState(() {
      final allIds = setBreaks.map((s) => s.entryId).toSet();
      final allCollapsed =
          allIds.isNotEmpty && allIds.every(_collapsedSetIds.contains);
      if (allCollapsed) {
        _collapsedSetIds.clear();
      } else {
        _collapsedSetIds
          ..clear()
          ..addAll(allIds);
      }
    });
  }

  List<SetlistEntry> _buildEntriesForSongs(List<Song> songs) {
    return songs
        .map((s) => SetlistEntry(
              id: _uuid.v4(),
              entryType: SetlistEntryType.song,
              songId: s.id,
            ))
        .toList();
  }

  void _insertSongsIntoSet(List<Song> songs, String? targetSetHeaderId) {
    if (songs.isEmpty) return;
    setState(() {
      _pushUndoSnapshot();
      _entries = insertMultipleSongsIntoSet(
        entries: _entries,
        newEntries: _buildEntriesForSongs(songs),
        targetSetEntryId: targetSetHeaderId,
      );
    });
  }

  void _insertSongsBeforeIndex(List<Song> songs, int realIndex) {
    if (songs.isEmpty) return;
    setState(() {
      _pushUndoSnapshot();
      _entries = insertEntriesAtIndex(
        entries: _entries,
        newEntries: _buildEntriesForSongs(songs),
        index: realIndex,
      );
    });
  }

  void _insertSong(Song song) => _insertSongsIntoSet([song], _nullableTargetId());

  void _moveEntry(int realIndex, String targetId) {
    setState(() {
      _pushUndoSnapshot();
      _entries = moveEntryToSet(
        entries: _entries,
        fromIndex: realIndex,
        targetSetEntryId: targetId == _endTargetId ? null : targetId,
      );
    });
  }

  void _moveEntryIdToSet(String entryId, String? targetSetHeaderId) {
    final idx = _entries.indexWhere((e) => e.id == entryId);
    if (idx < 0) return;
    setState(() {
      _pushUndoSnapshot();
      _entries = moveEntryToSet(
        entries: _entries,
        fromIndex: idx,
        targetSetEntryId: targetSetHeaderId,
      );
    });
  }

  void _moveEntryBefore(String sourceEntryId, String targetEntryId) {
    if (sourceEntryId == targetEntryId) return;
    setState(() {
      _pushUndoSnapshot();
      _entries = moveEntryBeforeEntry(
        entries: _entries,
        sourceEntryId: sourceEntryId,
        targetEntryId: targetEntryId,
      );
    });
  }

  void _removeEntryAt(int realIndex) {
    setState(() {
      _pushUndoSnapshot();
      _entries.removeAt(realIndex);
      _sanitizeStateAfterEntriesChange();
    });
  }

  void _moveSelectedLeftToSet(String targetId) {
    if (_selectedLeftEntryIds.isEmpty) return;
    setState(() {
      _pushUndoSnapshot();
      _entries = moveMultipleEntriesToSet(
        entries: _entries,
        entryIds: _selectedLeftEntryIds,
        targetSetEntryId: targetId == _endTargetId ? null : targetId,
      );
      _selectedLeftEntryIds.clear();
      _lastLeftSelectedVisIdx = null;
    });
  }

  void _removeSelectedLeftEntries() {
    if (_selectedLeftEntryIds.isEmpty) return;
    setState(() {
      _pushUndoSnapshot();
      _entries.removeWhere(
        (e) =>
            e.entryType == SetlistEntryType.song &&
            _selectedLeftEntryIds.contains(e.id),
      );
      _selectedLeftEntryIds.clear();
      _lastLeftSelectedVisIdx = null;
      _sanitizeStateAfterEntriesChange();
    });
  }

  void _toggleLeftSelection(
    String entryId,
    int visIdx,
    List<int> visibleIndices,
  ) {
    final isShift = HardwareKeyboard.instance.isShiftPressed;
    setState(() {
      if (isShift && _lastLeftSelectedVisIdx != null) {
        final start = _lastLeftSelectedVisIdx! < visIdx
            ? _lastLeftSelectedVisIdx!
            : visIdx;
        final end = _lastLeftSelectedVisIdx! > visIdx
            ? _lastLeftSelectedVisIdx!
            : visIdx;
        for (var i = start; i <= end; i++) {
          final e = _entries[visibleIndices[i]];
          if (e.entryType == SetlistEntryType.song) {
            _selectedLeftEntryIds.add(e.id);
          }
        }
      } else {
        if (_selectedLeftEntryIds.contains(entryId)) {
          _selectedLeftEntryIds.remove(entryId);
        } else {
          _selectedLeftEntryIds.add(entryId);
        }
      }
      _lastLeftSelectedVisIdx = visIdx;
    });
  }

  void _toggleRightSelection(
    String songId,
    int index,
    List<Song> filteredSongs,
  ) {
    final isShift = HardwareKeyboard.instance.isShiftPressed;
    setState(() {
      if (isShift && _lastRightSelectedIdx != null) {
        final start =
            _lastRightSelectedIdx! < index ? _lastRightSelectedIdx! : index;
        final end =
            _lastRightSelectedIdx! > index ? _lastRightSelectedIdx! : index;
        for (var i = start; i <= end; i++) {
          _selectedRightSongIds.add(filteredSongs[i].id);
        }
      } else {
        if (_selectedRightSongIds.contains(songId)) {
          _selectedRightSongIds.remove(songId);
        } else {
          _selectedRightSongIds.add(songId);
        }
      }
      _lastRightSelectedIdx = index;
    });
  }

  bool _matchesSingerFilter(Song s) {
    if (_singerFilter == 'Alle') return true;
    final p = s.primarySinger.toLowerCase();
    switch (_singerFilter) {
      case 'Frau':
        return p.contains('frau') ||
            p.contains('sängerin') ||
            p.contains('bianca') ||
            p.contains('kessy');
      case 'Toni':
        return p.contains('toni');
      case 'Jörg':
        return p.contains('jörg') || p.contains('joerg') || p.contains('fuegi');
      case 'Wolfi':
        return p.contains('wolfi');
      case 'Frank':
        return p.contains('frank');
      case 'Instrumental':
        return p.contains('instrumental') || p.contains('intrumental');
      default:
        return true;
    }
  }

  int _totalDurationSec() {
    var total = 0;
    for (final e in _entries) {
      if (e.entryType != SetlistEntryType.song) continue;
      final song = widget.songsById[e.songId];
      if (song == null || song.isDeleted) continue;
      total += song.durationSec > 0
          ? song.durationSec
          : widget.defaultSongDurationSec;
    }
    return total;
  }

  int _totalSongCount() {
    var count = 0;
    for (final e in _entries) {
      if (e.entryType != SetlistEntryType.song) continue;
      final song = widget.songsById[e.songId];
      if (song != null && !song.isDeleted) count++;
    }
    return count;
  }

  Widget _buildHeaderPill({
    required IconData icon,
    required String text,
    required Color color,
  }) {
    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 8, vertical: 4),
      decoration: BoxDecoration(
        color: color.withValues(alpha: 0.14),
        borderRadius: BorderRadius.circular(14),
        border: Border.all(color: color.withValues(alpha: 0.45)),
      ),
      child: Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          Icon(icon, size: 13, color: color),
          const SizedBox(width: 4),
          Text(
            text,
            style: TextStyle(
              fontSize: 11.5,
              fontWeight: FontWeight.w700,
              color: color,
              fontFeatures: const [FontFeature.tabularFigures()],
            ),
          ),
        ],
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    final size = MediaQuery.sizeOf(context);
    final dialogW = (size.width - 28).clamp(360.0, 1400.0);
    final dialogH = (size.height - 24).clamp(480.0, 960.0);
    final isNew = widget.existingSetlist == null;

    final sections = extractSetSections(
      _entries,
      widget.songsById,
      defaultSongDurationSec: widget.defaultSongDurationSec,
    );
    final sectionById = {for (final s in sections) s.entryId: s};
    final setBreakSections = sections.where((s) => !s.isPause).toList();
    final allCollapsed = setBreakSections.isNotEmpty &&
        setBreakSections.every((s) => _collapsedSetIds.contains(s.entryId));

    final visibleIndices = buildVisibleEntryIndices(_entries, _collapsedSetIds);
    final songCounts = countSongsInSetlist(_entries);
    final songSets = songSetNamesMap(_entries);
    final warningsByEntryId = analyzeSetlistWarnings(_entries, widget.songsById);
    final noticeCount = warningsByEntryId.values.fold<int>(
      0,
      (sum, list) =>
          sum +
          list
              .where((w) =>
                  w.kind == PlanningWarningKind.singerStreak ||
                  w.kind == PlanningWarningKind.guitarSwitch)
              .length,
    );

    final boardColumns = buildBoardColumns(
      _entries,
      widget.songsById,
      defaultSongDurationSec: widget.defaultSongDurationSec,
    );

    final effectiveTarget = _effectiveTargetId();
    final totalSongs = _totalSongCount();
    final totalDurSec = _totalDurationSec();

    final realOrdinals = <int, int>{};
    var ordCounter = 0;
    for (var i = 0; i < _entries.length; i++) {
      final e = _entries[i];
      if (e.entryType == SetlistEntryType.setBreak) {
        ordCounter = 0; // Restart numbering for each set
      } else if (e.entryType == SetlistEntryType.song) {
        final song = widget.songsById[e.songId];
        if (song != null && !song.isDeleted) {
          ordCounter++;
          realOrdinals[i] = ordCounter;
        }
      }
    }

    final query = _addSongFilter.trim().toLowerCase();
    final baseSongs = widget.allSongs
        .where((s) => !s.isDeleted && (!_onlyActiveSongs || s.active))
        .toList();
    final unassignedCount =
        baseSongs.where((s) => (songCounts[s.id] ?? 0) == 0).length;

    final filteredSongs = baseSongs.where((s) {
      if (_onlyUnassigned && (songCounts[s.id] ?? 0) > 0) return false;
      if (!_matchesSingerFilter(s)) return false;
      if (query.isNotEmpty) {
        final match = s.title.toLowerCase().contains(query) ||
            s.artist.toLowerCase().contains(query) ||
            s.primarySinger.toLowerCase().contains(query) ||
            s.musicalKey.toLowerCase().contains(query) ||
            s.tags.any((t) => t.toLowerCase().contains(query));
        if (!match) return false;
      }
      return true;
    }).toList();

    final showRightPane =
        _viewMode == _EditorViewMode.list || _showPoolInBoard;

    return CallbackShortcuts(
      bindings: <ShortcutActivator, VoidCallback>{
        const SingleActivator(LogicalKeyboardKey.keyZ, control: true): _undo,
        const SingleActivator(LogicalKeyboardKey.keyZ, meta: true): _undo,
        const SingleActivator(LogicalKeyboardKey.keyY, control: true): _redo,
        const SingleActivator(
          LogicalKeyboardKey.keyZ,
          control: true,
          shift: true,
        ): _redo,
        const SingleActivator(
          LogicalKeyboardKey.keyZ,
          meta: true,
          shift: true,
        ): _redo,
        const SingleActivator(LogicalKeyboardKey.keyF, control: true): () {
          if (_viewMode == _EditorViewMode.board && !_showPoolInBoard) {
            setState(() => _showPoolInBoard = true);
          }
          _searchFocusNode.requestFocus();
        },
        const SingleActivator(LogicalKeyboardKey.keyF, meta: true): () {
          if (_viewMode == _EditorViewMode.board && !_showPoolInBoard) {
            setState(() => _showPoolInBoard = true);
          }
          _searchFocusNode.requestFocus();
        },
      },
      child: Focus(
        autofocus: false,
        child: Dialog(
          backgroundColor: StageColors.bgSurface,
          surfaceTintColor: Colors.transparent,
          insetPadding:
              const EdgeInsets.symmetric(horizontal: 14, vertical: 12),
          shape: RoundedRectangleBorder(
            borderRadius: BorderRadius.circular(14),
            side: const BorderSide(color: StageColors.border),
          ),
          child: SizedBox(
            width: dialogW,
            height: dialogH,
            child: Padding(
              padding: const EdgeInsets.fromLTRB(14, 10, 14, 10),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.stretch,
                children: [
                  // === TOP HEADER BAR ===
                  Row(
                    children: [
                      const Icon(
                        Icons.queue_music,
                        color: StageColors.cyan,
                        size: 22,
                      ),
                      const SizedBox(width: 8),
                      Expanded(
                        child: TextField(
                          controller: _nameCtrl,
                          style: const TextStyle(
                            fontSize: 14,
                            fontWeight: FontWeight.w700,
                          ),
                          decoration: InputDecoration(
                            labelText: isNew
                                ? 'Neue Setlist — Name *'
                                : 'Setlist-Name *',
                            contentPadding: const EdgeInsets.symmetric(
                              horizontal: 10,
                              vertical: 8,
                            ),
                          ),
                        ),
                      ),
                      const SizedBox(width: 8),
                      SegmentedButton<_EditorViewMode>(
                        showSelectedIcon: false,
                        style: SegmentedButton.styleFrom(
                          visualDensity: VisualDensity.compact,
                          padding: const EdgeInsets.symmetric(horizontal: 8),
                        ),
                        segments: const [
                          ButtonSegment(
                            value: _EditorViewMode.list,
                            icon: Icon(Icons.view_list, size: 16),
                            label: Text('Liste'),
                          ),
                          ButtonSegment(
                            value: _EditorViewMode.board,
                            icon: Icon(Icons.dashboard_outlined, size: 16),
                            label: Text('Board'),
                          ),
                        ],
                        selected: {_viewMode},
                        onSelectionChanged: (sel) =>
                            setState(() => _viewMode = sel.first),
                      ),
                      const SizedBox(width: 4),
                      IconButton(
                        tooltip: 'Rückgängig (Strg+Z)',
                        visualDensity: VisualDensity.compact,
                        icon: const Icon(Icons.undo, size: 19),
                        onPressed: _undoStack.isNotEmpty ? _undo : null,
                      ),
                      IconButton(
                        tooltip: 'Wiederholen (Strg+Y)',
                        visualDensity: VisualDensity.compact,
                        icon: const Icon(Icons.redo, size: 19),
                        onPressed: _redoStack.isNotEmpty ? _redo : null,
                      ),
                    ],
                  ),
                  const SizedBox(height: 6),

                  // === STATUS & CONTROLS ROW ===
                  Wrap(
                    spacing: 6,
                    runSpacing: 5,
                    crossAxisAlignment: WrapCrossAlignment.center,
                    children: [
                      FilterChip(
                        visualDensity: VisualDensity.compact,
                        avatar: Icon(
                          _isFavorite ? Icons.star : Icons.star_border,
                          size: 15,
                          color: _isFavorite
                              ? StageColors.amber
                              : StageColors.textMuted,
                        ),
                        label: const Text(
                          'Favorit',
                          style: TextStyle(fontSize: 11.5),
                        ),
                        selected: _isFavorite,
                        onSelected: (v) => setState(() => _isFavorite = v),
                      ),
                      _buildHeaderPill(
                        icon: Icons.music_note,
                        text: '$totalSongs Songs',
                        color: StageColors.cyan,
                      ),
                      _buildHeaderPill(
                        icon: Icons.layers_outlined,
                        text: '${setBreakSections.length} Sets',
                        color: const Color(0xFF93C5FD),
                      ),
                      _buildHeaderPill(
                        icon: Icons.schedule,
                        text: 'Gesamt ${formatDurationClock(totalDurSec)}',
                        color: StageColors.amber,
                      ),
                      if (baseSongs.isNotEmpty)
                        _buildHeaderPill(
                          icon: Icons.inbox_outlined,
                          text: '$unassignedCount unverteilt',
                          color: unassignedCount > 0
                              ? StageColors.green
                              : StageColors.textMuted,
                        ),
                      PopupMenuButton<int>(
                        tooltip: 'Ziel-Dauer pro Set einstellen',
                        color: StageColors.bgElevated,
                        onSelected: (min) {
                          setState(() => _targetSetDurationMin = min);
                          widget.onTargetSetDurationChanged?.call(min);
                        },
                        itemBuilder: (_) => _targetMinutePresets
                            .map((m) => PopupMenuItem<int>(
                                  value: m,
                                  child: Text(
                                    m == 0 ? 'Ziel-Dauer: Aus' : 'Ziel: $m min',
                                  ),
                                ))
                            .toList(),
                        child: Container(
                          padding: const EdgeInsets.symmetric(
                            horizontal: 8,
                            vertical: 4,
                          ),
                          decoration: BoxDecoration(
                            color: StageColors.bgElevated,
                            borderRadius: BorderRadius.circular(14),
                            border: Border.all(color: StageColors.border),
                          ),
                          child: Row(
                            mainAxisSize: MainAxisSize.min,
                            children: [
                              const Icon(
                                Icons.flag_outlined,
                                size: 13,
                                color: StageColors.textMuted,
                              ),
                              const SizedBox(width: 4),
                              Text(
                                _targetSetDurationMin == 0
                                    ? 'Ziel: Aus'
                                    : 'Ziel: $_targetSetDurationMin min',
                                style: const TextStyle(
                                  fontSize: 11.5,
                                  fontWeight: FontWeight.w600,
                                ),
                              ),
                              const Icon(Icons.arrow_drop_down, size: 15),
                            ],
                          ),
                        ),
                      ),
                      FilterChip(
                        visualDensity: VisualDensity.compact,
                        avatar: Icon(
                          Icons.warning_amber_rounded,
                          size: 14,
                          color: noticeCount > 0
                              ? StageColors.amber
                              : StageColors.textMuted,
                        ),
                        label: Text(
                          noticeCount > 0
                              ? 'Hinweise ($noticeCount)'
                              : 'Hinweise',
                          style: const TextStyle(fontSize: 11.5),
                        ),
                        selected: _showWarnings,
                        onSelected: (v) => setState(() => _showWarnings = v),
                      ),
                      if (_viewMode == _EditorViewMode.board)
                        FilterChip(
                          visualDensity: VisualDensity.compact,
                          avatar: const Icon(Icons.library_music, size: 14),
                          label: const Text(
                            'Song-Pool',
                            style: TextStyle(fontSize: 11.5),
                          ),
                          selected: _showPoolInBoard,
                          onSelected: (v) =>
                              setState(() => _showPoolInBoard = v),
                        ),
                    ],
                  ),
                  const SizedBox(height: 8),

                  // === RESIZABLE SPLIT BODY ===
                  Expanded(
                    child: LayoutBuilder(
                      builder: (context, constraints) {
                        const splitterW = 10.0;
                        final totalW = constraints.maxWidth;
                        final leftW = showRightPane
                            ? ((totalW - splitterW) * _splitRatio).clamp(
                                (totalW * 0.36).clamp(240.0, totalW - 220.0),
                                (totalW * 0.76).clamp(260.0, totalW - 220.0),
                              )
                            : totalW;

                        final leftNarrow = leftW < 540;

                        return Row(
                          children: [
                            SizedBox(
                              width: leftW,
                              child: _viewMode == _EditorViewMode.board
                                  ? _buildBoardPane(
                                      boardColumns: boardColumns,
                                      songCounts: songCounts,
                                      warningsByEntryId: warningsByEntryId,
                                    )
                                  : _buildListPane(
                                      sections: sections,
                                      sectionById: sectionById,
                                      setBreakSections: setBreakSections,
                                      allCollapsed: allCollapsed,
                                      visibleIndices: visibleIndices,
                                      songCounts: songCounts,
                                      warningsByEntryId: warningsByEntryId,
                                      effectiveTarget: effectiveTarget,
                                      realOrdinals: realOrdinals,
                                      isNarrow: leftNarrow,
                                    ),
                            ),
                            if (showRightPane) ...[
                              MouseRegion(
                                cursor: SystemMouseCursors.resizeColumn,
                                child: GestureDetector(
                                  behavior: HitTestBehavior.opaque,
                                  onHorizontalDragUpdate: (details) {
                                    if (totalW <= 100) return;
                                    setState(() {
                                      _splitRatio = (_splitRatio +
                                              details.delta.dx / totalW)
                                          .clamp(0.36, 0.76);
                                    });
                                  },
                                  child: SizedBox(
                                    width: splitterW,
                                    child: Center(
                                      child: Container(
                                        width: 3,
                                        height: 52,
                                        decoration: BoxDecoration(
                                          color: StageColors.border,
                                          borderRadius:
                                              BorderRadius.circular(2),
                                        ),
                                      ),
                                    ),
                                  ),
                                ),
                              ),
                              Expanded(
                                child: _buildRightSongPool(
                                  setBreakSections: setBreakSections,
                                  effectiveTarget: effectiveTarget,
                                  filteredSongs: filteredSongs,
                                  unassignedCount: unassignedCount,
                                  songCounts: songCounts,
                                  songSets: songSets,
                                ),
                              ),
                            ],
                          ],
                        );
                      },
                    ),
                  ),

                  const SizedBox(height: 8),

                  // === BOTTOM FOOTER BAR ===
                  Row(
                    children: [
                      if (!isNew && widget.onDelete != null)
                        TextButton.icon(
                          onPressed: () async {
                            final ok = await showDialog<bool>(
                              context: context,
                              builder: (ctx) => AlertDialog(
                                title: const Text('Setlist löschen?'),
                                content: Text(
                                  '"${widget.existingSetlist!.name}" wird in den Papierkorb verschoben.',
                                ),
                                actions: [
                                  TextButton(
                                    onPressed: () => Navigator.pop(ctx, false),
                                    child: const Text('Abbrechen'),
                                  ),
                                  FilledButton(
                                    onPressed: () => Navigator.pop(ctx, true),
                                    style: FilledButton.styleFrom(
                                      backgroundColor: StageColors.red,
                                    ),
                                    child: const Text('Löschen'),
                                  ),
                                ],
                              ),
                            );
                            if (ok == true) {
                              await widget.onDelete!();
                              if (context.mounted) Navigator.pop(context);
                            }
                          },
                          style: TextButton.styleFrom(
                            foregroundColor: StageColors.red,
                          ),
                          icon: const Icon(Icons.delete_outline, size: 18),
                          label: const Text('In Papierkorb'),
                        ),
                      const Spacer(),
                      TextButton(
                        onPressed: () => Navigator.pop(context),
                        child: const Text('Abbrechen'),
                      ),
                      const SizedBox(width: 8),
                      FilledButton.icon(
                        onPressed: () async {
                          final name = _nameCtrl.text.trim();
                          if (name.isEmpty) return;
                          final sl = widget.existingSetlist ??
                              Setlist(id: _uuid.v4(), name: name);
                          sl
                            ..name = name
                            ..entries = _entries
                            ..isFavorite = _isFavorite;
                          await widget.onSave(sl);
                          if (context.mounted) Navigator.pop(context);
                        },
                        icon: const Icon(Icons.save_outlined, size: 18),
                        label: const Text('Speichern'),
                      ),
                    ],
                  ),
                ],
              ),
            ),
          ),
        ),
      ),
    );
  }

  Widget _buildBoardPane({
    required List<BoardColumnData> boardColumns,
    required Map<String, int> songCounts,
    required Map<String, List<EntryPlanningWarning>> warningsByEntryId,
  }) {
    return Container(
      decoration: BoxDecoration(
        color: StageColors.bgMain,
        borderRadius: BorderRadius.circular(10),
        border: Border.all(color: StageColors.border),
      ),
      child: Column(
        children: [
          Container(
            width: double.infinity,
            padding: const EdgeInsets.symmetric(horizontal: 8, vertical: 6),
            decoration: const BoxDecoration(
              color: StageColors.bgElevated,
              borderRadius: BorderRadius.vertical(top: Radius.circular(9)),
              border: Border(bottom: BorderSide(color: StageColors.border)),
            ),
            child: Wrap(
              spacing: 6,
              runSpacing: 4,
              crossAxisAlignment: WrapCrossAlignment.center,
              children: [
                FilledButton.tonalIcon(
                  style: FilledButton.styleFrom(
                    visualDensity: VisualDensity.compact,
                    padding: const EdgeInsets.symmetric(
                      horizontal: 10,
                      vertical: 6,
                    ),
                  ),
                  onPressed: () => _addMarker(SetlistEntryType.setBreak),
                  icon: const Icon(Icons.layers_outlined, size: 16),
                  label: const Text('+ Set'),
                ),
                OutlinedButton.icon(
                  style: OutlinedButton.styleFrom(
                    visualDensity: VisualDensity.compact,
                    padding: const EdgeInsets.symmetric(
                      horizontal: 10,
                      vertical: 6,
                    ),
                  ),
                  onPressed: () => _addMarker(SetlistEntryType.pause),
                  icon: const Icon(Icons.coffee_outlined, size: 15),
                  label: const Text('+ Pause'),
                ),
                OutlinedButton.icon(
                  style: OutlinedButton.styleFrom(
                    visualDensity: VisualDensity.compact,
                    padding: const EdgeInsets.symmetric(
                      horizontal: 10,
                      vertical: 6,
                    ),
                  ),
                  onPressed: _openImportSetDialog,
                  icon: const Icon(Icons.playlist_add_check, size: 16),
                  label: const Text('Set importieren'),
                ),
              ],
            ),
          ),
          Expanded(
            child: SetlistBoardView(
              entries: _entries,
              songsById: widget.songsById,
              columns: boardColumns,
              songCounts: songCounts,
              warningsByEntryId: warningsByEntryId,
              showWarnings: _showWarnings,
              targetSetEntryId: _nullableTargetId(),
              targetSetDurationMin: _targetSetDurationMin,
              onSelectTargetSet: (id) {
                setState(() => _targetSetEntryId = id ?? _endTargetId);
              },
              onRenameSet: (id) {
                final entry = _entries.cast<SetlistEntry?>().firstWhere(
                      (e) => e?.id == id,
                      orElse: () => null,
                    );
                if (entry != null) _renameMarker(entry);
              },
              onDeleteSet: _removeEntryAt,
              onAddSet: () => _addMarker(SetlistEntryType.setBreak),
              onRemoveEntryAt: _removeEntryAt,
              onMoveEntryBefore: _moveEntryBefore,
              onMoveEntryToSet: _moveEntryIdToSet,
              onInsertSongsBefore: _insertSongsBeforeIndex,
              onInsertSongsIntoSet: _insertSongsIntoSet,
            ),
          ),
        ],
      ),
    );
  }

  Widget _buildListPane({
    required List<SetlistSectionInfo> sections,
    required Map<String, SetlistSectionInfo> sectionById,
    required List<SetlistSectionInfo> setBreakSections,
    required bool allCollapsed,
    required List<int> visibleIndices,
    required Map<String, int> songCounts,
    required Map<String, List<EntryPlanningWarning>> warningsByEntryId,
    required String effectiveTarget,
    required Map<int, int> realOrdinals,
    required bool isNarrow,
  }) {
    return Container(
      decoration: BoxDecoration(
        color: StageColors.bgMain,
        borderRadius: BorderRadius.circular(10),
        border: Border.all(color: StageColors.border),
      ),
      child: Column(
        children: [
          // Left toolbar
          Container(
            width: double.infinity,
            padding: const EdgeInsets.symmetric(horizontal: 8, vertical: 6),
            decoration: const BoxDecoration(
              color: StageColors.bgElevated,
              borderRadius: BorderRadius.vertical(top: Radius.circular(9)),
              border: Border(bottom: BorderSide(color: StageColors.border)),
            ),
            child: Wrap(
              spacing: 5,
              runSpacing: 4,
              crossAxisAlignment: WrapCrossAlignment.center,
              children: [
                FilledButton.tonalIcon(
                  style: FilledButton.styleFrom(
                    visualDensity: VisualDensity.compact,
                    padding: const EdgeInsets.symmetric(
                      horizontal: 9,
                      vertical: 5,
                    ),
                  ),
                  onPressed: () => _addMarker(SetlistEntryType.setBreak),
                  icon: const Icon(Icons.layers_outlined, size: 15),
                  label: const Text('+ Set'),
                ),
                OutlinedButton.icon(
                  style: OutlinedButton.styleFrom(
                    visualDensity: VisualDensity.compact,
                    padding: const EdgeInsets.symmetric(
                      horizontal: 9,
                      vertical: 5,
                    ),
                  ),
                  onPressed: () => _addMarker(SetlistEntryType.pause),
                  icon: const Icon(Icons.coffee_outlined, size: 15),
                  label: const Text('+ Pause'),
                ),
                OutlinedButton.icon(
                  style: OutlinedButton.styleFrom(
                    visualDensity: VisualDensity.compact,
                    padding: const EdgeInsets.symmetric(
                      horizontal: 9,
                      vertical: 5,
                    ),
                  ),
                  onPressed: _openImportSetDialog,
                  icon: const Icon(Icons.playlist_add_check, size: 15),
                  label: const Text('Set importieren'),
                ),
                if (setBreakSections.isNotEmpty)
                  OutlinedButton.icon(
                    style: OutlinedButton.styleFrom(
                      visualDensity: VisualDensity.compact,
                      foregroundColor: allCollapsed
                          ? StageColors.cyan
                          : StageColors.textPrimary,
                      side: BorderSide(
                        color: allCollapsed
                            ? StageColors.cyan
                            : StageColors.border,
                      ),
                      padding: const EdgeInsets.symmetric(
                        horizontal: 9,
                        vertical: 5,
                      ),
                    ),
                    onPressed: () => _toggleAllMiniView(setBreakSections),
                    icon: Icon(
                      allCollapsed ? Icons.unfold_more : Icons.unfold_less,
                      size: 16,
                    ),
                    label: Text(allCollapsed ? 'Alle auf' : 'Mini-Ansicht'),
                  ),
                FilterChip(
                  visualDensity: VisualDensity.compact,
                  label: const Text(
                    'Kompakt',
                    style: TextStyle(fontSize: 11),
                  ),
                  selected: _compactRows,
                  onSelected: (v) => setState(() => _compactRows = v),
                ),
                FilterChip(
                  visualDensity: VisualDensity.compact,
                  label: const Text(
                    'Auswahl',
                    style: TextStyle(fontSize: 11),
                  ),
                  selected: _leftMultiSelect,
                  onSelected: (v) => setState(() {
                    _leftMultiSelect = v;
                    if (!v) {
                      _selectedLeftEntryIds.clear();
                      _lastLeftSelectedVisIdx = null;
                    }
                  }),
                ),
              ],
            ),
          ),

          // Batch action bar when songs selected
          if (_selectedLeftEntryIds.isNotEmpty)
            Container(
              padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 5),
              decoration: BoxDecoration(
                color: StageColors.cyan.withValues(alpha: 0.14),
                border: const Border(
                  bottom: BorderSide(color: StageColors.cyan, width: 1),
                ),
              ),
              child: Wrap(
                spacing: 8,
                runSpacing: 4,
                crossAxisAlignment: WrapCrossAlignment.center,
                children: [
                  Text(
                    '${_selectedLeftEntryIds.length} ausgewählt',
                    style: const TextStyle(
                      fontSize: 12,
                      fontWeight: FontWeight.w800,
                      color: StageColors.cyan,
                    ),
                  ),
                  PopupMenuButton<String>(
                    color: StageColors.bgElevated,
                    onSelected: _moveSelectedLeftToSet,
                    itemBuilder: (_) => [
                      ...setBreakSections.map(
                        (s) => PopupMenuItem<String>(
                          value: s.entryId,
                          child: Text('Nach "${s.label}" verschieben'),
                        ),
                      ),
                      const PopupMenuItem<String>(
                        value: _endTargetId,
                        child: Text('Ans Ende verschieben'),
                      ),
                    ],
                    child: Container(
                      padding: const EdgeInsets.symmetric(
                        horizontal: 8,
                        vertical: 4,
                      ),
                      decoration: BoxDecoration(
                        color: StageColors.bgElevated,
                        borderRadius: BorderRadius.circular(6),
                        border: Border.all(color: StageColors.cyan),
                      ),
                      child: const Row(
                        mainAxisSize: MainAxisSize.min,
                        children: [
                          Icon(
                            Icons.drive_file_move_outline,
                            size: 14,
                            color: StageColors.cyan,
                          ),
                          SizedBox(width: 4),
                          Text(
                            'In Set verschieben',
                            style: TextStyle(fontSize: 11.5),
                          ),
                        ],
                      ),
                    ),
                  ),
                  TextButton.icon(
                    style: TextButton.styleFrom(
                      visualDensity: VisualDensity.compact,
                      foregroundColor: StageColors.red,
                    ),
                    onPressed: _removeSelectedLeftEntries,
                    icon: const Icon(Icons.delete_outline, size: 15),
                    label: const Text('Entfernen'),
                  ),
                  TextButton(
                    style: TextButton.styleFrom(
                      visualDensity: VisualDensity.compact,
                    ),
                    onPressed: () => setState(() {
                      _selectedLeftEntryIds.clear();
                      _lastLeftSelectedVisIdx = null;
                    }),
                    child: const Text('Leeren'),
                  ),
                ],
              ),
            ),

          // Reorderable entries list
          Expanded(
            child: _entries.isEmpty
                ? const Center(
                    child: Padding(
                      padding: EdgeInsets.all(24),
                      child: Column(
                        mainAxisSize: MainAxisSize.min,
                        children: [
                          Icon(
                            Icons.playlist_add,
                            size: 42,
                            color: StageColors.textMuted,
                          ),
                          SizedBox(height: 10),
                          Text(
                            'Setlist ist noch leer.',
                            style: TextStyle(
                              fontSize: 15,
                              fontWeight: FontWeight.w700,
                            ),
                          ),
                          SizedBox(height: 4),
                          Text(
                            'Lege zuerst ein Set an oder importiere ein Set aus einer anderen Setlist.',
                            textAlign: TextAlign.center,
                            style: TextStyle(
                              fontSize: 12,
                              color: StageColors.textMuted,
                            ),
                          ),
                        ],
                      ),
                    ),
                  )
                : ReorderableListView.builder(
                    buildDefaultDragHandles: false,
                    padding: const EdgeInsets.fromLTRB(6, 4, 6, 18),
                    itemCount: visibleIndices.length,
                    proxyDecorator: (child, index, anim) {
                      return AnimatedBuilder(
                        animation: anim,
                        builder: (context, child) {
                          return Material(
                            color: Colors.transparent,
                            elevation: 10,
                            shadowColor: Colors.black87,
                            borderRadius: BorderRadius.circular(8),
                            child: child,
                          );
                        },
                        child: child,
                      );
                    },
                    onReorder: (oldVis, newVis) {
                      setState(() {
                        _pushUndoSnapshot();
                        _entries = reorderSetlistEntries(
                          entries: _entries,
                          visibleIndices: visibleIndices,
                          oldVisibleIndex: oldVis,
                          newVisibleIndex: newVis,
                        );
                      });
                    },
                    itemBuilder: (ctx, visIdx) {
                      final realIdx = visibleIndices[visIdx];
                      final e = _entries[realIdx];

                      if (e.entryType == SetlistEntryType.setBreak) {
                        final info = sectionById[e.id];
                        final isCollapsed = _collapsedSetIds.contains(e.id);
                        final isTarget = effectiveTarget == e.id;
                        final dist = singerDistributionForSet(
                          entries: _entries,
                          setHeaderIndex: realIdx,
                          songsById: widget.songsById,
                        );
                        return _SetHeaderCard(
                          key: ValueKey<String>(e.id),
                          visibleIndex: visIdx,
                          label: e.label,
                          songCount: info?.songCount ?? 0,
                          durationSec: info?.durationSec ?? 0,
                          targetSetDurationMin: _targetSetDurationMin,
                          singerDistribution: dist,
                          isCollapsed: isCollapsed,
                          isTarget: isTarget,
                          isFirst: visIdx == 0,
                          compactBadge: isNarrow,
                          onToggleCollapse: () => _toggleCollapseSet(e.id),
                          onSelectTarget: () =>
                              setState(() => _targetSetEntryId = e.id),
                          onRename: () => _renameMarker(e),
                          onDelete: () => _removeEntryAt(realIdx),
                          onDropSongs: (songs) =>
                              _insertSongsIntoSet(songs, e.id),
                        );
                      }

                      if (e.entryType == SetlistEntryType.pause) {
                        return _PauseHeaderCard(
                          key: ValueKey<String>(e.id),
                          visibleIndex: visIdx,
                          label: e.label,
                          onRename: () => _renameMarker(e),
                          onDelete: () => _removeEntryAt(realIdx),
                        );
                      }

                      final song = widget.songsById[e.songId];
                      final ordinal = realOrdinals[realIdx] ?? 0;
                      final dupCount = songCounts[e.songId] ?? 0;
                      final warnings = warningsByEntryId[e.id] ??
                          const <EntryPlanningWarning>[];
                      final isSelected = _selectedLeftEntryIds.contains(e.id);

                      return _EditorSongRowCard(
                        key: ValueKey<String>(e.id),
                        visibleIndex: visIdx,
                        ordinal: ordinal,
                        song: song,
                        dupCount: dupCount,
                        warnings: warnings,
                        showWarnings: _showWarnings,
                        compact: _compactRows,
                        showCheckbox: _leftMultiSelect,
                        isSelected: isSelected,
                        defaultSongDurationSec: widget.defaultSongDurationSec,
                        setBreakSections: setBreakSections,
                        onToggleSelect: () =>
                            _toggleLeftSelection(e.id, visIdx, visibleIndices),
                        onMoveToSet: (targetId) =>
                            _moveEntry(realIdx, targetId),
                        onRemove: () => _removeEntryAt(realIdx),
                        onDropSongsBefore: (songs) =>
                            _insertSongsBeforeIndex(songs, realIdx),
                      );
                    },
                  ),
          ),
        ],
      ),
    );
  }

  Widget _buildRightSongPool({
    required List<SetlistSectionInfo> setBreakSections,
    required String effectiveTarget,
    required List<Song> filteredSongs,
    required int unassignedCount,
    required Map<String, int> songCounts,
    required Map<String, List<String>> songSets,
  }) {
    return Container(
      decoration: BoxDecoration(
        color: StageColors.bgMain,
        borderRadius: BorderRadius.circular(10),
        border: Border.all(color: StageColors.border),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          // Ziel-Set Bar
          Container(
            padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 7),
            decoration: const BoxDecoration(
              color: StageColors.bgElevated,
              borderRadius: BorderRadius.vertical(top: Radius.circular(9)),
              border: Border(bottom: BorderSide(color: StageColors.border)),
            ),
            child: Row(
              children: [
                const Icon(
                  Icons.my_location,
                  size: 16,
                  color: StageColors.cyan,
                ),
                const SizedBox(width: 6),
                const Text(
                  'Einfügen in:',
                  style: TextStyle(
                    fontSize: 12,
                    fontWeight: FontWeight.w700,
                    color: StageColors.textMuted,
                  ),
                ),
                const SizedBox(width: 8),
                Expanded(
                  child: Container(
                    height: 32,
                    padding: const EdgeInsets.symmetric(horizontal: 8),
                    decoration: BoxDecoration(
                      color: const Color(0xFF142033),
                      borderRadius: BorderRadius.circular(7),
                      border: Border.all(
                        color: StageColors.cyan.withValues(alpha: 0.65),
                      ),
                    ),
                    child: DropdownButtonHideUnderline(
                      child: DropdownButton<String>(
                        value: effectiveTarget,
                        isExpanded: true,
                        dropdownColor: StageColors.bgElevated,
                        style: const TextStyle(
                          fontSize: 12.5,
                          fontWeight: FontWeight.w700,
                          color: StageColors.cyan,
                        ),
                        items: [
                          ...setBreakSections.map(
                            (s) => DropdownMenuItem(
                              value: s.entryId,
                              child: Text(
                                '${s.label} (${s.songCount} • ${formatDurationClock(s.durationSec)})',
                                overflow: TextOverflow.ellipsis,
                              ),
                            ),
                          ),
                          const DropdownMenuItem(
                            value: _endTargetId,
                            child: Text('Ans Ende'),
                          ),
                        ],
                        onChanged: (val) {
                          if (val != null) {
                            setState(() => _targetSetEntryId = val);
                          }
                        },
                      ),
                    ),
                  ),
                ),
              ],
            ),
          ),

          // Search & Filter controls
          Padding(
            padding: const EdgeInsets.fromLTRB(8, 8, 8, 6),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                TextField(
                  controller: _searchCtrl,
                  focusNode: _searchFocusNode,
                  onChanged: (v) => setState(() => _addSongFilter = v),
                  onSubmitted: (_) {
                    if (filteredSongs.isNotEmpty) {
                      _insertSong(filteredSongs.first);
                      _searchFocusNode.requestFocus();
                      _searchCtrl.selection = TextSelection(
                        baseOffset: 0,
                        extentOffset: _searchCtrl.text.length,
                      );
                    }
                  },
                  decoration: InputDecoration(
                    hintText: 'Suche (Enter = 1. Treffer, Strg+F)',
                    prefixIcon: const Icon(Icons.search, size: 18),
                    suffixIcon: _addSongFilter.isNotEmpty
                        ? IconButton(
                            icon: const Icon(Icons.clear, size: 16),
                            onPressed: () {
                              _searchCtrl.clear();
                              setState(() => _addSongFilter = '');
                            },
                          )
                        : null,
                  ),
                ),
                const SizedBox(height: 6),
                Wrap(
                  spacing: 5,
                  runSpacing: 4,
                  children: [
                    FilterChip(
                      visualDensity: VisualDensity.compact,
                      label: Text(
                        'Nur unverteilte ($unassignedCount)',
                        style: const TextStyle(fontSize: 11.5),
                      ),
                      selected: _onlyUnassigned,
                      selectedColor: StageColors.green.withValues(alpha: 0.25),
                      onSelected: (v) => setState(() => _onlyUnassigned = v),
                    ),
                    FilterChip(
                      visualDensity: VisualDensity.compact,
                      label: const Text(
                        'Nur aktive',
                        style: TextStyle(fontSize: 11.5),
                      ),
                      selected: _onlyActiveSongs,
                      onSelected: (v) => setState(() => _onlyActiveSongs = v),
                    ),
                    FilterChip(
                      visualDensity: VisualDensity.compact,
                      label: const Text(
                        'Auswahl',
                        style: TextStyle(fontSize: 11.5),
                      ),
                      selected: _rightMultiSelect,
                      onSelected: (v) => setState(() {
                        _rightMultiSelect = v;
                        if (!v) {
                          _selectedRightSongIds.clear();
                          _lastRightSelectedIdx = null;
                        }
                      }),
                    ),
                  ],
                ),
                const SizedBox(height: 5),
                Wrap(
                  spacing: 4,
                  runSpacing: 4,
                  children: _singerFilters.map((label) {
                    final c = label == 'Alle' ? null : singerColorFor(label);
                    return ChoiceChip(
                      visualDensity: VisualDensity.compact,
                      label: Text(
                        label,
                        style: const TextStyle(fontSize: 11),
                      ),
                      selected: _singerFilter == label,
                      selectedColor: c?.withValues(alpha: 0.35),
                      onSelected: (_) => setState(() => _singerFilter = label),
                    );
                  }).toList(),
                ),
              ],
            ),
          ),

          // Batch insert bar when songs are selected
          if (_selectedRightSongIds.isNotEmpty)
            Container(
              padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 5),
              decoration: BoxDecoration(
                color: StageColors.green.withValues(alpha: 0.14),
                border: const Border(
                  top: BorderSide(color: StageColors.green, width: 1),
                  bottom: BorderSide(color: StageColors.green, width: 1),
                ),
              ),
              child: Row(
                children: [
                  Text(
                    '${_selectedRightSongIds.length} ausgewählt',
                    style: const TextStyle(
                      fontSize: 12,
                      fontWeight: FontWeight.w800,
                      color: StageColors.green,
                    ),
                  ),
                  const Spacer(),
                  FilledButton.tonalIcon(
                    style: FilledButton.styleFrom(
                      visualDensity: VisualDensity.compact,
                      padding: const EdgeInsets.symmetric(
                        horizontal: 8,
                        vertical: 4,
                      ),
                    ),
                    onPressed: () {
                      final batch = filteredSongs
                          .where((s) => _selectedRightSongIds.contains(s.id))
                          .toList();
                      _insertSongsIntoSet(batch, _nullableTargetId());
                      setState(() {
                        _selectedRightSongIds.clear();
                        _lastRightSelectedIdx = null;
                      });
                    },
                    icon: const Icon(Icons.add, size: 15),
                    label: const Text('In Ziel einfügen'),
                  ),
                  const SizedBox(width: 4),
                  TextButton(
                    style: TextButton.styleFrom(
                      visualDensity: VisualDensity.compact,
                    ),
                    onPressed: () => setState(() {
                      _selectedRightSongIds.clear();
                      _lastRightSelectedIdx = null;
                    }),
                    child: const Text('Leeren'),
                  ),
                ],
              ),
            )
          else
            const Divider(height: 1),

          // Available songs list (draggable!)
          Expanded(
            child: filteredSongs.isEmpty
                ? const Center(
                    child: Padding(
                      padding: EdgeInsets.all(16),
                      child: Text(
                        'Keine passenden Songs gefunden.',
                        textAlign: TextAlign.center,
                        style: TextStyle(color: StageColors.textMuted),
                      ),
                    ),
                  )
                : ListView.separated(
                    padding: const EdgeInsets.only(bottom: 12),
                    itemCount: filteredSongs.length,
                    separatorBuilder: (_, _) => const Divider(
                      height: 1,
                      color: Color(0x3DE2E8F0),
                    ),
                    itemBuilder: (ctx, i) {
                      final s = filteredSongs[i];
                      final c = singerColorFor(s.primarySinger);
                      final guitar = s.customFields['Gitarre']?.trim() ?? '';
                      final guitarColor = guitarColorFor(guitar);
                      final count = songCounts[s.id] ?? 0;
                      final inSets = songSets[s.id] ?? const <String>[];
                      final isSelected = _selectedRightSongIds.contains(s.id);
                      final baseBg = isSelected
                          ? const Color(0xFF1D3557)
                          : (i.isEven
                              ? const Color(0xFF1A202D)
                              : const Color(0xFF141923));
                      final bg = c != null
                          ? Color.alphaBlend(c.withValues(alpha: 0.08), baseBg)
                          : baseBg;

                      final metaParts = <String>[
                        if (s.musicalKey.isNotEmpty) s.musicalKey,
                        if (s.tempo.isNotEmpty) '${s.tempo} BPM',
                        if (s.formattedDuration.isNotEmpty)
                          s.formattedDuration
                        else
                          '~${formatDurationClock(widget.defaultSongDurationSec)}',
                      ];

                      final dragSongs = isSelected
                          ? filteredSongs
                              .where(
                                (item) =>
                                    _selectedRightSongIds.contains(item.id),
                              )
                              .toList()
                          : <Song>[s];

                      final rowContent = Material(
                        color: bg,
                        child: InkWell(
                          onTap: () {
                            if (_rightMultiSelect ||
                                HardwareKeyboard.instance.isShiftPressed) {
                              _toggleRightSelection(s.id, i, filteredSongs);
                            } else {
                              _insertSong(s);
                            }
                          },
                          child: IntrinsicHeight(
                            child: Row(
                              crossAxisAlignment: CrossAxisAlignment.stretch,
                              children: [
                                Container(
                                  width: 4,
                                  color: c ?? Colors.transparent,
                                ),
                                if (_rightMultiSelect)
                                  Checkbox(
                                    visualDensity: VisualDensity.compact,
                                    value: isSelected,
                                    onChanged: (_) => _toggleRightSelection(
                                      s.id,
                                      i,
                                      filteredSongs,
                                    ),
                                  ),
                                Expanded(
                                  child: Padding(
                                    padding: const EdgeInsets.symmetric(
                                      horizontal: 8,
                                      vertical: 6,
                                    ),
                                    child: Row(
                                      children: [
                                        Expanded(
                                          child: Column(
                                            crossAxisAlignment:
                                                CrossAxisAlignment.start,
                                            mainAxisSize: MainAxisSize.min,
                                            children: [
                                              Text(
                                                s.title,
                                                maxLines: 1,
                                                overflow: TextOverflow.ellipsis,
                                                style: const TextStyle(
                                                  fontSize: 13,
                                                  fontWeight: FontWeight.w700,
                                                  color:
                                                      StageColors.textPrimary,
                                                ),
                                              ),
                                              const SizedBox(height: 2),
                                              Row(
                                                children: [
                                                  if (s.primarySinger
                                                      .isNotEmpty) ...[
                                                    Container(
                                                      padding: const EdgeInsets
                                                          .symmetric(
                                                        horizontal: 5,
                                                        vertical: 0.5,
                                                      ),
                                                      decoration: BoxDecoration(
                                                        color: (c ??
                                                                StageColors
                                                                    .textMuted)
                                                            .withValues(
                                                          alpha: 0.2,
                                                        ),
                                                        borderRadius:
                                                            BorderRadius
                                                                .circular(6),
                                                      ),
                                                      child: Text(
                                                        s.primarySinger,
                                                        style: TextStyle(
                                                          fontSize: 9.5,
                                                          fontWeight:
                                                              FontWeight.w700,
                                                          color: c ??
                                                              StageColors
                                                                  .textPrimary,
                                                        ),
                                                      ),
                                                    ),
                                                    const SizedBox(width: 5),
                                                  ],
                                                  Expanded(
                                                    child: Text(
                                                      metaParts.join(' • '),
                                                      maxLines: 1,
                                                      overflow:
                                                          TextOverflow.ellipsis,
                                                      style: const TextStyle(
                                                        fontSize: 10.5,
                                                        color: StageColors
                                                            .textMuted,
                                                      ),
                                                    ),
                                                  ),
                                                  if (guitar.isNotEmpty &&
                                                      guitarColor != null) ...[
                                                    const SizedBox(width: 5),
                                                    Container(
                                                      constraints:
                                                          const BoxConstraints(
                                                        maxWidth: 68,
                                                      ),
                                                      padding: const EdgeInsets
                                                          .symmetric(
                                                        horizontal: 4.5,
                                                        vertical: 0.5,
                                                      ),
                                                      decoration: BoxDecoration(
                                                        color: guitarColor
                                                            .withValues(
                                                          alpha: 0.20,
                                                        ),
                                                        borderRadius:
                                                            BorderRadius
                                                                .circular(6),
                                                        border: Border.all(
                                                          color: guitarColor
                                                              .withValues(
                                                            alpha: 0.72,
                                                          ),
                                                          width: 0.7,
                                                        ),
                                                      ),
                                                      child: Text(
                                                        guitar,
                                                        maxLines: 1,
                                                        overflow: TextOverflow
                                                            .ellipsis,
                                                        style: TextStyle(
                                                          fontSize: 9.5,
                                                          fontWeight:
                                                              FontWeight.w700,
                                                          color: guitarColor,
                                                        ),
                                                      ),
                                                    ),
                                                  ],
                                                ],
                                              ),
                                            ],
                                          ),
                                        ),
                                        if (count > 0) ...[
                                          const SizedBox(width: 6),
                                          Tooltip(
                                            message:
                                                'In: ${inSets.join(', ')}',
                                            child: Container(
                                              padding:
                                                  const EdgeInsets.symmetric(
                                                horizontal: 6,
                                                vertical: 2,
                                              ),
                                              decoration: BoxDecoration(
                                                color: (count >= 2
                                                        ? StageColors.amber
                                                        : StageColors.cyan)
                                                    .withValues(alpha: 0.22),
                                                borderRadius:
                                                    BorderRadius.circular(10),
                                                border: Border.all(
                                                  color: count >= 2
                                                      ? StageColors.amber
                                                      : StageColors.cyan,
                                                  width: 0.9,
                                                ),
                                              ),
                                              child: Text(
                                                '$count×',
                                                style: TextStyle(
                                                  fontSize: 10.5,
                                                  fontWeight: FontWeight.w800,
                                                  color: count >= 2
                                                      ? StageColors.amber
                                                      : StageColors.cyan,
                                                ),
                                              ),
                                            ),
                                          ),
                                        ],
                                        const SizedBox(width: 4),
                                        IconButton(
                                          tooltip:
                                              'In gewähltes Set einfügen (oder nach links ziehen)',
                                          visualDensity: VisualDensity.compact,
                                          icon: const Icon(
                                            Icons.add_circle_outline,
                                            size: 20,
                                            color: StageColors.cyan,
                                          ),
                                          onPressed: () => _insertSong(s),
                                        ),
                                      ],
                                    ),
                                  ),
                                ),
                              ],
                            ),
                          ),
                        ),
                      );

                      return Draggable<SongPickerDragPayload>(
                        data: SongPickerDragPayload(dragSongs),
                        feedback: Material(
                          color: Colors.transparent,
                          child: ConstrainedBox(
                            constraints: const BoxConstraints(maxWidth: 250),
                            child: Container(
                              padding: const EdgeInsets.symmetric(
                                horizontal: 10,
                                vertical: 7,
                              ),
                              decoration: BoxDecoration(
                                color: const Color(0xFF1D2C44),
                                borderRadius: BorderRadius.circular(8),
                                border: Border.all(
                                  color: StageColors.cyan,
                                  width: 1.5,
                                ),
                              ),
                              child: Row(
                                mainAxisSize: MainAxisSize.min,
                                children: [
                                  const Icon(
                                    Icons.music_note,
                                    size: 15,
                                    color: StageColors.cyan,
                                  ),
                                  const SizedBox(width: 6),
                                  Flexible(
                                    child: Text(
                                      dragSongs.length > 1
                                          ? '${dragSongs.length} Songs einfügen'
                                          : s.title,
                                      maxLines: 1,
                                      overflow: TextOverflow.ellipsis,
                                      style: const TextStyle(
                                        fontSize: 12.5,
                                        fontWeight: FontWeight.w700,
                                        color: Colors.white,
                                      ),
                                    ),
                                  ),
                                ],
                              ),
                            ),
                          ),
                        ),
                        childWhenDragging: Opacity(
                          opacity: 0.4,
                          child: rowContent,
                        ),
                        child: rowContent,
                      );
                    },
                  ),
          ),
        ],
      ),
    );
  }
}

class _SetHeaderCard extends StatelessWidget {
  const _SetHeaderCard({
    super.key,
    required this.visibleIndex,
    required this.label,
    required this.songCount,
    required this.durationSec,
    required this.targetSetDurationMin,
    required this.singerDistribution,
    required this.isCollapsed,
    required this.isTarget,
    required this.isFirst,
    required this.compactBadge,
    required this.onToggleCollapse,
    required this.onSelectTarget,
    required this.onRename,
    required this.onDelete,
    required this.onDropSongs,
  });

  final int visibleIndex;
  final String label;
  final int songCount;
  final int durationSec;
  final int targetSetDurationMin;
  final Map<String, int> singerDistribution;
  final bool isCollapsed;
  final bool isTarget;
  final bool isFirst;
  final bool compactBadge;
  final VoidCallback onToggleCollapse;
  final VoidCallback onSelectTarget;
  final VoidCallback onRename;
  final VoidCallback onDelete;
  final ValueChanged<List<Song>> onDropSongs;

  @override
  Widget build(BuildContext context) {
    final badgeText = compactBadge
        ? '$songCount • ${formatDurationClock(durationSec)}'
        : '$songCount Songs • ${formatDurationClock(durationSec)}';

    return DragTarget<SongPickerDragPayload>(
      onAcceptWithDetails: (details) => onDropSongs(details.data.songs),
      builder: (context, candidateData, rejectedData) {
        final isHovered = candidateData.isNotEmpty;
        return Container(
          margin: EdgeInsets.only(top: isFirst ? 2 : 10, bottom: 3),
          decoration: BoxDecoration(
            color: isHovered
                ? const Color(0xFF1F3859)
                : const Color(0xFF1D2C44),
            borderRadius: BorderRadius.circular(8),
            border: Border.all(
              color: isHovered
                  ? Colors.white
                  : (isTarget ? StageColors.cyan : const Color(0xFF3B4F6B)),
              width: (isHovered || isTarget) ? 1.7 : 1.0,
            ),
          ),
          child: ClipRRect(
            borderRadius: BorderRadius.circular(7),
            child: IntrinsicHeight(
              child: Row(
                crossAxisAlignment: CrossAxisAlignment.stretch,
                children: [
                  Container(width: 4, color: StageColors.cyan),
                  Expanded(
                    child: Column(
                      mainAxisSize: MainAxisSize.min,
                      crossAxisAlignment: CrossAxisAlignment.stretch,
                      children: [
                        Row(
                          children: [
                            ReorderableDragStartListener(
                              index: visibleIndex,
                              child: const Padding(
                                padding: EdgeInsets.symmetric(horizontal: 5),
                                child: Icon(
                                  Icons.drag_indicator,
                                  size: 18,
                                  color: Color(0xFF93C5FD),
                                ),
                              ),
                            ),
                            IconButton(
                              tooltip: isCollapsed
                                  ? 'Set ausklappen'
                                  : 'Set einklappen',
                              visualDensity: VisualDensity.compact,
                              padding: EdgeInsets.zero,
                              constraints: const BoxConstraints(
                                minWidth: 26,
                                minHeight: 32,
                              ),
                              icon: Icon(
                                isCollapsed
                                    ? Icons.chevron_right
                                    : Icons.expand_more,
                                size: 20,
                                color: Colors.white,
                              ),
                              onPressed: onToggleCollapse,
                            ),
                            Expanded(
                              child: InkWell(
                                onTap: onToggleCollapse,
                                child: Padding(
                                  padding: const EdgeInsets.symmetric(
                                    horizontal: 4,
                                    vertical: 6,
                                  ),
                                  child: Text(
                                    label.toUpperCase(),
                                    maxLines: 1,
                                    overflow: TextOverflow.ellipsis,
                                    style: const TextStyle(
                                      fontSize: 12.5,
                                      fontWeight: FontWeight.w900,
                                      letterSpacing: 0.9,
                                      color: Colors.white,
                                    ),
                                  ),
                                ),
                              ),
                            ),
                            Container(
                              padding: const EdgeInsets.symmetric(
                                horizontal: 7,
                                vertical: 2,
                              ),
                              decoration: BoxDecoration(
                                color: const Color(0xFF0F172A),
                                borderRadius: BorderRadius.circular(10),
                                border: Border.all(
                                  color: const Color(0xFF475569),
                                  width: 0.8,
                                ),
                              ),
                              child: Text(
                                badgeText,
                                style: const TextStyle(
                                  fontSize: 10.5,
                                  fontWeight: FontWeight.w700,
                                  color: Color(0xFF93C5FD),
                                  fontFeatures: [FontFeature.tabularFigures()],
                                ),
                              ),
                            ),
                            const SizedBox(width: 4),
                            Tooltip(
                              message: isTarget
                                  ? 'Aktives Ziel-Set für neue Songs'
                                  : 'Als Ziel-Set für neue Songs wählen',
                              child: InkWell(
                                onTap: onSelectTarget,
                                borderRadius: BorderRadius.circular(6),
                                child: Container(
                                  padding: const EdgeInsets.symmetric(
                                    horizontal: 6,
                                    vertical: 3,
                                  ),
                                  decoration: BoxDecoration(
                                    color: isTarget
                                        ? StageColors.cyan
                                        : StageColors.cyan
                                            .withValues(alpha: 0.14),
                                    borderRadius: BorderRadius.circular(6),
                                  ),
                                  child: Row(
                                    mainAxisSize: MainAxisSize.min,
                                    children: [
                                      Icon(
                                        Icons.my_location,
                                        size: 12,
                                        color: isTarget
                                            ? const Color(0xFF06131A)
                                            : StageColors.cyan,
                                      ),
                                      if (!compactBadge) ...[
                                        const SizedBox(width: 3),
                                        Text(
                                          'Ziel',
                                          style: TextStyle(
                                            fontSize: 10,
                                            fontWeight: FontWeight.w800,
                                            color: isTarget
                                                ? const Color(0xFF06131A)
                                                : StageColors.cyan,
                                          ),
                                        ),
                                      ],
                                    ],
                                  ),
                                ),
                              ),
                            ),
                            IconButton(
                              tooltip: 'Setnamen ändern',
                              visualDensity: VisualDensity.compact,
                              padding: EdgeInsets.zero,
                              constraints: const BoxConstraints(
                                minWidth: 26,
                                minHeight: 32,
                              ),
                              icon: const Icon(Icons.edit_outlined, size: 15),
                              onPressed: onRename,
                            ),
                            IconButton(
                              tooltip: 'Set-Marker entfernen',
                              visualDensity: VisualDensity.compact,
                              padding: EdgeInsets.zero,
                              constraints: const BoxConstraints(
                                minWidth: 26,
                                minHeight: 32,
                              ),
                              icon: const Icon(
                                Icons.delete_outline,
                                size: 15,
                                color: StageColors.red,
                              ),
                              onPressed: onDelete,
                            ),
                            const SizedBox(width: 2),
                          ],
                        ),
                        if (targetSetDurationMin > 0 ||
                            singerDistribution.isNotEmpty)
                          Padding(
                            padding: const EdgeInsets.fromLTRB(8, 0, 8, 5),
                            child: Column(
                              mainAxisSize: MainAxisSize.min,
                              children: [
                                if (targetSetDurationMin > 0) ...[
                                  SetDurationProgressBar(
                                    durationSec: durationSec,
                                    targetDurationMin: targetSetDurationMin,
                                  ),
                                  if (singerDistribution.isNotEmpty)
                                    const SizedBox(height: 3),
                                ],
                                if (singerDistribution.isNotEmpty)
                                  SingerDistributionBar(
                                    distribution: singerDistribution,
                                  ),
                              ],
                            ),
                          ),
                      ],
                    ),
                  ),
                ],
              ),
            ),
          ),
        );
      },
    );
  }
}

class _PauseHeaderCard extends StatelessWidget {
  const _PauseHeaderCard({
    super.key,
    required this.visibleIndex,
    required this.label,
    required this.onRename,
    required this.onDelete,
  });

  final int visibleIndex;
  final String label;
  final VoidCallback onRename;
  final VoidCallback onDelete;

  @override
  Widget build(BuildContext context) {
    return Container(
      margin: const EdgeInsets.only(top: 8, bottom: 3),
      padding: const EdgeInsets.symmetric(horizontal: 6, vertical: 4),
      decoration: BoxDecoration(
        color: const Color(0xFF2E2209),
        borderRadius: BorderRadius.circular(8),
        border: Border.all(
          color: StageColors.amber.withValues(alpha: 0.55),
          width: 1,
        ),
      ),
      child: Row(
        children: [
          ReorderableDragStartListener(
            index: visibleIndex,
            child: const Padding(
              padding: EdgeInsets.symmetric(horizontal: 4),
              child: Icon(
                Icons.drag_indicator,
                size: 18,
                color: Color(0xFFFCD34D),
              ),
            ),
          ),
          const Icon(
            Icons.coffee_outlined,
            size: 15,
            color: Color(0xFFFCD34D),
          ),
          const SizedBox(width: 6),
          Expanded(
            child: Text(
              label.toUpperCase(),
              maxLines: 1,
              overflow: TextOverflow.ellipsis,
              style: const TextStyle(
                fontSize: 11.5,
                fontWeight: FontWeight.w800,
                letterSpacing: 1.0,
                color: Color(0xFFFCD34D),
              ),
            ),
          ),
          IconButton(
            tooltip: 'Pause umbenennen',
            visualDensity: VisualDensity.compact,
            padding: EdgeInsets.zero,
            constraints: const BoxConstraints(minWidth: 26, minHeight: 28),
            icon: const Icon(Icons.edit_outlined, size: 15),
            onPressed: onRename,
          ),
          IconButton(
            tooltip: 'Pause entfernen',
            visualDensity: VisualDensity.compact,
            padding: EdgeInsets.zero,
            constraints: const BoxConstraints(minWidth: 26, minHeight: 28),
            icon: const Icon(
              Icons.delete_outline,
              size: 15,
              color: StageColors.red,
            ),
            onPressed: onDelete,
          ),
        ],
      ),
    );
  }
}

class _EditorSongRowCard extends StatelessWidget {
  const _EditorSongRowCard({
    super.key,
    required this.visibleIndex,
    required this.ordinal,
    required this.song,
    required this.dupCount,
    required this.warnings,
    required this.showWarnings,
    required this.compact,
    required this.showCheckbox,
    required this.isSelected,
    required this.defaultSongDurationSec,
    required this.setBreakSections,
    required this.onToggleSelect,
    required this.onMoveToSet,
    required this.onRemove,
    required this.onDropSongsBefore,
  });

  final int visibleIndex;
  final int ordinal;
  final Song? song;
  final int dupCount;
  final List<EntryPlanningWarning> warnings;
  final bool showWarnings;
  final bool compact;
  final bool showCheckbox;
  final bool isSelected;
  final int defaultSongDurationSec;
  final List<SetlistSectionInfo> setBreakSections;
  final VoidCallback onToggleSelect;
  final ValueChanged<String> onMoveToSet;
  final VoidCallback onRemove;
  final ValueChanged<List<Song>> onDropSongsBefore;

  @override
  Widget build(BuildContext context) {
    final singer = song?.primarySinger ?? '';
    final singerColor = singerColorFor(singer);
    final guitar = song?.customFields['Gitarre']?.trim() ?? '';
    final guitarColor = guitarColorFor(guitar);
    final baseBg = isSelected
        ? const Color(0xFF1D3557)
        : (ordinal.isOdd ? const Color(0xFF1A202D) : const Color(0xFF141923));
    final bg = singerColor != null
        ? Color.alphaBlend(singerColor.withValues(alpha: 0.08), baseBg)
        : baseBg;

    final hasDur = song != null && song!.durationSec > 0;
    final metaParts = <String>[
      if (song != null && song!.musicalKey.isNotEmpty) song!.musicalKey,
      if (song != null && song!.tempo.isNotEmpty) '${song!.tempo} BPM',
      if (hasDur)
        song!.formattedDuration
      else if (song != null)
        '~${formatDurationClock(defaultSongDurationSec)}',
    ];

    final streakWarn = showWarnings
        ? warnings
            .cast<EntryPlanningWarning?>()
            .firstWhere(
              (w) => w?.kind == PlanningWarningKind.singerStreak,
              orElse: () => null,
            )
        : null;
    final guitarWarn = showWarnings
        ? warnings
            .cast<EntryPlanningWarning?>()
            .firstWhere(
              (w) => w?.kind == PlanningWarningKind.guitarSwitch,
              orElse: () => null,
            )
        : null;
    final oscWarn = showWarnings
        ? warnings
            .cast<EntryPlanningWarning?>()
            .firstWhere(
              (w) => w?.kind == PlanningWarningKind.missingOsc,
              orElse: () => null,
            )
        : null;

    return DragTarget<SongPickerDragPayload>(
      onAcceptWithDetails: (details) => onDropSongsBefore(details.data.songs),
      builder: (context, candidateData, rejectedData) {
        final isHovered = candidateData.isNotEmpty;
        return Column(
          mainAxisSize: MainAxisSize.min,
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            if (isHovered)
              Container(
                height: 3,
                color: StageColors.cyan,
              ),
            Container(
              decoration: BoxDecoration(
                color: bg,
                border: const Border(
                  bottom: BorderSide(color: Color(0x45E2E8F0), width: 0.9),
                ),
              ),
              child: IntrinsicHeight(
                child: Row(
                  crossAxisAlignment: CrossAxisAlignment.stretch,
                  children: [
                    Container(
                      width: 4,
                      color: singerColor ?? Colors.transparent,
                    ),
                    ReorderableDragStartListener(
                      index: visibleIndex,
                      child: Padding(
                        padding: const EdgeInsets.symmetric(horizontal: 5),
                        child: Icon(
                          Icons.drag_indicator,
                          size: compact ? 16 : 18,
                          color: StageColors.textMuted,
                        ),
                      ),
                    ),
                    if (showCheckbox)
                      Checkbox(
                        visualDensity: VisualDensity.compact,
                        value: isSelected,
                        onChanged: (_) => onToggleSelect(),
                      ),
                    SizedBox(
                      width: 24,
                      child: Center(
                        child: Text(
                          '$ordinal.',
                          style: TextStyle(
                            fontSize: compact ? 11 : 11.5,
                            fontWeight: FontWeight.w700,
                            color: singerColor ?? StageColors.textMuted,
                            fontFeatures: const [FontFeature.tabularFigures()],
                          ),
                        ),
                      ),
                    ),
                    const SizedBox(width: 4),
                    Expanded(
                      child: InkWell(
                        onTap: showCheckbox ? onToggleSelect : null,
                        child: Padding(
                          padding: EdgeInsets.symmetric(
                            vertical: compact ? 4 : 6,
                          ),
                          child: compact
                              ? Row(
                                  children: [
                                    Expanded(
                                      child: Text(
                                        song?.title ?? '(Gelöschter Song)',
                                        maxLines: 1,
                                        overflow: TextOverflow.ellipsis,
                                        style: const TextStyle(
                                          fontSize: 12.5,
                                          fontWeight: FontWeight.w600,
                                          color: StageColors.textPrimary,
                                        ),
                                      ),
                                    ),
                                    if (singer.isNotEmpty) ...[
                                      const SizedBox(width: 5),
                                      Text(
                                        singer,
                                        style: TextStyle(
                                          fontSize: 10,
                                          fontWeight: FontWeight.w700,
                                          color: singerColor ??
                                              StageColors.textMuted,
                                        ),
                                      ),
                                    ],
                                    if (guitar.isNotEmpty &&
                                        guitarColor != null) ...[
                                      const SizedBox(width: 5),
                                      Container(
                                        constraints: const BoxConstraints(
                                          maxWidth: 62,
                                        ),
                                        padding: const EdgeInsets.symmetric(
                                          horizontal: 4,
                                          vertical: 0.5,
                                        ),
                                        decoration: BoxDecoration(
                                          color: guitarColor.withValues(
                                            alpha: 0.20,
                                          ),
                                          borderRadius:
                                              BorderRadius.circular(5),
                                          border: Border.all(
                                            color: guitarColor.withValues(
                                              alpha: 0.72,
                                            ),
                                            width: 0.7,
                                          ),
                                        ),
                                        child: Text(
                                          guitar,
                                          maxLines: 1,
                                          overflow: TextOverflow.ellipsis,
                                          style: TextStyle(
                                            fontSize: 9.2,
                                            fontWeight: FontWeight.w700,
                                            color: guitarColor,
                                          ),
                                        ),
                                      ),
                                    ],
                                    if (song != null) ...[
                                      const SizedBox(width: 6),
                                      Text(
                                        hasDur
                                            ? song!.formattedDuration
                                            : '~${formatDurationClock(defaultSongDurationSec)}',
                                        style: TextStyle(
                                          fontSize: 10.5,
                                          color: hasDur
                                              ? StageColors.textMuted
                                              : StageColors.textMuted
                                                  .withValues(alpha: 0.65),
                                          fontFeatures: const [
                                            FontFeature.tabularFigures(),
                                          ],
                                        ),
                                      ),
                                    ],
                                  ],
                                )
                              : Column(
                                  crossAxisAlignment: CrossAxisAlignment.start,
                                  mainAxisSize: MainAxisSize.min,
                                  children: [
                                    Text(
                                      song?.title ?? '(Gelöschter Song)',
                                      maxLines: 1,
                                      overflow: TextOverflow.ellipsis,
                                      style: const TextStyle(
                                        fontSize: 13,
                                        fontWeight: FontWeight.w700,
                                        color: StageColors.textPrimary,
                                      ),
                                    ),
                                    const SizedBox(height: 2),
                                    Row(
                                      children: [
                                        if (singer.isNotEmpty) ...[
                                          Container(
                                            padding: const EdgeInsets.symmetric(
                                              horizontal: 5,
                                              vertical: 0.5,
                                            ),
                                            decoration: BoxDecoration(
                                              color: (singerColor ??
                                                      StageColors.textMuted)
                                                  .withValues(alpha: 0.22),
                                              borderRadius:
                                                  BorderRadius.circular(6),
                                            ),
                                            child: Text(
                                              singer,
                                              style: TextStyle(
                                                fontSize: 9.5,
                                                fontWeight: FontWeight.w700,
                                                color: singerColor ??
                                                    StageColors.textPrimary,
                                              ),
                                            ),
                                          ),
                                          const SizedBox(width: 6),
                                        ],
                                        Expanded(
                                          child: Text(
                                            metaParts.join(' • '),
                                            maxLines: 1,
                                            overflow: TextOverflow.ellipsis,
                                            style: TextStyle(
                                              fontSize: 10.5,
                                              color: hasDur
                                                  ? StageColors.textMuted
                                                  : StageColors.textMuted
                                                      .withValues(alpha: 0.72),
                                            ),
                                          ),
                                        ),
                                        if (guitar.isNotEmpty &&
                                            guitarColor != null) ...[
                                          const SizedBox(width: 5),
                                          Container(
                                            constraints: const BoxConstraints(
                                              maxWidth: 68,
                                            ),
                                            padding: const EdgeInsets.symmetric(
                                              horizontal: 4.5,
                                              vertical: 0.5,
                                            ),
                                            decoration: BoxDecoration(
                                              color: guitarColor.withValues(
                                                alpha: 0.20,
                                              ),
                                              borderRadius:
                                                  BorderRadius.circular(6),
                                              border: Border.all(
                                                color: guitarColor.withValues(
                                                  alpha: 0.72,
                                                ),
                                                width: 0.7,
                                              ),
                                            ),
                                            child: Text(
                                              guitar,
                                              maxLines: 1,
                                              overflow: TextOverflow.ellipsis,
                                              style: TextStyle(
                                                fontSize: 9.5,
                                                fontWeight: FontWeight.w700,
                                                color: guitarColor,
                                              ),
                                            ),
                                          ),
                                        ],
                                      ],
                                    ),
                                  ],
                                ),
                        ),
                      ),
                    ),
                    if (streakWarn != null)
                      Tooltip(
                        message: streakWarn.message,
                        child: Container(
                          margin: const EdgeInsets.only(left: 3),
                          padding: const EdgeInsets.symmetric(
                            horizontal: 4,
                            vertical: 1.5,
                          ),
                          decoration: BoxDecoration(
                            color: StageColors.amber.withValues(alpha: 0.22),
                            borderRadius: BorderRadius.circular(6),
                          ),
                          child: const Icon(
                            Icons.warning_amber_rounded,
                            size: 13,
                            color: StageColors.amber,
                          ),
                        ),
                      ),
                    if (guitarWarn != null)
                      Tooltip(
                        message: guitarWarn.message,
                        child: const Padding(
                          padding: EdgeInsets.only(left: 3),
                          child: Icon(
                            Icons.swap_horiz,
                            size: 14,
                            color: StageColors.cyan,
                          ),
                        ),
                      ),
                    if (oscWarn != null && !compact)
                      Tooltip(
                        message: oscWarn.message,
                        child: Padding(
                          padding: const EdgeInsets.only(left: 3),
                          child: Icon(
                            Icons.link_off,
                            size: 13,
                            color: StageColors.textMuted.withValues(alpha: 0.55),
                          ),
                        ),
                      ),
                    if (dupCount > 1)
                      Padding(
                        padding: const EdgeInsets.only(left: 4),
                        child: Center(
                          child: Tooltip(
                            message:
                                'Song kommt $dupCount× in dieser Setlist vor',
                            child: Container(
                              padding: const EdgeInsets.symmetric(
                                horizontal: 5,
                                vertical: 1.5,
                              ),
                              decoration: BoxDecoration(
                                color:
                                    StageColors.amber.withValues(alpha: 0.22),
                                borderRadius: BorderRadius.circular(8),
                                border: Border.all(
                                  color: StageColors.amber,
                                  width: 0.8,
                                ),
                              ),
                              child: Text(
                                '$dupCount×',
                                style: const TextStyle(
                                  fontSize: 10,
                                  fontWeight: FontWeight.w800,
                                  color: StageColors.amber,
                                ),
                              ),
                            ),
                          ),
                        ),
                      ),
                    PopupMenuButton<String>(
                      tooltip: 'In anderes Set verschieben',
                      color: StageColors.bgElevated,
                      padding: EdgeInsets.zero,
                      constraints:
                          const BoxConstraints(minWidth: 28, minHeight: 28),
                      icon: const Icon(
                        Icons.drive_file_move_outline,
                        size: 16,
                        color: StageColors.textMuted,
                      ),
                      onSelected: onMoveToSet,
                      itemBuilder: (_) => [
                        ...setBreakSections.map(
                          (s) => PopupMenuItem<String>(
                            value: s.entryId,
                            child: Text('Nach "${s.label}" verschieben'),
                          ),
                        ),
                        const PopupMenuItem<String>(
                          value: '__END__',
                          child: Text('Ans Ende verschieben'),
                        ),
                      ],
                    ),
                    IconButton(
                      tooltip: 'Entfernen',
                      visualDensity: VisualDensity.compact,
                      padding: EdgeInsets.zero,
                      constraints:
                          const BoxConstraints(minWidth: 26, minHeight: 28),
                      icon: Icon(
                        Icons.close,
                        size: 15,
                        color: StageColors.red.withValues(alpha: 0.85),
                      ),
                      onPressed: onRemove,
                    ),
                  ],
                ),
              ),
            ),
          ],
        );
      },
    );
  }
}
