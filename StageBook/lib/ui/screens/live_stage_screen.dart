import 'dart:async';
import 'dart:io';

import 'package:file_picker/file_picker.dart';
import 'package:flutter/material.dart';
import 'package:uuid/uuid.dart';

import '../../data/stagebook_repository.dart';
import '../../models/stagebook_models.dart';
import '../../network/stage_lan_broadcast.dart';
import '../../network/stageplayer_client.dart';
import '../../services/midi_input_service.dart';
import '../../utils/setlist_timing.dart';
import '../dialogs/bandhelper_import_dialog.dart';
import '../dialogs/document_assignment_dialog.dart';
import '../dialogs/document_catalog_dialog.dart';
import '../dialogs/midi_osc_catalog_dialog.dart';
import '../dialogs/midi_osc_editor_dialog.dart';
import '../dialogs/setlist_catalog_dialog.dart';
import '../dialogs/setlist_editor_dialog.dart';
import '../dialogs/settings_dialog.dart';
import '../dialogs/song_catalog_dialog.dart';
import '../dialogs/song_editor_dialog.dart';
import '../theme/stage_theme.dart';
import '../widgets/document_sheet_viewer.dart';
import '../widgets/drummer_reflow_viewer.dart';
import '../widgets/ipad_preview_frame.dart';
import '../widgets/setlist_sidebar.dart';

const Map<String, String> _bottomFieldLabels = {
  'clock': 'Uhrzeit',
  'setRemaining': 'Restlaufzeit Set',
  'setlistRemaining': 'Restlaufzeit Setliste',
  'midiPreview': 'MIDI-/OSC-Vorschau',
  'autoscroll': 'AutoScroll-Umschalter',
};

class LiveStageScreen extends StatefulWidget {
  const LiveStageScreen({
    super.key,
    required this.repository,
    this.enableNetworking = true,
    this.previewMode = IpadPreviewMode.off,
    this.onChangePreviewMode,
  });

  final StageBookRepository repository;
  final bool enableNetworking;
  final IpadPreviewMode previewMode;
  final ValueChanged<IpadPreviewMode>? onChangePreviewMode;

  @override
  State<LiveStageScreen> createState() => _LiveStageScreenState();
}

class _LiveStageScreenState extends State<LiveStageScreen> {
  late final StagePlayerClient _stagePlayer;
  late final StageLanBroadcast _lan;
  late final MidiInputService _midiInput;
  Timer? _clockTimer;
  DateTime _now = DateTime.now();

  bool _sidebarVisible = true;
  late double _sidebarWidth;
  bool _lastStagePlayerPlaying = false;
  String? _selectedSongId;
  String? _selectedEntryId;
  late String _activeSetlistId;

  @override
  void initState() {
    super.initState();
    final repo = widget.repository;
    final s = repo.db.settings;

    _sidebarWidth = s.sidebarWidth.clamp(155.0, 380.0);
    _activeSetlistId = s.activeSetlistId.isNotEmpty
        ? s.activeSetlistId
        : (repo.activeSetlists.isNotEmpty
            ? repo.activeSetlists.first.id
            : SetlistSidebar.allSongsId);

    _stagePlayer = StagePlayerClient(
      host: s.stagePlayerHost,
      oscPort: s.stagePlayerOscPort,
      webPort: s.stagePlayerWebPort,
    );
    if (widget.enableNetworking) {
      _stagePlayer.start();
    }

    _lan = StageLanBroadcast(
      deviceId: const Uuid().v4().substring(0, 8),
      deviceName: s.deviceName,
      userName: repo.activeUser.displayName,
      port: s.lanBroadcastPort,
    );
    _lan.onRemoteSongSelected = _handleRemoteSongSelected;
    _lan.onDemotedToSlave = () {
      if (repo.db.settings.startAsMaster) {
        repo.db.settings.startAsMaster = false;
        repo.save();
      }
    };
    if (s.startAsMaster) {
      _lan.tracker.claimLocalMaster(repo.activeUser.displayName);
    }
    if (widget.enableNetworking) {
      _lan.start().then((_) {
        if (s.startAsMaster && mounted && _lan.isMaster) {
          _lan.claimMaster();
        }
      });
      _clockTimer = Timer.periodic(const Duration(seconds: 1), (_) {
        if (mounted) setState(() => _now = DateTime.now());
      });
    }

    _midiInput = MidiInputService(initialConfig: s.midiSidebarToggle);
    _midiInput.onSidebarToggleTriggered = () {
      if (mounted) {
        setState(() => _sidebarVisible = !_sidebarVisible);
      }
    };
    if (widget.enableNetworking && s.midiSidebarToggle.enabled) {
      _midiInput.startListening(portFilter: s.midiSidebarToggle.portName);
    }

    repo.addListener(_onRepoChanged);
    _stagePlayer.addListener(_onStagePlayerStateChanged);
    _lan.addListener(_onLiveStateChanged);

    _autoSelectFirstSong();
  }

  void _onRepoChanged() {
    if (!mounted) return;
    setState(() {
      if (_activeSetlistId != SetlistSidebar.allSongsId &&
          widget.repository.activeSetlists
              .every((s) => s.id != _activeSetlistId)) {
        _activeSetlistId = widget.repository.activeSetlists.isNotEmpty
            ? widget.repository.activeSetlists.first.id
            : SetlistSidebar.allSongsId;
      }
      if (_selectedSongId == null ||
          widget.repository.getSongById(_selectedSongId) == null) {
        _autoSelectFirstSong();
      }
    });
  }

  void _onStagePlayerStateChanged() {
    if (!mounted) return;
    final st = _stagePlayer.status;
    final autoToggle = widget.repository.db.settings.autoSidebarOnStagePlayerPlay;

    if (autoToggle && st.connected) {
      if (!_lastStagePlayerPlaying && st.playing) {
        _sidebarVisible = false; // Play started -> maximize lyrics/PDF
      } else if (_lastStagePlayerPlaying && !st.playing) {
        _sidebarVisible = true; // Stopped -> show setlist again
      }
      _lastStagePlayerPlaying = st.playing;
    } else if (!st.connected) {
      _lastStagePlayerPlaying = false;
    }
    setState(() {});
  }

  void _onLiveStateChanged() {
    if (mounted) setState(() {});
  }

  void _autoSelectFirstSong() {
    final repo = widget.repository;
    if (_activeSetlistId != SetlistSidebar.allSongsId) {
      final sl = repo.activeSetlists.cast<Setlist?>().firstWhere(
            (s) => s?.id == _activeSetlistId,
            orElse: () => null,
          );
      if (sl != null) {
        for (final e in sl.entries) {
          if (e.entryType == SetlistEntryType.song) {
            final song = repo.getSongById(e.songId);
            if (song != null && !song.isDeleted) {
              _selectedSongId = song.id;
              _selectedEntryId = e.id;
              return;
            }
          }
        }
      }
    }
    final all = repo.activeSongs;
    if (all.isNotEmpty) {
      _selectedSongId = all.first.id;
      _selectedEntryId = 'all_${all.first.id}';
    } else {
      _selectedSongId = null;
      _selectedEntryId = null;
    }
  }

  void _handleRemoteSongSelected(LanSongSelectEvent event) {
    final repo = widget.repository;
    final song = repo.getSongById(event.songId);
    if (song == null) return;
    setState(() {
      if (event.setlistId.isNotEmpty) {
        _activeSetlistId = event.setlistId;
      }
      _selectedSongId = song.id;
      _selectedEntryId = event.entryId.isNotEmpty ? event.entryId : null;
    });
  }

  Future<void> _selectSong(Song song, String entryId) async {
    setState(() {
      _selectedSongId = song.id;
      _selectedEntryId = entryId;
    });

    if (_lan.isMaster) {
      await _lan.broadcastSelectSong(
        setlistId: _activeSetlistId,
        entryId: entryId,
        songId: song.id,
        stagePlayerSongName: song.stagePlayerSongName,
      );

      if (widget.repository.db.settings.sendOscWhenMaster) {
        if (song.stagePlayerSongName.isNotEmpty) {
          await _stagePlayer.sendSelectSongByName(song.stagePlayerSongName);
        } else if (song.stagePlayerSongId != null &&
            song.stagePlayerSongId! > 0) {
          await _stagePlayer.sendSelectSongById(song.stagePlayerSongId!);
        }
      }
    }
  }

  Future<void> _confirmToggleMaster() async {
    if (_lan.isMaster) {
      final confirmed = await showDialog<bool>(
        context: context,
        builder: (ctx) => AlertDialog(
          title: const Text('Master-Rolle abgeben?'),
          content: const Text(
            'Dieses Gerät wechselt zurück in den Slave-Modus und sendet '
            'keine OSC-/Songwechsel-Befehle mehr an StagePlayer Pro oder andere Geräte.',
          ),
          actions: [
            TextButton(
              onPressed: () => Navigator.pop(ctx, false),
              child: const Text('Abbrechen'),
            ),
            FilledButton.icon(
              onPressed: () => Navigator.pop(ctx, true),
              icon: const Icon(Icons.cell_tower),
              label: const Text('Als Slave fortfahren'),
            ),
          ],
        ),
      );
      if (confirmed == true) {
        await _lan.releaseMaster();
        widget.repository.db.settings.startAsMaster = false;
        await widget.repository.save();
      }
      return;
    }

    final confirmed = await showDialog<bool>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: const Text('Master-Rolle übernehmen?'),
        content: Text(
          _lan.activeMasterName.isNotEmpty
              ? 'Aktueller Master ist "${_lan.activeMasterName}".\n'
                  'Dieses Gerät sendet danach Songwechsel an alle verbundenen Geräte '
                  'und steuert StagePlayer Pro per OSC.'
              : 'Dieses Gerät sendet danach Songwechsel an alle verbundenen Geräte '
                  'und steuert StagePlayer Pro per OSC.',
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.pop(ctx, false),
            child: const Text('Abbrechen'),
          ),
          FilledButton.icon(
            onPressed: () => Navigator.pop(ctx, true),
            icon: const Icon(Icons.cell_tower),
            label: const Text('Master übernehmen'),
          ),
        ],
      ),
    );
    if (confirmed == true) {
      await _lan.claimMaster();
      widget.repository.db.settings.startAsMaster = true;
      await widget.repository.save();
    }
  }

  Future<void> _openImportDialog() async {
    await showDialog<bool>(
      context: context,
      builder: (ctx) => BandHelperImportDialog(repository: widget.repository),
    );
  }

  Future<void> _openSettingsDialog() async {
    await showDialog<void>(
      context: context,
      builder: (ctx) => SettingsDialog(
        initialSettings: widget.repository.db.settings,
        users: widget.repository.db.users,
        activeUserId: widget.repository.activeUser.id,
        stagePlayerClient: _stagePlayer,
        midiInputService: _midiInput,
        onSave: (updated) async {
          updated
            ..sidebarWidth = _sidebarWidth
            ..bottomBarFields =
                List<String>.from(widget.repository.db.settings.bottomBarFields);
          await widget.repository.updateSettings(updated);
          if (updated.activeUserId.isNotEmpty &&
              updated.activeUserId != widget.repository.activeUser.id) {
            await widget.repository.setActiveUser(updated.activeUserId);
          }
          _stagePlayer.configure(
            host: updated.stagePlayerHost,
            oscPort: updated.stagePlayerOscPort,
            webPort: updated.stagePlayerWebPort,
          );
          _lan.updateIdentity(
            userName: widget.repository.activeUser.displayName,
            deviceName: updated.deviceName,
          );
          _midiInput.updateConfig(
            updated.midiSidebarToggle,
            allowListen: widget.enableNetworking,
          );
        },
      ),
    );
  }

  Future<void> _openSongCatalog() async {
    await showDialog<void>(
      context: context,
      builder: (ctx) => SongCatalogDialog(
        repository: widget.repository,
        onOpenSong: (song) {
          final repo = widget.repository;
          if (_activeSetlistId != SetlistSidebar.allSongsId) {
            final sl = repo.activeSetlists.cast<Setlist?>().firstWhere(
                  (s) => s?.id == _activeSetlistId,
                  orElse: () => null,
                );
            final matchEntry = sl?.entries.cast<SetlistEntry?>().firstWhere(
                  (e) =>
                      e?.entryType == SetlistEntryType.song &&
                      e?.songId == song.id,
                  orElse: () => null,
                );
            if (matchEntry != null) {
              _selectSong(song, matchEntry.id);
              return;
            }
          }
          setState(() => _activeSetlistId = SetlistSidebar.allSongsId);
          _selectSong(song, 'all_${song.id}');
        },
        onCreateSong: () => _openSongEditor(null),
        onEditSong: (song) => _openSongEditor(song),
        onAssignDocuments: (song) => _openDocumentAssignment(song),
        onEditMidiOsc: (song) => _openMidiOscEditor(song),
      ),
    );
  }

  Future<void> _openMidiOscCatalog() async {
    await showDialog<void>(
      context: context,
      builder: (ctx) => MidiOscCatalogDialog(repository: widget.repository),
    );
  }

  Future<void> _openDocumentCatalog() async {
    await showDialog<void>(
      context: context,
      builder: (ctx) => DocumentCatalogDialog(repository: widget.repository),
    );
  }

  Future<void> _openSetlistCatalog() async {
    await showDialog<void>(
      context: context,
      builder: (ctx) => SetlistCatalogDialog(
        repository: widget.repository,
        activeSetlistId: _activeSetlistId,
        defaultSongDurationSec:
            widget.repository.db.settings.defaultSongDurationSec,
        onSelectSetlist: (sl) {
          setState(() => _activeSetlistId = sl.id);
          widget.repository.setActiveSetlist(sl.id);
          _autoSelectFirstSong();
        },
        onCreateSetlist: () => _openSetlistEditor(null),
        onEditSetlist: (sl) => _openSetlistEditor(sl),
      ),
    );
  }

  Future<void> _openDocumentAssignment(Song song) async {
    await showDialog<void>(
      context: context,
      builder: (ctx) => DocumentAssignmentDialog(
        repository: widget.repository,
        song: song,
      ),
    );
  }

  Future<void> _openMidiOscEditor(Song song) async {
    await showDialog<void>(
      context: context,
      builder: (ctx) => MidiOscEditorDialog(
        repository: widget.repository,
        song: song,
        stagePlayerClient: _stagePlayer,
      ),
    );
  }

  Future<void> _openBottomBarConfig() async {
    final repo = widget.repository;
    final allKeys = kDefaultBottomBarFields;
    final enabledOrder = List<String>.from(
      repo.db.settings.bottomBarFields.where((k) => allKeys.contains(k)),
    );
    final disabledKeys =
        allKeys.where((k) => !enabledOrder.contains(k)).toList();

    final orderedItems = [...enabledOrder, ...disabledKeys];
    final enabledSet = enabledOrder.toSet();

    final saved = await showDialog<List<String>>(
      context: context,
      builder: (ctx) => StatefulBuilder(
        builder: (ctx, setDlgState) => AlertDialog(
          title: const Row(
            children: [
              Icon(Icons.tune, color: StageColors.cyan),
              SizedBox(width: 8),
              Text('Untere Leiste konfigurieren'),
            ],
          ),
          content: SizedBox(
            width: 440,
            child: Column(
              mainAxisSize: MainAxisSize.min,
              children: orderedItems.asMap().entries.map((entry) {
                final i = entry.key;
                final key = entry.value;
                final isOn = enabledSet.contains(key);
                return ListTile(
                  dense: true,
                  leading: Checkbox(
                    value: isOn,
                    onChanged: (v) => setDlgState(() {
                      if (v == true) {
                        enabledSet.add(key);
                      } else {
                        enabledSet.remove(key);
                      }
                    }),
                  ),
                  title: Text(_bottomFieldLabels[key] ?? key),
                  trailing: Row(
                    mainAxisSize: MainAxisSize.min,
                    children: [
                      IconButton(
                        icon: const Icon(Icons.arrow_upward, size: 16),
                        onPressed: i > 0
                            ? () => setDlgState(() {
                                  final item = orderedItems.removeAt(i);
                                  orderedItems.insert(i - 1, item);
                                })
                            : null,
                      ),
                      IconButton(
                        icon: const Icon(Icons.arrow_downward, size: 16),
                        onPressed: i < orderedItems.length - 1
                            ? () => setDlgState(() {
                                  final item = orderedItems.removeAt(i);
                                  orderedItems.insert(i + 1, item);
                                })
                            : null,
                      ),
                    ],
                  ),
                );
              }).toList(),
            ),
          ),
          actions: [
            TextButton(
              onPressed: () => Navigator.pop(ctx),
              child: const Text('Abbrechen'),
            ),
            FilledButton(
              onPressed: () {
                final result =
                    orderedItems.where((k) => enabledSet.contains(k)).toList();
                Navigator.pop(ctx, result);
              },
              child: const Text('Speichern'),
            ),
          ],
        ),
      ),
    );

    if (saved != null) {
      repo.db.settings.bottomBarFields = saved;
      await repo.save();
      if (mounted) setState(() {});
    }
  }

  Future<void> _editPersonalNotesDialog(Song song, UserSongSettings uss) async {
    final ctrl = TextEditingController(text: uss.personalNotes);
    final saved = await showDialog<bool>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: Text(
          'Persönliche Notiz — "${song.title}" (${widget.repository.activeUser.displayName})',
        ),
        content: SizedBox(
          width: 520,
          child: TextField(
            controller: ctrl,
            autofocus: true,
            maxLines: 6,
            decoration: const InputDecoration(
              hintText: 'Nur für dich sichtbar...',
              alignLabelWithHint: true,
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
      uss.personalNotes = ctrl.text.trim();
      await widget.repository.upsertUserSongSettings(uss);
    }
  }

  Future<void> _openSongEditor(Song? song) async {
    final repo = widget.repository;
    final activeUser = repo.activeUser;
    final uss =
        song != null ? repo.getUserSongSettings(activeUser.id, song.id) : null;
    await showDialog<void>(
      context: context,
      builder: (ctx) => SongEditorDialog(
        existingSong: song,
        activeUser: activeUser,
        userSongSettings: uss,
        onSave: (updated, personalLyrics, personalNotes) async {
          await repo.upsertSong(updated);
          final targetUss = repo.getUserSongSettings(activeUser.id, updated.id);
          targetUss
            ..reflowLyricsText = personalLyrics
            ..personalNotes = personalNotes;
          await repo.upsertUserSongSettings(targetUss);
          setState(() => _selectedSongId = updated.id);
        },
        onDelete: song != null
            ? () async {
                await repo.softDeleteSong(song.id);
                _autoSelectFirstSong();
              }
            : null,
        onOpenDocuments:
            song != null ? () => _openDocumentAssignment(song) : null,
        onOpenMidiOsc: song != null ? () => _openMidiOscEditor(song) : null,
      ),
    );
  }

  Future<void> _openSetlistEditor(Setlist? setlist) async {
    final repo = widget.repository;
    await showDialog<void>(
      context: context,
      builder: (ctx) => SetlistEditorDialog(
        existingSetlist: setlist,
        allSongs: repo.activeSongs,
        songsById: repo.db.songs,
        allSetlists: repo.activeSetlists,
        defaultSongDurationSec: repo.db.settings.defaultSongDurationSec,
        initialTargetSetDurationMin: repo.db.settings.targetSetDurationMin,
        onTargetSetDurationChanged: (min) {
          repo.db.settings.targetSetDurationMin = min;
          repo.save();
        },
        onSave: (updated) async {
          await repo.upsertSetlist(updated);
          setState(() => _activeSetlistId = updated.id);
          await repo.setActiveSetlist(updated.id);
        },
        onDelete: setlist != null
            ? () async {
                await repo.softDeleteSetlist(setlist.id);
                setState(() => _activeSetlistId = SetlistSidebar.allSongsId);
              }
            : null,
      ),
    );
  }

  Future<void> _attachDocumentToCurrentSong(Song song) async {
    final picked = await FilePicker.pickFiles(
      dialogTitle: 'PDF, Bild oder Textdatei wählen',
      type: FileType.custom,
      allowedExtensions: const ['pdf', 'jpg', 'jpeg', 'png', 'txt'],
    );
    if (picked.isEmpty) return;
    final pf = picked.first;
    final path = pf.path;
    if (path == null || path.isEmpty) return;
    final baseName = pf.name.contains('.')
        ? pf.name.substring(0, pf.name.lastIndexOf('.'))
        : pf.name;
    final asset = await widget.repository.attachDocumentToSong(
      song: song,
      sourceFile: File(path),
      displayName: baseName,
      users: [widget.repository.activeUser.displayName],
    );
    final uss = widget.repository.getUserSongSettings(
      widget.repository.activeUser.id,
      song.id,
    );
    uss.selectedDocumentId = asset.id;
    await widget.repository.upsertUserSongSettings(uss);
  }

  String _formatClock(double seconds) {
    final s = seconds.isFinite && seconds > 0 ? seconds.floor() : 0;
    final m = s ~/ 60;
    final rem = s % 60;
    return '${m.toString().padLeft(2, '0')}:${rem.toString().padLeft(2, '0')}';
  }

  String _formatWallClock(DateTime dt) {
    return '${dt.hour.toString().padLeft(2, '0')}:'
        '${dt.minute.toString().padLeft(2, '0')}:'
        '${dt.second.toString().padLeft(2, '0')}';
  }

  Widget _buildStatusPill({
    required IconData icon,
    required String label,
    required String value,
    required Color accent,
    String? tooltip,
  }) {
    final pill = Container(
      padding: const EdgeInsets.symmetric(horizontal: 9, vertical: 5),
      decoration: BoxDecoration(
        color: StageColors.bgElevated,
        borderRadius: BorderRadius.circular(8),
        border: Border.all(color: accent.withValues(alpha: 0.45)),
      ),
      child: Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          Icon(icon, size: 14, color: accent),
          const SizedBox(width: 5),
          Text(
            '$label: ',
            style: const TextStyle(fontSize: 11, color: StageColors.textMuted),
          ),
          Text(
            value,
            style: TextStyle(
              fontSize: 12.5,
              fontWeight: FontWeight.w800,
              color: accent,
              fontFeatures: const [FontFeature.tabularFigures()],
            ),
          ),
        ],
      ),
    );
    return tooltip != null ? Tooltip(message: tooltip, child: pill) : pill;
  }

  @override
  void dispose() {
    _clockTimer?.cancel();
    widget.repository.removeListener(_onRepoChanged);
    _stagePlayer.removeListener(_onStagePlayerStateChanged);
    _lan.removeListener(_onLiveStateChanged);
    _stagePlayer.dispose();
    _lan.dispose();
    _midiInput.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final repo = widget.repository;
    final activeUser = repo.activeUser;
    final currentSong = repo.getSongById(_selectedSongId);
    final spStatus = _stagePlayer.status;

    final userSettings = currentSong != null
        ? repo.getUserSongSettings(activeUser.id, currentSong.id)
        : null;
    final activeViewMode =
        userSettings?.viewModeOverride ?? activeUser.preferredViewMode;

    final userDocuments = currentSong != null
        ? repo.documentsForSongAndUser(currentSong, activeUser.id)
        : const <DocumentAsset>[];
    final allBandDocCount = currentSong != null
        ? repo
            .documentsForSongAndUser(
              currentSong,
              activeUser.id,
              includeAllBandUsers: true,
            )
            .length
        : 0;
    final otherBandDocCount =
        (allBandDocCount - userDocuments.length).clamp(0, allBandDocCount);

    final userPresets = currentSong != null
        ? repo.midiPresetsForSongAndUser(currentSong, activeUser.id)
        : const <MidiPreset>[];
    final midiOnlyPresets = userPresets.where((p) => !p.isOscPreset).toList();

    final songMatch = currentSong != null &&
        currentSong.stagePlayerSongName.isNotEmpty &&
        spStatus.matchesSongName(currentSong.stagePlayerSongName);

    final activeSetlist = repo.activeSetlists.cast<Setlist?>().firstWhere(
          (s) => s?.id == _activeSetlistId,
          orElse: () => null,
        );

    final defaultDurationSec = repo.db.settings.defaultSongDurationSec;
    final visibleFields = repo.db.settings.setlistFieldsForUser(activeUser.id);

    final timing = activeSetlist != null
        ? calculateSetlistTiming(
            entries: activeSetlist.entries,
            songsById: repo.db.songs,
            currentEntryId: _selectedEntryId,
            currentSongId: _selectedSongId,
            activeSongLiveRemainingSec: (songMatch && spStatus.remainingSec > 0)
                ? spStatus.remainingSec
                : null,
            defaultSongDurationSec: defaultDurationSec,
          )
        : const SetlistTimingSummary(
            setRemainingSec: 0,
            setlistRemainingSec: 0,
            currentSetName: '',
            remainingSongsInSet: 0,
            remainingSongsInSetlist: 0,
          );

    final singerAccent = currentSong != null
        ? (singerColorFor(currentSong.primarySinger) ?? StageColors.cyan)
        : StageColors.cyan;

    final bottomFields = repo.db.settings.bottomBarFields;
    final bottomWidgets = <Widget>[];
    for (final field in bottomFields) {
      if (field == 'clock') {
        bottomWidgets.add(_buildStatusPill(
          icon: Icons.schedule,
          label: 'Uhrzeit',
          value: _formatWallClock(_now),
          accent: StageColors.textPrimary,
        ));
      } else if (field == 'setRemaining') {
        bottomWidgets.add(_buildStatusPill(
          icon: Icons.layers_outlined,
          label: timing.currentSetName.isNotEmpty
              ? 'Rest ${timing.currentSetName}'
              : 'Rest Set',
          value: activeSetlist != null
              ? formatDurationClock(timing.setRemainingSec)
              : '--:--',
          accent: StageColors.cyan,
          tooltip: '${timing.remainingSongsInSet} Song(s) im aktuellen Set',
        ));
      } else if (field == 'setlistRemaining') {
        bottomWidgets.add(_buildStatusPill(
          icon: Icons.queue_music,
          label: 'Rest Setliste',
          value: activeSetlist != null
              ? formatDurationClock(timing.setlistRemainingSec)
              : '--:--',
          accent: StageColors.amber,
          tooltip:
              '${timing.remainingSongsInSetlist} Song(s) bis Ende der Setliste',
        ));
      } else if (field == 'midiPreview' && currentSong != null) {
        bottomWidgets.add(ConstrainedBox(
          constraints: const BoxConstraints(minWidth: 140, maxWidth: 280),
          child: InkWell(
            onTap: () => _openMidiOscEditor(currentSong),
            borderRadius: BorderRadius.circular(8),
            child: Container(
              padding: const EdgeInsets.symmetric(horizontal: 9, vertical: 6),
              decoration: BoxDecoration(
                color: StageColors.bgElevated,
                borderRadius: BorderRadius.circular(8),
                border: Border.all(color: StageColors.border),
              ),
              child: Row(
                children: [
                  const Icon(Icons.piano, size: 15, color: StageColors.purple),
                  const SizedBox(width: 6),
                  Expanded(
                    child: Text(
                      midiOnlyPresets.isEmpty
                          ? (currentSong.stagePlayerSongName.isNotEmpty
                              ? 'OSC: "${currentSong.stagePlayerSongName}"'
                              : 'Keine MIDI-Befehle')
                          : midiOnlyPresets
                              .map((p) => p.toSummaryString())
                              .join(' | '),
                      maxLines: 1,
                      overflow: TextOverflow.ellipsis,
                      style: const TextStyle(fontSize: 11.5),
                    ),
                  ),
                ],
              ),
            ),
          ),
        ));
      } else if (field == 'autoscroll' && userSettings != null) {
        bottomWidgets.add(DropdownButton<AutoscrollMode>(
          value: userSettings.autoscrollMode,
          dropdownColor: StageColors.bgElevated,
          underline: const SizedBox.shrink(),
          isDense: true,
          style: const TextStyle(fontSize: 12, color: StageColors.textPrimary),
          items: const [
            DropdownMenuItem(
              value: AutoscrollMode.off,
              child: Text('AutoScroll: Aus'),
            ),
            DropdownMenuItem(
              value: AutoscrollMode.stagePlayerSync,
              child: Text('AutoScroll: SP-Sync'),
            ),
            DropdownMenuItem(
              value: AutoscrollMode.timer,
              child: Text('AutoScroll: Timer'),
            ),
          ],
          onChanged: (mode) {
            if (mode == null) return;
            userSettings.autoscrollMode = mode;
            repo.upsertUserSongSettings(userSettings);
          },
        ));
      }
    }

    return Scaffold(
      body: SafeArea(
        child: Column(
          children: [
            // === CLEAN SINGLE-ROW TOP BAR (fits 810px iPad Portrait with ZERO clipping!) ===
            Container(
              height: 50,
              padding: const EdgeInsets.symmetric(horizontal: 6),
              decoration: const BoxDecoration(
                color: StageColors.bgSurface,
                border: Border(bottom: BorderSide(color: StageColors.border)),
              ),
              child: Row(
                children: [
                  // Larger touch-friendly Setlist Toggle button
                  Tooltip(
                    message: _sidebarVisible
                        ? 'Setlist ausblenden'
                        : 'Setlist einblenden',
                    child: Material(
                      color: Colors.transparent,
                      child: InkWell(
                        onTap: () =>
                            setState(() => _sidebarVisible = !_sidebarVisible),
                        borderRadius: BorderRadius.circular(8),
                        child: Container(
                          width: 44,
                          height: 36,
                          alignment: Alignment.center,
                          decoration: BoxDecoration(
                            color: _sidebarVisible
                                ? StageColors.cyan.withValues(alpha: 0.16)
                                : StageColors.bgElevated,
                            borderRadius: BorderRadius.circular(8),
                            border: Border.all(
                              color: _sidebarVisible
                                  ? StageColors.cyan
                                  : StageColors.border,
                              width: _sidebarVisible ? 1.4 : 1.0,
                            ),
                          ),
                          child: Icon(
                            _sidebarVisible ? Icons.menu_open : Icons.menu,
                            size: 24,
                            color: StageColors.cyan,
                          ),
                        ),
                      ),
                    ),
                  ),
                  const SizedBox(width: 10),

                  // Inline Active Song indicator: Title + Artist stacked cleanly
                  Expanded(
                    child: currentSong != null
                        ? Row(
                            children: [
                              Container(
                                width: 9,
                                height: 9,
                                decoration: BoxDecoration(
                                  color: singerAccent,
                                  shape: BoxShape.circle,
                                ),
                              ),
                              const SizedBox(width: 8),
                              Expanded(
                                child: Column(
                                  mainAxisAlignment: MainAxisAlignment.center,
                                  crossAxisAlignment: CrossAxisAlignment.start,
                                  children: [
                                    Text(
                                      currentSong.title,
                                      maxLines: 1,
                                      overflow: TextOverflow.ellipsis,
                                      style: const TextStyle(
                                        fontSize: 14,
                                        height: 1.12,
                                        fontWeight: FontWeight.w800,
                                        color: Colors.white,
                                      ),
                                    ),
                                    if (currentSong.artist.isNotEmpty)
                                      Text(
                                        currentSong.artist,
                                        maxLines: 1,
                                        overflow: TextOverflow.ellipsis,
                                        style: const TextStyle(
                                          fontSize: 11.5,
                                          height: 1.12,
                                          fontWeight: FontWeight.w500,
                                          color: Color(0xFFCBD5E1),
                                        ),
                                      ),
                                  ],
                                ),
                              ),
                            ],
                          )
                        : const Text(
                            'StageBook',
                            style: TextStyle(
                              fontSize: 14,
                              fontWeight: FontWeight.w800,
                            ),
                          ),
                  ),
                  const SizedBox(width: 6),

                  // Toggleable & Persistent Master / Slave Pill
                  Tooltip(
                    message: _lan.isMaster
                        ? 'MASTER (${_lan.peers.length} Peers) — tippen um auf Slave umzuschalten'
                        : (_lan.activeMasterName.isNotEmpty
                            ? 'SLAVE ← ${_lan.activeMasterName} — tippen um Master zu übernehmen'
                            : 'SLAVE — tippen um Master zu übernehmen'),
                    child: InkWell(
                      onTap: _confirmToggleMaster,
                      borderRadius: BorderRadius.circular(6),
                      child: Container(
                        height: 32,
                        padding: const EdgeInsets.symmetric(horizontal: 9),
                        decoration: BoxDecoration(
                          color: (_lan.isMaster
                                  ? StageColors.green
                                  : StageColors.bgElevated)
                              .withValues(alpha: _lan.isMaster ? 0.22 : 1.0),
                          borderRadius: BorderRadius.circular(6),
                          border: Border.all(
                            color: _lan.isMaster
                                ? StageColors.green
                                : StageColors.border,
                          ),
                        ),
                        child: Row(
                          mainAxisSize: MainAxisSize.min,
                          children: [
                            Icon(
                              Icons.cell_tower,
                              size: 14,
                              color: _lan.isMaster
                                  ? StageColors.green
                                  : StageColors.textMuted,
                            ),
                            const SizedBox(width: 4),
                            Text(
                              _lan.isMaster ? 'MASTER' : 'SLAVE',
                              style: TextStyle(
                                fontSize: 11,
                                fontWeight: FontWeight.w800,
                                color: _lan.isMaster
                                    ? StageColors.green
                                    : StageColors.textPrimary,
                              ),
                            ),
                          ],
                        ),
                      ),
                    ),
                  ),
                  const SizedBox(width: 6),

                  // Compact StagePlayer Pro Status Pill (NO clipping warning triangle)
                  Tooltip(
                    message: spStatus.connected
                        ? 'StagePlayer Pro: "${spStatus.loadedSongTitle}" '
                            '(${_formatClock(spStatus.positionSec)} / -${_formatClock(spStatus.remainingSec)})'
                        : 'StagePlayer Pro offline',
                    child: Container(
                      height: 32,
                      padding: const EdgeInsets.symmetric(horizontal: 8),
                      decoration: BoxDecoration(
                        color: StageColors.bgElevated,
                        borderRadius: BorderRadius.circular(6),
                        border: Border.all(
                          color: !spStatus.connected
                              ? StageColors.border
                              : (songMatch
                                  ? StageColors.green
                                  : StageColors.amber),
                        ),
                      ),
                      child: Row(
                        mainAxisSize: MainAxisSize.min,
                        children: [
                          Icon(
                            spStatus.connected
                                ? (spStatus.playing
                                    ? Icons.play_arrow
                                    : Icons.stop)
                                : Icons.cloud_off,
                            size: 14,
                            color: !spStatus.connected
                                ? StageColors.textMuted
                                : (songMatch
                                    ? StageColors.green
                                    : StageColors.amber),
                          ),
                          const SizedBox(width: 4),
                          Text(
                            spStatus.connected
                                ? (spStatus.playing
                                    ? _formatClock(spStatus.positionSec)
                                    : 'SP')
                                : 'SP',
                            style: TextStyle(
                              fontSize: 11.5,
                              fontWeight: FontWeight.w700,
                              color: !spStatus.connected
                                  ? StageColors.textMuted
                                  : (songMatch
                                      ? StageColors.green
                                      : StageColors.amber),
                              fontFeatures: const [
                                FontFeature.tabularFigures(),
                              ],
                            ),
                          ),
                        ],
                      ),
                    ),
                  ),

                  // Larger touch-friendly Start/Stop button (when Master)
                  if (_lan.isMaster) ...[
                    const SizedBox(width: 6),
                    _TransportButton(
                      height: 34,
                      backgroundColor: spStatus.playing && spStatus.stopArmSec > 0
                          ? StageColors.amber
                          : (spStatus.playing
                              ? StageColors.green
                              : StageColors.bgElevated),
                      borderColor: spStatus.playing && spStatus.stopArmSec > 0
                          ? StageColors.amber
                          : StageColors.green,
                      foregroundColor: spStatus.playing
                          ? const Color(0xFF06131A)
                          : StageColors.green,
                      icon: spStatus.playing
                          ? Icons.stop_rounded
                          : Icons.play_arrow_rounded,
                      label: spStatus.playing && spStatus.stopArmSec > 0
                          ? 'STOPP? (${spStatus.stopArmSec.ceil()}s)'
                          : (spStatus.playing ? 'STOP' : 'START'),
                      onTap: () => _stagePlayer.sendStartStop(),
                    ),
                  ],

                  // Larger, unmistakable HAVARIE status & toggle button
                  if (_lan.isMaster ||
                      (spStatus.connected && spStatus.havarieActive)) ...[
                    const SizedBox(width: 6),
                    _TransportButton(
                      height: 34,
                      backgroundColor:
                          spStatus.connected && spStatus.havarieActive
                              ? const Color(0xFFDC2626)
                              : StageColors.bgElevated,
                      borderColor: spStatus.connected && spStatus.havarieActive
                          ? Colors.white
                          : StageColors.red.withValues(alpha: 0.7),
                      borderWidth:
                          spStatus.connected && spStatus.havarieActive
                              ? 2.0
                              : 1.0,
                      foregroundColor:
                          spStatus.connected && spStatus.havarieActive
                              ? Colors.white
                              : StageColors.red,
                      icon: spStatus.connected && spStatus.havarieActive
                          ? Icons.warning_rounded
                          : Icons.volume_off,
                      label: spStatus.connected && spStatus.havarieActive
                          ? 'HAVARIE EIN'
                          : 'HAVARIE',
                      onTap: _lan.isMaster
                          ? () => _stagePlayer.sendHavarie()
                          : null,
                    ),
                  ],

                  // Unified Song-, Kataloge- & App-Aktionen Menu (`⋮`)
                  PopupMenuButton<String>(
                    tooltip: 'Kataloge, Song- & App-Aktionen',
                    color: StageColors.bgElevated,
                    icon: const Icon(Icons.more_vert, size: 21),
                    onSelected: (value) {
                      switch (value) {
                        case 'cat_songs':
                          _openSongCatalog();
                        case 'cat_midi_osc':
                          _openMidiOscCatalog();
                        case 'cat_documents':
                          _openDocumentCatalog();
                        case 'cat_setlists':
                          _openSetlistCatalog();
                        case 'toggle_mode':
                          if (userSettings != null) {
                            userSettings.viewModeOverride =
                                activeViewMode == ViewMode.reflowText
                                    ? ViewMode.document
                                    : ViewMode.reflowText;
                            repo.upsertUserSongSettings(userSettings);
                          }
                        case 'assign_docs':
                          if (currentSong != null) {
                            _openDocumentAssignment(currentSong);
                          }
                        case 'attach_doc':
                          if (currentSong != null) {
                            _attachDocumentToCurrentSong(currentSong);
                          }
                        case 'edit_notes':
                          if (currentSong != null && userSettings != null) {
                            _editPersonalNotesDialog(currentSong, userSettings);
                          }
                        case 'edit_midi':
                          if (currentSong != null) {
                            _openMidiOscEditor(currentSong);
                          }
                        case 'edit_song':
                          if (currentSong != null) {
                            _openSongEditor(currentSong);
                          }
                        case 'import_bh':
                          _openImportDialog();
                        case 'ipad_off':
                          widget.onChangePreviewMode?.call(IpadPreviewMode.off);
                        case 'ipad_land':
                          widget.onChangePreviewMode
                              ?.call(IpadPreviewMode.landscape10);
                        case 'ipad_port':
                          widget.onChangePreviewMode
                              ?.call(IpadPreviewMode.portrait10);
                        case 'settings':
                          _openSettingsDialog();
                      }
                    },
                    itemBuilder: (_) => [
                      // === KATALOGE ===
                      const PopupMenuItem(
                        value: 'cat_songs',
                        child: ListTile(
                          dense: true,
                          contentPadding: EdgeInsets.zero,
                          leading: Icon(
                            Icons.library_music,
                            color: StageColors.cyan,
                          ),
                          title: Text('Katalog: Songs'),
                        ),
                      ),
                      const PopupMenuItem(
                        value: 'cat_midi_osc',
                        child: ListTile(
                          dense: true,
                          contentPadding: EdgeInsets.zero,
                          leading: Icon(Icons.piano, color: StageColors.purple),
                          title: Text('Katalog: MIDI / OSC'),
                        ),
                      ),
                      const PopupMenuItem(
                        value: 'cat_documents',
                        child: ListTile(
                          dense: true,
                          contentPadding: EdgeInsets.zero,
                          leading: Icon(
                            Icons.description_outlined,
                            color: StageColors.green,
                          ),
                          title: Text('Katalog: Dokumente'),
                        ),
                      ),
                      const PopupMenuItem(
                        value: 'cat_setlists',
                        child: ListTile(
                          dense: true,
                          contentPadding: EdgeInsets.zero,
                          leading: Icon(
                            Icons.star_outline,
                            color: StageColors.amber,
                          ),
                          title: Text('Katalog: Setlists (Favoriten)'),
                        ),
                      ),
                      const PopupMenuDivider(),
                      // === AKTUELLER SONG ===
                      if (currentSong != null && userSettings != null) ...[
                        PopupMenuItem(
                          value: 'toggle_mode',
                          child: ListTile(
                            dense: true,
                            contentPadding: EdgeInsets.zero,
                            leading: Icon(
                              activeViewMode == ViewMode.reflowText
                                  ? Icons.picture_as_pdf_outlined
                                  : Icons.text_fields,
                              color: StageColors.cyan,
                            ),
                            title: Text(
                              activeViewMode == ViewMode.reflowText
                                  ? 'Ansicht: PDF / Bild'
                                  : 'Ansicht: Persönlicher Text',
                            ),
                          ),
                        ),
                        const PopupMenuItem(
                          value: 'assign_docs',
                          child: ListTile(
                            dense: true,
                            contentPadding: EdgeInsets.zero,
                            leading: Icon(Icons.assignment_ind_outlined),
                            title: Text('Dokumente zuweisen'),
                          ),
                        ),
                        const PopupMenuItem(
                          value: 'attach_doc',
                          child: ListTile(
                            dense: true,
                            contentPadding: EdgeInsets.zero,
                            leading: Icon(Icons.attach_file),
                            title: Text('PDF / Bild anhängen'),
                          ),
                        ),
                        const PopupMenuItem(
                          value: 'edit_notes',
                          child: ListTile(
                            dense: true,
                            contentPadding: EdgeInsets.zero,
                            leading: Icon(
                              Icons.sticky_note_2_outlined,
                              color: StageColors.amber,
                            ),
                            title: Text('Persönliche Notiz bearbeiten'),
                          ),
                        ),
                        const PopupMenuItem(
                          value: 'edit_midi',
                          child: ListTile(
                            dense: true,
                            contentPadding: EdgeInsets.zero,
                            leading: Icon(
                              Icons.piano,
                              color: StageColors.purple,
                            ),
                            title: Text('MIDI & OSC bearbeiten'),
                          ),
                        ),
                        const PopupMenuItem(
                          value: 'edit_song',
                          child: ListTile(
                            dense: true,
                            contentPadding: EdgeInsets.zero,
                            leading: Icon(Icons.edit_note_outlined),
                            title: Text('Song bearbeiten'),
                          ),
                        ),
                        const PopupMenuDivider(),
                      ],
                      // === APP & VORSCHAU ===
                      const PopupMenuItem(
                        value: 'import_bh',
                        child: ListTile(
                          dense: true,
                          contentPadding: EdgeInsets.zero,
                          leading: Icon(Icons.folder_copy_outlined),
                          title: Text('BandHelper-Backup importieren'),
                        ),
                      ),
                      if (widget.onChangePreviewMode != null) ...[
                        const PopupMenuDivider(),
                        PopupMenuItem(
                          value: 'ipad_off',
                          child: ListTile(
                            dense: true,
                            contentPadding: EdgeInsets.zero,
                            leading: Icon(
                              widget.previewMode == IpadPreviewMode.off
                                  ? Icons.check
                                  : Icons.desktop_windows,
                              size: 18,
                            ),
                            title: const Text('Ansicht: Desktop / Vollbild'),
                          ),
                        ),
                        PopupMenuItem(
                          value: 'ipad_land',
                          child: ListTile(
                            dense: true,
                            contentPadding: EdgeInsets.zero,
                            leading: Icon(
                              widget.previewMode == IpadPreviewMode.landscape10
                                  ? Icons.check
                                  : Icons.tablet_mac,
                              size: 18,
                            ),
                            title: const Text('iPad 10" Querformat (1080×810)'),
                          ),
                        ),
                        PopupMenuItem(
                          value: 'ipad_port',
                          child: ListTile(
                            dense: true,
                            contentPadding: EdgeInsets.zero,
                            leading: Icon(
                              widget.previewMode == IpadPreviewMode.portrait10
                                  ? Icons.check
                                  : Icons.tablet_mac,
                              size: 18,
                            ),
                            title: const Text('iPad 10" Hochformat (810×1080)'),
                          ),
                        ),
                      ],
                      const PopupMenuDivider(),
                      PopupMenuItem(
                        value: 'settings',
                        child: ListTile(
                          dense: true,
                          contentPadding: EdgeInsets.zero,
                          leading: const Icon(Icons.settings_outlined),
                          title: Text(
                            'Einstellungen (${activeUser.displayName})',
                          ),
                        ),
                      ),
                    ],
                  ),
                ],
              ),
            ),

            // === MAIN CONTENT AREA (MAXIMIZED VIEWER + RESIZABLE SETLIST) ===
            Expanded(
              child: Row(
                children: [
                  if (_sidebarVisible) ...[
                    SetlistSidebar(
                      width: _sidebarWidth,
                      setlists: repo.activeSetlists,
                      activeSetlistId: _activeSetlistId,
                      allSongs: repo.activeSongs,
                      songsById: repo.db.songs,
                      selectedSongId: _selectedSongId,
                      selectedEntryId: _selectedEntryId,
                      activeUserName: activeUser.displayName,
                      visibleFields: visibleFields,
                      defaultSongDurationSec: defaultDurationSec,
                      onSelectSetlist: (id) {
                        setState(() => _activeSetlistId = id);
                        repo.setActiveSetlist(id);
                      },
                      onSelectSong: _selectSong,
                      onCreateSetlist: () => _openSetlistEditor(null),
                      onEditActiveSetlist: () =>
                          _openSetlistEditor(activeSetlist),
                      onOpenSetlistCatalog: _openSetlistCatalog,
                      onCreateSong: () => _openSongEditor(null),
                    ),
                    // Draggable vertical splitter for continuous width resizing
                    MouseRegion(
                      cursor: SystemMouseCursors.resizeColumn,
                      child: GestureDetector(
                        behavior: HitTestBehavior.opaque,
                        onHorizontalDragUpdate: (details) {
                          setState(() {
                            _sidebarWidth =
                                (_sidebarWidth + details.delta.dx)
                                    .clamp(155.0, 380.0);
                          });
                        },
                        onHorizontalDragEnd: (_) {
                          repo.db.settings.sidebarWidth = _sidebarWidth;
                          repo.save();
                        },
                        child: Container(
                          width: 8,
                          color: StageColors.bgMain,
                          alignment: Alignment.center,
                          child: Container(
                            width: 2,
                            height: 44,
                            decoration: BoxDecoration(
                              color: StageColors.border,
                              borderRadius: BorderRadius.circular(2),
                            ),
                          ),
                        ),
                      ),
                    ),
                  ],
                  Expanded(
                    child: currentSong == null || userSettings == null
                        ? Center(
                            child: Column(
                              mainAxisSize: MainAxisSize.min,
                              children: [
                                const Icon(
                                  Icons.library_music_outlined,
                                  size: 64,
                                  color: StageColors.textMuted,
                                ),
                                const SizedBox(height: 14),
                                const Text(
                                  'Willkommen bei StageBook',
                                  style: TextStyle(
                                    fontSize: 22,
                                    fontWeight: FontWeight.w700,
                                  ),
                                ),
                                const SizedBox(height: 8),
                                const Text(
                                  'Importiere dein BandHelper-Backup oder lege einen neuen Song an.',
                                  style: TextStyle(color: StageColors.textMuted),
                                ),
                                const SizedBox(height: 18),
                                FilledButton.icon(
                                  onPressed: _openImportDialog,
                                  icon: const Icon(Icons.folder_open),
                                  label: const Text(
                                    'BandHelper-Backup importieren',
                                  ),
                                ),
                              ],
                            ),
                          )
                        : activeViewMode == ViewMode.reflowText
                            ? DrummerReflowViewer(
                                song: currentSong,
                                user: activeUser,
                                settings: userSettings,
                                stagePlayerConnected: spStatus.connected,
                                stagePlayerPlaying: spStatus.playing,
                                stagePlayerPosSec: spStatus.positionSec,
                                stagePlayerDurationSec: spStatus.durationSec,
                                onSaveSettings: (updated) {
                                  repo.upsertUserSongSettings(updated);
                                },
                              )
                            : DocumentSheetViewer(
                                song: currentSong,
                                user: activeUser,
                                userDocuments: userDocuments,
                                otherBandDocumentCount: otherBandDocCount,
                                selectedDocumentId:
                                    userSettings.selectedDocumentId,
                                personalNotes: userSettings.personalNotes,
                                resolveFile: repo.resolveAssetFile,
                                onSelectDocument: (docId) {
                                  userSettings.selectedDocumentId = docId;
                                  repo.upsertUserSongSettings(userSettings);
                                },
                                onAttachDocument: () =>
                                    _attachDocumentToCurrentSong(currentSong),
                                onOpenAssignment: () =>
                                    _openDocumentAssignment(currentSong),
                                onEditPersonalNotes: () =>
                                    _editPersonalNotesDialog(
                                  currentSong,
                                  userSettings,
                                ),
                                onSwitchToReflow: () {
                                  userSettings.viewModeOverride =
                                      ViewMode.reflowText;
                                  repo.upsertUserSongSettings(userSettings);
                                },
                              ),
                  ),
                ],
              ),
            ),

            // === CONFIGURABLE BOTTOM STATUS BAR ===
            Container(
              padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 6),
              decoration: const BoxDecoration(
                color: StageColors.bgSurface,
                border: Border(top: BorderSide(color: StageColors.border)),
              ),
              child: Row(
                children: [
                  Expanded(
                    child: SingleChildScrollView(
                      scrollDirection: Axis.horizontal,
                      child: Row(
                        children: [
                          for (var i = 0; i < bottomWidgets.length; i++) ...[
                            if (i > 0) const SizedBox(width: 8),
                            bottomWidgets[i],
                          ],
                        ],
                      ),
                    ),
                  ),
                  const SizedBox(width: 6),
                  IconButton(
                    tooltip: 'Untere Leiste konfigurieren',
                    visualDensity: VisualDensity.compact,
                    icon: const Icon(Icons.tune, size: 18),
                    onPressed: _openBottomBarConfig,
                  ),
                ],
              ),
            ),
          ],
        ),
      ),
    );
  }
}

class _TransportButton extends StatelessWidget {
  const _TransportButton({
    required this.height,
    required this.backgroundColor,
    required this.borderColor,
    this.borderWidth = 1.2,
    required this.foregroundColor,
    required this.icon,
    required this.label,
    required this.onTap,
  });

  final double height;
  final Color backgroundColor;
  final Color borderColor;
  final double borderWidth;
  final Color foregroundColor;
  final IconData icon;
  final String label;
  final VoidCallback? onTap;

  @override
  Widget build(BuildContext context) {
    return Material(
      color: Colors.transparent,
      child: InkWell(
        onTap: onTap,
        borderRadius: BorderRadius.circular(7),
        child: Container(
          height: height,
          padding: const EdgeInsets.symmetric(horizontal: 11),
          decoration: BoxDecoration(
            color: backgroundColor,
            borderRadius: BorderRadius.circular(7),
            border: Border.all(color: borderColor, width: borderWidth),
          ),
          child: Row(
            mainAxisSize: MainAxisSize.min,
            children: [
              Icon(icon, size: 17, color: foregroundColor),
              const SizedBox(width: 5),
              Text(
                label,
                style: TextStyle(
                  fontSize: 12,
                  fontWeight: FontWeight.w900,
                  letterSpacing: 0.4,
                  color: foregroundColor,
                ),
              ),
            ],
          ),
        ),
      ),
    );
  }
}
