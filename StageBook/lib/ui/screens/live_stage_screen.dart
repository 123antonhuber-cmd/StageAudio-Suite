import 'dart:async';
import 'dart:io';

import 'package:file_picker/file_picker.dart';
import 'package:flutter/foundation.dart';
import 'package:flutter/material.dart';
import 'package:uuid/uuid.dart';

import '../../data/stagebook_repository.dart';
import '../../models/stagebook_models.dart';
import '../../network/lan_setlist_sync.dart';
import '../../network/stage_lan_broadcast.dart';
import '../../network/stageplayer_client.dart';
import '../../services/cloud_sync_service.dart';
import '../../services/midi_input_service.dart';
import '../../services/midi_output_service.dart';
import '../../utils/setlist_timing.dart';
import '../dialogs/bandhelper_import_dialog.dart';
import '../dialogs/library_hub_dialog.dart';
import '../dialogs/setlist_editor_dialog.dart';
import '../dialogs/settings_dialog.dart';
import '../dialogs/song_editor_dialog.dart';
import '../dialogs/sync_log_dialog.dart';
import '../dialogs/trash_and_conflicts_dialog.dart';
import '../theme/stage_theme.dart';
import '../widgets/document_sheet_viewer.dart';
import '../widgets/drummer_reflow_viewer.dart';
import '../widgets/ipad_preview_frame.dart';
import '../widgets/setlist_sidebar.dart';

const Map<String, String> _bottomFieldLabels = {
  'clock': 'Uhrzeit',
  'setRemaining': 'Restlaufzeit Set',
  'setlistRemaining': 'Restlaufzeit Setliste',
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
  late final LanSetlistSyncService _lanSetlistSync;
  late final CloudSyncService _cloudSync;
  late final MidiInputService _midiInput;
  late final MidiOutputService _midiOutput;
  Timer? _clockTimer;
  DateTime _now = DateTime.now();

  final ValueNotifier<PageTurnEvent> _pageTurnSignal =
      ValueNotifier<PageTurnEvent>((delta: 0, seq: 0));
  int _pageTurnSeq = 0;
  bool _sidebarVisible = true;
  bool _checkedInitialPhoneLayout = false;
  late double _sidebarWidth;
  bool _lastStagePlayerPlaying = false;
  String _appliedMidiSidebarSig = '';
  String? _selectedSongId;
  String? _selectedEntryId;
  late String _activeSetlistId;
  List<String> _midiInPorts = const <String>[];
  List<String> _midiOutPorts = const <String>[];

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
    _lan.onLanSetlistOffer = _handleIncomingLanSetlistOffer;
    _lan.onDemotedToSlave = () {
      if (repo.db.settings.startAsMaster) {
        repo.db.settings.startAsMaster = false;
        repo.save();
      }
    };
    _lanSetlistSync = LanSetlistSyncService();
    _cloudSync = CloudSyncService(repository: repo);
    if (widget.enableNetworking) {
      _cloudSync.initialize().then((_) {
        final cfg = repo.db.settings.cloudSync;
        if (mounted &&
            cfg.enabled &&
            cfg.autoSyncOnStart &&
            _cloudSync.isSignedIn) {
          _cloudSync.syncNow();
        }
      });
    }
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

    final activeUserMidiCfg = s.midiSidebarToggleForUser(repo.activeUser.id);
    final activePageNextCfg = s.midiPageNextForUser(repo.activeUser.id);
    final activePagePrevCfg = s.midiPagePrevForUser(repo.activeUser.id);
    _midiInput = MidiInputService(
      initialConfig: activeUserMidiCfg,
      initialPageNextConfig: activePageNextCfg,
      initialPagePrevConfig: activePagePrevCfg,
    );
    _appliedMidiSidebarSig = _midiSidebarSignature(
      repo.activeUser.id,
      activeUserMidiCfg,
      activePageNextCfg,
      activePagePrevCfg,
    );
    _midiOutput = MidiOutputService();
    _midiInput.onSidebarToggleTriggered = () {
      if (mounted) {
        setState(() => _sidebarVisible = !_sidebarVisible);
      }
    };
    _midiInput.onPageNextTriggered = () => _triggerPageTurn(1);
    _midiInput.onPagePrevTriggered = () => _triggerPageTurn(-1);
    _midiInput.onPortsChanged = () {
      _refreshMidiPorts();
    };
    if (widget.enableNetworking) {
      if (activeUserMidiCfg.enabled ||
          activePageNextCfg.enabled ||
          activePagePrevCfg.enabled) {
        _midiInput.updateTriggers(
          sidebar: activeUserMidiCfg,
          pageNext: activePageNextCfg,
          pagePrev: activePagePrevCfg,
          allowListen: true,
        );
      }
      _refreshMidiPorts();
    }

    repo.addListener(_onRepoChanged);
    _stagePlayer.addListener(_onStagePlayerStateChanged);
    _lan.addListener(_onLiveStateChanged);
    _cloudSync.addListener(_onLiveStateChanged);

    _autoSelectFirstSong();
  }

  void _triggerPageTurn(int delta) {
    if (!mounted) return;
    _pageTurnSeq += 1;
    _pageTurnSignal.value = (delta: delta, seq: _pageTurnSeq);
  }

  String _midiSidebarSignature(
    String userId,
    MidiSidebarTriggerConfig cfg,
    MidiSidebarTriggerConfig nextCfg,
    MidiSidebarTriggerConfig prevCfg,
  ) {
    return '$userId|${cfg.enabled}|${cfg.portName}|${cfg.triggerType.name}|'
        '${cfg.channel}|${cfg.number}|${cfg.minValue}|'
        'N:${nextCfg.enabled}|${nextCfg.portName}|${nextCfg.triggerType.name}|'
        '${nextCfg.channel}|${nextCfg.number}|${nextCfg.minValue}|'
        'P:${prevCfg.enabled}|${prevCfg.portName}|${prevCfg.triggerType.name}|'
        '${prevCfg.channel}|${prevCfg.number}|${prevCfg.minValue}';
  }

  void _syncActiveUserMidiSidebarConfig() {
    final repo = widget.repository;
    final userId = repo.activeUser.id;
    final cfg = repo.db.settings.midiSidebarToggleForUser(userId);
    final nextCfg = repo.db.settings.midiPageNextForUser(userId);
    final prevCfg = repo.db.settings.midiPagePrevForUser(userId);
    final sig = _midiSidebarSignature(userId, cfg, nextCfg, prevCfg);
    if (sig != _appliedMidiSidebarSig) {
      _appliedMidiSidebarSig = sig;
      _midiInput.updateTriggers(
        sidebar: cfg,
        pageNext: nextCfg,
        pagePrev: prevCfg,
        allowListen: widget.enableNetworking,
      );
    }
  }

  void _onRepoChanged() {
    if (!mounted) return;
    _syncActiveUserMidiSidebarConfig();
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
    final autoToggle = widget.repository.db.settings
        .autoSidebarOnStagePlayerPlayForUser(widget.repository.activeUser.id);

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
    final all = repo.liveActiveSongs;
    if (all.isNotEmpty) {
      _selectedSongId = all.first.id;
      _selectedEntryId = 'all_${all.first.id}';
    } else if (repo.activeSongs.isNotEmpty) {
      _selectedSongId = repo.activeSongs.first.id;
      _selectedEntryId = 'all_${repo.activeSongs.first.id}';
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
    if (widget.enableNetworking && repo.db.settings.sendMidiOnSongSelect) {
      _midiOutput.sendPresetsForSong(song, repo.activeUser.id, repo.db);
    }
  }

  Future<void> _handleIncomingLanSetlistOffer(
    LanSetlistOfferEvent event,
  ) async {
    if (!widget.enableNetworking) return;
    if (_lan.isMaster) return;
    try {
      final report = await _lanSetlistSync.fetchAndMergeOffer(
        repository: widget.repository,
        host: event.senderAddress,
        port: event.httpPort,
        token: event.token,
      );
      await _cloudSync.recordLanSyncEvent(
        summary:
            'Setlist "${report.setlistName}" per WLAN empfangen '
            '(${report.mergeResult.songsInserted + report.mergeResult.songsUpdated} Songs aktualisiert'
            '${report.downloadedAssets > 0 ? ', ${report.downloadedAssets} Datei(en) geladen' : ''})',
        details: [
          ...report.mergeResult.changeDetails,
          if (report.downloadedAssets > 0)
            '${report.downloadedAssets} Datei(en) über WLAN heruntergeladen',
          if (report.failedAssets > 0)
            'Warnung: ${report.failedAssets} Datei(en) fehlgeschlagen',
        ],
        downloadedAssets: report.downloadedAssets,
      );
      if (!mounted) return;
      ScaffoldMessenger.of(context).showSnackBar(
        SnackBar(
          content: Text(
            'Setlist "${report.setlistName}" per WLAN empfangen '
            '(${report.mergeResult.songsInserted + report.mergeResult.songsUpdated} Songs aktualisiert'
            '${report.downloadedAssets > 0 ? ', ${report.downloadedAssets} Datei(en) geladen' : ''}).',
          ),
        ),
      );
    } catch (e) {
      await _cloudSync.recordLanSyncEvent(
        summary: 'WLAN-Setlist-Empfang fehlgeschlagen: $e',
        details: ['Fehler von ${event.senderAddress}:${event.httpPort}: $e'],
        success: false,
      );
      if (!mounted) return;
      ScaffoldMessenger.of(context).showSnackBar(
        SnackBar(
          content: Text('WLAN-Setlist-Empfang fehlgeschlagen: $e'),
        ),
      );
    }
  }

  Future<void> _pushActiveSetlistOverLan(Setlist setlist) async {
    try {
      final push = await _lanSetlistSync.startHostingSetlist(
        repository: widget.repository,
        setlist: setlist,
      );
      await _lan.broadcastLanSetlistOffer(
        offerId: push.offerId,
        httpPort: push.httpPort,
        token: push.token,
        setlistId: push.setlistId,
        setlistName: push.setlistName,
      );
      await _cloudSync.recordLanSyncEvent(
        summary:
            'Setlist "${push.setlistName}" im WLAN bereitgestellt '
            '(${push.songCount} Songs, ${push.documentCount} Dokumente)',
        details: [
          'Setlist gesendet: "${push.setlistName}" (${push.songCount} Songs)',
          'Dokumente angeboten: ${push.documentCount} (90 s gültig)',
        ],
      );
      if (!mounted) return;
      ScaffoldMessenger.of(context).showSnackBar(
        SnackBar(
          content: Text(
            'Setlist "${push.setlistName}" (${push.songCount} Songs, '
            '${push.documentCount} Dokumente) wird 90 s im WLAN bereitgestellt.',
          ),
        ),
      );
    } catch (e) {
      await _cloudSync.recordLanSyncEvent(
        summary: 'WLAN-Setlist-Versand fehlgeschlagen: $e',
        details: ['Fehler: $e'],
        success: false,
      );
      if (!mounted) return;
      ScaffoldMessenger.of(context).showSnackBar(
        SnackBar(content: Text('WLAN-Setlist-Versand fehlgeschlagen: $e')),
      );
    }
  }

  void _openSyncLog() {
    showDialog<void>(
      context: context,
      builder: (_) => SyncLogDialog(cloudSyncService: _cloudSync),
    );
  }

  Future<void> _openTrashAndConflicts() async {
    await showDialog<void>(
      context: context,
      builder: (_) => TrashAndConflictsDialog(
        repository: widget.repository,
        initialTab: widget.repository.unresolvedConflicts.isNotEmpty ? 1 : 0,
      ),
    );
  }

  @override
  void didChangeDependencies() {
    super.didChangeDependencies();
    if (!_checkedInitialPhoneLayout) {
      _checkedInitialPhoneLayout = true;
      if (MediaQuery.sizeOf(context).width < 650) {
        _sidebarVisible = false;
      }
    }
  }

  Future<void> _selectSong(Song song, String entryId) async {
    final isPhone = mounted && MediaQuery.sizeOf(context).width < 650;
    setState(() {
      _selectedSongId = song.id;
      _selectedEntryId = entryId;
      if (isPhone) {
        _sidebarVisible = false;
      }
    });

    final repo = widget.repository;
    if (widget.enableNetworking && repo.db.settings.sendMidiOnSongSelect) {
      _midiOutput.sendPresetsForSong(song, repo.activeUser.id, repo.db);
    }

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

  Future<void> _openSettingsDialog({int initialTab = 0}) async {
    final repo = widget.repository;
    final activeUser = repo.activeUser;
    final currentSong = repo.getSongById(_selectedSongId);
    final currentUss = currentSong != null
        ? repo.getUserSongSettings(activeUser.id, currentSong.id)
        : null;
    await showDialog<void>(
      context: context,
      builder: (ctx) => SettingsDialog(
        repository: repo,
        initialSettings: repo.db.settings,
        stagePlayerClient: _stagePlayer,
        midiInputService: _midiInput,
        midiOutputService: _midiOutput,
        cloudSyncService: _cloudSync,
        initialTab: initialTab,
        onOpenBandHelperImport: _openImportDialog,
        currentSongViewMode:
            currentUss?.viewModeOverride ?? activeUser.preferredViewMode,
        onChangeCurrentSongViewMode: (mode) {
          if (currentUss != null) {
            currentUss.viewModeOverride = mode;
            repo.upsertUserSongSettings(currentUss);
          }
        },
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
          final activeCfg = updated
              .midiSidebarToggleForUser(widget.repository.activeUser.id);
          final nextCfg = updated
              .midiPageNextForUser(widget.repository.activeUser.id);
          final prevCfg = updated
              .midiPagePrevForUser(widget.repository.activeUser.id);
          _appliedMidiSidebarSig = _midiSidebarSignature(
            widget.repository.activeUser.id,
            activeCfg,
            nextCfg,
            prevCfg,
          );
          _midiInput.updateTriggers(
            sidebar: activeCfg,
            pageNext: nextCfg,
            pagePrev: prevCfg,
            allowListen: widget.enableNetworking,
          );
        },
      ),
    );
  }

  Future<void> _resendCurrentSongMidi() async {
    final repo = widget.repository;
    final song = repo.getSongById(_selectedSongId);
    if (song == null) return;
    final report = await _midiOutput.sendPresetsForSong(
      song,
      repo.activeUser.id,
      repo.db,
    );
    if (!mounted) return;
    ScaffoldMessenger.of(context).showSnackBar(
      SnackBar(
        content: Text(report.toUserMessage()),
        duration: const Duration(seconds: 2),
      ),
    );
  }

  Future<void> _refreshMidiPorts() async {
    final inPorts = await _midiInput.refreshInputPorts();
    final outPorts = await _midiOutput.listOutputPorts();
    if (!mounted) return;
    setState(() {
      _midiInPorts = inPorts;
      _midiOutPorts = outPorts;
    });
  }

  bool _isDevicePortAvailable(MidiDevice d) {
    if (d.isOsc) return true;
    if (_midiOutPorts.isEmpty) return false;
    final hint = d.portHint.trim().toLowerCase();
    if (hint.isEmpty || hint == '*all*') return true;
    return _midiOutPorts.any((p) => p.toLowerCase().contains(hint));
  }

  Future<void> _openMidiOscQuickStatusDialog() async {
    await _refreshMidiPorts();
    if (!mounted) return;
    final repo = widget.repository;
    await showDialog<void>(
      context: context,
      builder: (ctx) => StatefulBuilder(
        builder: (ctx, setDlgState) {
          final devices = repo.db.midiDevices.values.toList()
            ..sort((a, b) => a.name.toLowerCase().compareTo(b.name.toLowerCase()));
          return AlertDialog(
            title: Row(
              children: [
                Icon(Icons.cable, color: StageColors.cyan),
                const SizedBox(width: 8),
                const Expanded(
                  child: Text(
                    'MIDI / OSC Status & Geräte',
                    overflow: TextOverflow.ellipsis,
                  ),
                ),
                IconButton(
                  tooltip: 'Ports aktualisieren',
                  icon: const Icon(Icons.refresh, size: 20),
                  onPressed: () async {
                    await _refreshMidiPorts();
                    if (ctx.mounted) setDlgState(() {});
                  },
                ),
              ],
            ),
            content: SizedBox(
              width: (MediaQuery.sizeOf(ctx).width * 0.88).clamp(320.0, 560.0),
              child: SingleChildScrollView(
                child: Column(
                  mainAxisSize: MainAxisSize.min,
                  crossAxisAlignment: CrossAxisAlignment.stretch,
                  children: [
                    Container(
                      padding: const EdgeInsets.all(10),
                      decoration: BoxDecoration(
                        color: StageColors.bgMain,
                        borderRadius: BorderRadius.circular(8),
                        border: Border.all(color: StageColors.border),
                      ),
                      child: Column(
                        crossAxisAlignment: CrossAxisAlignment.start,
                        children: [
                          Text(
                            'Aktive MIDI-Ausgangsports (${_midiOutPorts.length})',
                            style: TextStyle(
                              fontSize: 12,
                              fontWeight: FontWeight.w700,
                              color: StageColors.cyan,
                            ),
                          ),
                          const SizedBox(height: 6),
                          if (_midiOutPorts.isEmpty)
                            Text(
                              'Keine MIDI-Ausgangsports erkannt',
                              style: TextStyle(
                                fontSize: 12,
                                color: StageColors.textMuted,
                              ),
                            )
                          else
                            Wrap(
                              spacing: 6,
                              runSpacing: 4,
                              children: _midiOutPorts
                                  .map((p) => Chip(
                                        visualDensity: VisualDensity.compact,
                                        avatar: Icon(
                                          Icons.check_circle,
                                          size: 14,
                                          color: StageColors.green,
                                        ),
                                        label: Text(
                                          p,
                                          style: const TextStyle(fontSize: 11.5),
                                        ),
                                      ))
                                  .toList(),
                            ),
                          const SizedBox(height: 10),
                          Text(
                            'Aktive MIDI-Eingangsports (${_midiInPorts.length})',
                            style: TextStyle(
                              fontSize: 12,
                              fontWeight: FontWeight.w700,
                              color: StageColors.cyan,
                            ),
                          ),
                          const SizedBox(height: 6),
                          if (_midiInPorts.isEmpty)
                            Text(
                              'Keine MIDI-Eingangsports erkannt',
                              style: TextStyle(
                                fontSize: 12,
                                color: StageColors.textMuted,
                              ),
                            )
                          else
                            Wrap(
                              spacing: 6,
                              runSpacing: 4,
                              children: _midiInPorts
                                  .map((p) => Chip(
                                        visualDensity: VisualDensity.compact,
                                        avatar: Icon(
                                          Icons.input,
                                          size: 14,
                                          color: StageColors.green,
                                        ),
                                        label: Text(
                                          p,
                                          style: const TextStyle(fontSize: 11.5),
                                        ),
                                      ))
                                  .toList(),
                            ),
                        ],
                      ),
                    ),
                    const SizedBox(height: 12),
                    Text(
                      'Konfigurierte Geräte (${devices.length})',
                      style: const TextStyle(
                        fontSize: 13,
                        fontWeight: FontWeight.w700,
                      ),
                    ),
                    const SizedBox(height: 6),
                    if (devices.isEmpty)
                      Text(
                        'Noch keine MIDI-/OSC-Geräte angelegt.',
                        style: TextStyle(
                          fontSize: 12,
                          color: StageColors.textMuted,
                        ),
                      )
                    else
                      ...devices.map((d) {
                        final portOk = _isDevicePortAvailable(d);
                        final statusLabel = d.isOsc
                            ? 'OSC ${d.host.isNotEmpty ? d.host : 'LAN'}:${d.port}'
                            : (portOk
                                ? (d.portHint.trim().isEmpty
                                    ? 'Alle Ports aktiv'
                                    : 'Port aktiv')
                                : 'Kein Port');
                        final statusColor = !d.active
                            ? StageColors.textMuted
                            : (portOk ? StageColors.green : StageColors.amber);
                        return Container(
                          margin: const EdgeInsets.only(bottom: 6),
                          padding: const EdgeInsets.symmetric(
                            horizontal: 10,
                            vertical: 6,
                          ),
                          decoration: BoxDecoration(
                            color: StageColors.bgMain,
                            borderRadius: BorderRadius.circular(8),
                            border: Border.all(
                              color: d.active
                                  ? StageColors.border
                                  : StageColors.border.withValues(alpha: 0.5),
                            ),
                          ),
                          child: Row(
                            children: [
                              Icon(
                                d.isOsc ? Icons.wifi_tethering : Icons.cable,
                                size: 17,
                                color: d.active
                                    ? (d.isOsc
                                        ? StageColors.green
                                        : StageColors.purple)
                                    : StageColors.textMuted,
                              ),
                              const SizedBox(width: 8),
                              Expanded(
                                child: Column(
                                  crossAxisAlignment: CrossAxisAlignment.start,
                                  children: [
                                    Row(
                                      children: [
                                        Flexible(
                                          child: Text(
                                            d.name,
                                            overflow: TextOverflow.ellipsis,
                                            style: TextStyle(
                                              fontSize: 13,
                                              fontWeight: FontWeight.w700,
                                              color: d.active
                                                  ? StageColors.textPrimary
                                                  : StageColors.textMuted,
                                            ),
                                          ),
                                        ),
                                        const SizedBox(width: 6),
                                        Container(
                                          padding: const EdgeInsets.symmetric(
                                            horizontal: 5,
                                            vertical: 1,
                                          ),
                                          decoration: BoxDecoration(
                                            color: (d.active
                                                    ? StageColors.green
                                                    : StageColors.textMuted)
                                                .withValues(alpha: 0.16),
                                            borderRadius:
                                                BorderRadius.circular(6),
                                          ),
                                          child: Text(
                                            d.active ? 'AKTIV' : 'PASSIV',
                                            style: TextStyle(
                                              fontSize: 9.5,
                                              fontWeight: FontWeight.w800,
                                              color: d.active
                                                  ? StageColors.green
                                                  : StageColors.textMuted,
                                            ),
                                          ),
                                        ),
                                      ],
                                    ),
                                    Text(
                                      statusLabel,
                                      style: TextStyle(
                                        fontSize: 11,
                                        color: statusColor,
                                      ),
                                    ),
                                  ],
                                ),
                              ),
                              Switch(
                                value: d.active,
                                onChanged: (val) async {
                                  d.active = val;
                                  await repo.upsertMidiDevice(d);
                                  if (ctx.mounted) setDlgState(() {});
                                },
                              ),
                            ],
                          ),
                        );
                      }),
                  ],
                ),
              ),
            ),
            actions: [
              if (repo.getSongById(_selectedSongId) != null)
                FilledButton.tonalIcon(
                  onPressed: _resendCurrentSongMidi,
                  icon: const Icon(Icons.refresh, size: 16),
                  label: const Text('MIDI jetzt senden'),
                ),
              OutlinedButton.icon(
                onPressed: () async {
                  final msg = await _midiOutput.openBluetoothMidiPicker();
                  await _refreshMidiPorts();
                  if (ctx.mounted) setDlgState(() {});
                  if (mounted) {
                    ScaffoldMessenger.of(context).showSnackBar(
                      SnackBar(content: Text(msg)),
                    );
                  }
                },
                icon: const Icon(Icons.bluetooth_audio, size: 16),
                label: const Text('Bluetooth-MIDI (CME WIDI)'),
              ),
              FilledButton(
                onPressed: () => Navigator.pop(ctx),
                child: const Text('Schließen'),
              ),
            ],
          );
        },
      ),
    );
  }

  Future<void> _openLibraryHub({int initialTab = 0}) async {
    await showDialog<void>(
      context: context,
      builder: (ctx) => LibraryHubDialog(
        repository: widget.repository,
        activeSetlistId: _activeSetlistId,
        activeSongId: _selectedSongId,
        defaultSongDurationSec:
            widget.repository.db.settings.defaultSongDurationSec,
        midiOutputService: _midiOutput,
        midiInputService: _midiInput,
        initialTab: initialTab,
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
          title: Row(
            children: [
              Icon(Icons.tune, color: StageColors.cyan),
              const SizedBox(width: 8),
              const Text('Untere Leiste konfigurieren'),
            ],
          ),
          content: SizedBox(
            width: 440,
            child: Column(
              mainAxisSize: MainAxisSize.min,
              children: [
                ListTile(
                  dense: true,
                  leading: const Checkbox(
                    value: true,
                    onChanged: null,
                  ),
                  title: const Text('Aktiver Benutzer (immer sichtbar)'),
                  trailing: Icon(
                    Icons.lock_outline,
                    size: 16,
                    color: StageColors.textMuted,
                  ),
                ),
                const Divider(height: 1),
                ...orderedItems.asMap().entries.map((entry) {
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
                }),
              ],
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

  Future<void> _openSongEditor(Song? song, {int initialTab = 0}) async {
    final repo = widget.repository;
    final activeUser = repo.activeUser;
    final uss =
        song != null ? repo.getUserSongSettings(activeUser.id, song.id) : null;
    await showDialog<void>(
      context: context,
      builder: (ctx) => SongEditorDialog(
        repository: repo,
        stagePlayerClient: _stagePlayer,
        midiOutputService: _midiOutput,
        existingSong: song,
        activeUser: activeUser,
        userSongSettings: uss,
        initialTab: initialTab,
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
      ),
    );
  }

  Future<void> _openSetlistEditor(Setlist? setlist) async {
    final repo = widget.repository;
    await showDialog<void>(
      context: context,
      builder: (ctx) => SetlistEditorDialog(
        existingSetlist: setlist,
        allSongs: repo.liveActiveSongs,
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
            style: TextStyle(fontSize: 11, color: StageColors.textMuted),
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
    _cloudSync.removeListener(_onLiveStateChanged);
    _stagePlayer.dispose();
    _lanSetlistSync.dispose();
    _cloudSync.dispose();
    _lan.dispose();
    _midiInput.dispose();
    _pageTurnSignal.dispose();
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
      } else if (field == 'autoscroll' && userSettings != null) {
        final modeLabel = switch (userSettings.autoscrollMode) {
          AutoscrollMode.off => 'AutoScroll: Aus',
          AutoscrollMode.stagePlayerSync => 'AutoScroll: SP-Sync',
          AutoscrollMode.timer => 'AutoScroll: Timer',
        };
        bottomWidgets.add(PopupMenuButton<AutoscrollMode>(
          tooltip: 'AutoScroll-Modus wählen',
          color: StageColors.bgElevated,
          initialValue: userSettings.autoscrollMode,
          onSelected: (mode) {
            userSettings.autoscrollMode = mode;
            repo.upsertUserSongSettings(userSettings);
          },
          itemBuilder: (_) => const [
            PopupMenuItem(
              value: AutoscrollMode.off,
              child: Text('AutoScroll: Aus'),
            ),
            PopupMenuItem(
              value: AutoscrollMode.stagePlayerSync,
              child: Text('AutoScroll: SP-Sync'),
            ),
            PopupMenuItem(
              value: AutoscrollMode.timer,
              child: Text('AutoScroll: Timer'),
            ),
          ],
          child: Container(
            padding: const EdgeInsets.symmetric(horizontal: 9, vertical: 6),
            decoration: BoxDecoration(
              color: StageColors.bgElevated,
              borderRadius: BorderRadius.circular(8),
              border: Border.all(color: StageColors.border),
            ),
            child: Row(
              mainAxisSize: MainAxisSize.min,
              children: [
                Text(
                  modeLabel,
                  style: TextStyle(
                    fontSize: 12,
                    color: StageColors.textPrimary,
                    fontWeight: FontWeight.w600,
                  ),
                ),
                const SizedBox(width: 2),
                Icon(
                  Icons.arrow_drop_down,
                  size: 16,
                  color: StageColors.textMuted,
                ),
              ],
            ),
          ),
        ));
      }
    }

    final screenW = MediaQuery.sizeOf(context).width;
    final isPhone = screenW < 650;
    final isMobilePlatform =
        !kIsWeb && (Platform.isIOS || Platform.isAndroid);
    final showDesktopPreviewMenu =
        !isMobilePlatform && widget.onChangePreviewMode != null;

    final sidebarWidget = SetlistSidebar(
      width: isPhone ? (screenW * 0.82).clamp(240.0, 320.0) : _sidebarWidth,
      setlists: repo.activeSetlists,
      activeSetlistId: _activeSetlistId,
      allSongs: repo.liveActiveSongs,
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
      onOpenSetlistCatalog: () => _openLibraryHub(initialTab: 1),
    );

    final viewerWidget = currentSong == null || userSettings == null
        ? Center(
            child: Padding(
              padding: const EdgeInsets.all(24),
              child: Column(
                mainAxisSize: MainAxisSize.min,
                children: [
                  Icon(
                    Icons.library_music_outlined,
                    size: 64,
                    color: StageColors.textMuted,
                  ),
                  const SizedBox(height: 14),
                  const Text(
                    'Willkommen bei StageBook',
                    textAlign: TextAlign.center,
                    style: TextStyle(
                      fontSize: 22,
                      fontWeight: FontWeight.w700,
                    ),
                  ),
                  const SizedBox(height: 8),
                  Text(
                    'Importiere dein BandHelper-Backup oder lege einen neuen Song an.',
                    textAlign: TextAlign.center,
                    style: TextStyle(color: StageColors.textMuted),
                  ),
                  const SizedBox(height: 18),
                  FilledButton.icon(
                    onPressed: _openImportDialog,
                    icon: const Icon(Icons.folder_open),
                    label: const Text('BandHelper-Backup importieren'),
                  ),
                ],
              ),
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
                personalNotesFontSizePt:
                    repo.db.settings.personalNotesFontSizePt,
                personalNotesColorScheme:
                    repo.db.settings.personalNotesColorScheme,
                emptyBackgroundMode: repo.db.settings.emptySheetBackground,
                pageTurnSignal: _pageTurnSignal,
                onSaveSettings: (updated) {
                  repo.upsertUserSongSettings(updated);
                },
              )
            : DocumentSheetViewer(
                song: currentSong,
                user: activeUser,
                userDocuments: userDocuments,
                otherBandDocumentCount: otherBandDocCount,
                selectedDocumentId: userSettings.selectedDocumentId,
                personalNotes: userSettings.personalNotes,
                personalNotesFontSizePt:
                    repo.db.settings.personalNotesFontSizePt,
                personalNotesColorScheme:
                    repo.db.settings.personalNotesColorScheme,
                emptyBackgroundMode: repo.db.settings.emptySheetBackground,
                userSongSettings: userSettings,
                onSaveUserSongSettings: (updated) {
                  repo.upsertUserSongSettings(updated);
                },
                stagePlayerPlaying: spStatus.connected && spStatus.playing,
                stagePlayerPosSec: spStatus.positionSec,
                pageTurnSignal: _pageTurnSignal,
                resolveFile: repo.resolveAssetFile,
                onSelectDocument: (docId) {
                  userSettings.selectedDocumentId = docId;
                  repo.upsertUserSongSettings(userSettings);
                },
                onAttachDocument: () =>
                    _attachDocumentToCurrentSong(currentSong),
                onOpenAssignment: () =>
                    _openSongEditor(currentSong, initialTab: 1),
                onEditPersonalNotes: () => _editPersonalNotesDialog(
                  currentSong,
                  userSettings,
                ),
                onSwitchToReflow: () {
                  userSettings.viewModeOverride = ViewMode.reflowText;
                  repo.upsertUserSongSettings(userSettings);
                },
              );

    return Scaffold(
      body: SafeArea(
        child: Column(
          children: [
            // === CLEAN SINGLE-ROW TOP BAR (Responsive for iPhone, iPad, iPad Pro & macOS) ===
            Container(
              height: isPhone ? 50 : 58,
              padding: const EdgeInsets.symmetric(horizontal: 6),
              decoration: BoxDecoration(
                color: StageColors.bgSurface,
                border: Border(bottom: BorderSide(color: StageColors.border)),
              ),
              child: Row(
                children: [
                  // Touch-friendly Setlist Toggle button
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
                          width: isPhone ? 36 : 44,
                          height: isPhone ? 34 : 38,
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
                            size: isPhone ? 20 : 24,
                            color: StageColors.cyan,
                          ),
                        ),
                      ),
                    ),
                  ),
                  SizedBox(width: isPhone ? 6 : 10),

                  // Inline Active Song indicator: Artist under Title, keeping large font sizes
                  Expanded(
                    child: currentSong != null
                        ? Row(
                            children: [
                              Container(
                                width: isPhone ? 8 : 10,
                                height: isPhone ? 8 : 10,
                                decoration: BoxDecoration(
                                  color: singerAccent,
                                  shape: BoxShape.circle,
                                ),
                              ),
                              SizedBox(width: isPhone ? 6 : 9),
                              Expanded(
                                child: Column(
                                  mainAxisAlignment: MainAxisAlignment.center,
                                  crossAxisAlignment: CrossAxisAlignment.start,
                                  children: [
                                    Text(
                                      currentSong.title,
                                      maxLines: 1,
                                      overflow: TextOverflow.ellipsis,
                                      style: TextStyle(
                                        fontSize: isPhone ? 14.5 : 19,
                                        height: 1.08,
                                        fontWeight: FontWeight.w800,
                                        color: StageColors.textPrimary,
                                      ),
                                    ),
                                    if (currentSong.artist.trim().isNotEmpty)
                                      Text(
                                        currentSong.artist.trim(),
                                        maxLines: 1,
                                        overflow: TextOverflow.ellipsis,
                                        style: TextStyle(
                                          fontSize: isPhone ? 12 : 15.5,
                                          height: 1.08,
                                          fontWeight: FontWeight.w500,
                                          color: StageColors.textMuted,
                                        ),
                                      ),
                                  ],
                                ),
                              ),
                            ],
                          )
                        : Text(
                            'StageBook',
                            style: TextStyle(
                              fontSize: isPhone ? 15 : 19,
                              fontWeight: FontWeight.w800,
                            ),
                          ),
                  ),
                  SizedBox(width: isPhone ? 4 : 6),

                  // Toggleable & Persistent Master / Slave Pill
                  Builder(
                    builder: (_) {
                      final masterPeer = _lan.connectedMasterPeer;
                      final hasMaster = !_lan.isMaster && masterPeer != null;
                      final masterName = _lan.connectedMasterDisplayName;
                      final pillBorder = _lan.isMaster
                          ? StageColors.green
                          : (hasMaster ? StageColors.cyan : StageColors.border);
                      final pillBg = _lan.isMaster
                          ? StageColors.green.withValues(alpha: 0.22)
                          : (hasMaster
                              ? StageColors.cyan.withValues(alpha: 0.16)
                              : StageColors.bgElevated);
                      final label = _lan.isMaster
                          ? (_lan.peers.isNotEmpty
                              ? 'MASTER (${_lan.peers.length})'
                              : 'MASTER')
                          : (hasMaster ? 'SLAVE ← $masterName' : 'SLAVE');
                      final tooltip = _lan.isMaster
                          ? 'MASTER (${_lan.peers.length} Peers) — tippen um auf Slave umzuschalten'
                          : (hasMaster
                              ? 'Verbunden mit Master: ${masterPeer.userName}'
                                  '${masterPeer.deviceName.isNotEmpty ? ' (${masterPeer.deviceName})' : ''}'
                                  ' • ${masterPeer.address} — tippen um Master zu übernehmen'
                              : 'SLAVE (kein Master verbunden) — tippen um Master zu übernehmen');

                      return Tooltip(
                        message: tooltip,
                        child: InkWell(
                          onTap: _confirmToggleMaster,
                          borderRadius: BorderRadius.circular(6),
                          child: Container(
                            height: 32,
                            constraints: BoxConstraints(
                              maxWidth: isPhone ? 34 : 165,
                            ),
                            padding: EdgeInsets.symmetric(
                              horizontal: isPhone ? 7 : 9,
                            ),
                            decoration: BoxDecoration(
                              color: pillBg,
                              borderRadius: BorderRadius.circular(6),
                              border: Border.all(color: pillBorder),
                            ),
                            child: Row(
                              mainAxisSize: MainAxisSize.min,
                              children: [
                                if (hasMaster && !isPhone) ...[
                                  Container(
                                    width: 6,
                                    height: 6,
                                    decoration: BoxDecoration(
                                      color: StageColors.green,
                                      shape: BoxShape.circle,
                                    ),
                                  ),
                                  const SizedBox(width: 5),
                                ],
                                Icon(
                                  Icons.cell_tower,
                                  size: 15,
                                  color: (_lan.isMaster || hasMaster)
                                      ? StageColors.green
                                      : StageColors.textMuted,
                                ),
                                if (!isPhone) ...[
                                  const SizedBox(width: 4),
                                  Flexible(
                                    child: Text(
                                      label,
                                      maxLines: 1,
                                      overflow: TextOverflow.ellipsis,
                                      style: TextStyle(
                                        fontSize: 11,
                                        fontWeight: FontWeight.w800,
                                        color: _lan.isMaster
                                            ? StageColors.green
                                            : (hasMaster
                                                ? StageColors.cyan
                                                : StageColors.textPrimary),
                                      ),
                                    ),
                                  ),
                                ],
                              ],
                            ),
                          ),
                        ),
                      );
                    },
                  ),

                  if (!isPhone) ...[
                    const SizedBox(width: 6),
                    // Quick MIDI / OSC Status & Active/Passive Device Switch Pill
                    Tooltip(
                      message: _midiOutPorts.isNotEmpty
                          ? 'MIDI aktiv: ${_midiOutPorts.join(', ')} — tippen für Status & Aktiv/Passiv'
                          : 'Kein MIDI-Ausgangsport erkannt — tippen für Status & Geräte',
                      child: InkWell(
                        onTap: _openMidiOscQuickStatusDialog,
                        borderRadius: BorderRadius.circular(6),
                        child: Container(
                          height: 32,
                          padding: const EdgeInsets.symmetric(horizontal: 8),
                          decoration: BoxDecoration(
                            color: _midiOutPorts.isNotEmpty
                                ? StageColors.green.withValues(alpha: 0.14)
                                : StageColors.bgElevated,
                            borderRadius: BorderRadius.circular(6),
                            border: Border.all(
                              color: _midiOutPorts.isNotEmpty
                                  ? StageColors.green
                                  : StageColors.border,
                            ),
                          ),
                          child: Row(
                            mainAxisSize: MainAxisSize.min,
                            children: [
                              Icon(
                                Icons.cable,
                                size: 14,
                                color: _midiOutPorts.isNotEmpty
                                    ? StageColors.green
                                    : StageColors.textMuted,
                              ),
                              const SizedBox(width: 4),
                              Text(
                                _midiOutPorts.isNotEmpty
                                    ? 'MIDI (${_midiOutPorts.length})'
                                    : 'MIDI',
                                style: TextStyle(
                                  fontSize: 11,
                                  fontWeight: FontWeight.w800,
                                  color: _midiOutPorts.isNotEmpty
                                      ? StageColors.green
                                      : StageColors.textMuted,
                                ),
                              ),
                            ],
                          ),
                        ),
                      ),
                    ),
                    if (currentSong != null) ...[
                      const SizedBox(width: 4),
                      Tooltip(
                        message: 'MIDI-Befehle für aktuellen Song erneut senden',
                        child: InkWell(
                          onTap: _resendCurrentSongMidi,
                          borderRadius: BorderRadius.circular(6),
                          child: Container(
                            width: 30,
                            height: 32,
                            alignment: Alignment.center,
                            decoration: BoxDecoration(
                              color: StageColors.bgElevated,
                              borderRadius: BorderRadius.circular(6),
                              border: Border.all(color: StageColors.border),
                            ),
                            child: Icon(
                              Icons.refresh,
                              size: 16,
                              color: _midiOutPorts.isNotEmpty
                                  ? StageColors.cyan
                                  : StageColors.textMuted,
                            ),
                          ),
                        ),
                      ),
                    ],
                    const SizedBox(width: 6),

                    // Compact StagePlayer Pro Status Pill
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
                  ],

                  // Compact live Cloud-Sync progress pill
                  if (_cloudSync.isSyncing) ...[
                    SizedBox(width: isPhone ? 4 : 6),
                    Tooltip(
                      message: _cloudSync.progress?.phase ??
                          'Cloud-Sync läuft…',
                      child: InkWell(
                        onTap: () => _openSettingsDialog(initialTab: 4),
                        borderRadius: BorderRadius.circular(6),
                        child: Container(
                          height: 32,
                          padding: EdgeInsets.symmetric(
                            horizontal: isPhone ? 6 : 8,
                          ),
                          decoration: BoxDecoration(
                            color: StageColors.cyan.withValues(alpha: 0.16),
                            borderRadius: BorderRadius.circular(6),
                            border: Border.all(color: StageColors.cyan),
                          ),
                          child: Row(
                            mainAxisSize: MainAxisSize.min,
                            children: [
                              SizedBox(
                                width: 12,
                                height: 12,
                                child: CircularProgressIndicator(
                                  strokeWidth: 2,
                                  color: StageColors.cyan,
                                ),
                              ),
                              const SizedBox(width: 5),
                              Text(
                                () {
                                  final frac = _cloudSync.progress?.fraction;
                                  final pct = frac != null
                                      ? '${(frac.clamp(0.0, 1.0) * 100).round()}%'
                                      : '…';
                                  return isPhone ? pct : 'Sync $pct';
                                }(),
                                style: TextStyle(
                                  fontSize: 11,
                                  fontWeight: FontWeight.w800,
                                  color: StageColors.cyan,
                                  fontFeatures: const [
                                    FontFeature.tabularFigures(),
                                  ],
                                ),
                              ),
                            ],
                          ),
                        ),
                      ),
                    ),
                  ],

                  // Start/Stop button (when Master)
                  if (_lan.isMaster) ...[
                    SizedBox(width: isPhone ? 4 : 6),
                    if (isPhone)
                      Tooltip(
                        message: spStatus.playing ? 'STOP' : 'START',
                        child: InkWell(
                          onTap: () => _stagePlayer.sendStartStop(),
                          borderRadius: BorderRadius.circular(7),
                          child: Container(
                            width: 32,
                            height: 32,
                            alignment: Alignment.center,
                            decoration: BoxDecoration(
                              color: spStatus.playing
                                  ? StageColors.green
                                  : StageColors.bgElevated,
                              borderRadius: BorderRadius.circular(7),
                              border: Border.all(
                                color: spStatus.playing && spStatus.stopArmSec > 0
                                    ? StageColors.amber
                                    : StageColors.green,
                                width: 1.2,
                              ),
                            ),
                            child: Icon(
                              spStatus.playing
                                  ? Icons.stop_rounded
                                  : Icons.play_arrow_rounded,
                              size: 18,
                              color: spStatus.playing
                                  ? const Color(0xFF06131A)
                                  : StageColors.green,
                            ),
                          ),
                        ),
                      )
                    else
                      _TransportButton(
                        height: 34,
                        backgroundColor:
                            spStatus.playing && spStatus.stopArmSec > 0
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

                  SizedBox(width: isPhone ? 4 : 6),

                  // Unified Katalog & Setup dropdown menu
                  PopupMenuButton<String>(
                    tooltip: 'Katalog & Setup',
                    color: StageColors.bgElevated,
                    constraints: BoxConstraints(
                      minWidth: isPhone ? 34 : 38,
                      minHeight: 36,
                    ),
                    padding: EdgeInsets.zero,
                    onSelected: (value) {
                      switch (value) {
                        case 'hub_songs':
                          _openLibraryHub(initialTab: 0);
                        case 'hub_setlists':
                          _openLibraryHub(initialTab: 1);
                        case 'hub_docs':
                          _openLibraryHub(initialTab: 2);
                        case 'hub_midi':
                          _openLibraryHub(initialTab: 3);
                        case 'setup':
                          _openSettingsDialog();
                        case 'backup':
                          _openSettingsDialog(initialTab: 4);
                        case 'sync_log':
                          _openSyncLog();
                        case 'trash_conflicts':
                          _openTrashAndConflicts();
                        case 'lan_push_setlist':
                          if (activeSetlist != null) {
                            _pushActiveSetlistOverLan(activeSetlist);
                          }
                        case 'preview_off':
                          widget.onChangePreviewMode?.call(IpadPreviewMode.off);
                        case 'preview_land':
                          widget.onChangePreviewMode
                              ?.call(IpadPreviewMode.landscape10);
                        case 'preview_port':
                          widget.onChangePreviewMode
                              ?.call(IpadPreviewMode.portrait10);
                      }
                    },
                    itemBuilder: (_) => [
                      PopupMenuItem(
                        value: 'hub_songs',
                        child: ListTile(
                          dense: true,
                          contentPadding: EdgeInsets.zero,
                          leading: Icon(
                            Icons.library_music,
                            color: StageColors.cyan,
                          ),
                          title: const Text('Katalog: Songs'),
                        ),
                      ),
                      PopupMenuItem(
                        value: 'hub_setlists',
                        child: ListTile(
                          dense: true,
                          contentPadding: EdgeInsets.zero,
                          leading: Icon(
                            Icons.queue_music,
                            color: StageColors.amber,
                          ),
                          title: const Text('Katalog: Setlists'),
                        ),
                      ),
                      PopupMenuItem(
                        value: 'hub_docs',
                        child: ListTile(
                          dense: true,
                          contentPadding: EdgeInsets.zero,
                          leading: Icon(
                            Icons.description_outlined,
                            color: StageColors.green,
                          ),
                          title: const Text('Katalog: Dokumente'),
                        ),
                      ),
                      PopupMenuItem(
                        value: 'hub_midi',
                        child: ListTile(
                          dense: true,
                          contentPadding: EdgeInsets.zero,
                          leading: Icon(Icons.piano, color: StageColors.purple),
                          title: const Text('Katalog: MIDI / OSC'),
                        ),
                      ),
                      const PopupMenuDivider(),
                      PopupMenuItem(
                        value: 'setup',
                        child: ListTile(
                          dense: true,
                          contentPadding: EdgeInsets.zero,
                          leading: const Icon(Icons.settings_outlined),
                          title: Text('Setup (${activeUser.displayName})'),
                        ),
                      ),
                      const PopupMenuItem(
                        value: 'backup',
                        child: ListTile(
                          dense: true,
                          contentPadding: EdgeInsets.zero,
                          leading: Icon(Icons.sync),
                          title: Text('Sync & Backup'),
                        ),
                      ),
                      PopupMenuItem(
                        value: 'sync_log',
                        child: ListTile(
                          dense: true,
                          contentPadding: EdgeInsets.zero,
                          leading: Icon(Icons.history, color: StageColors.cyan),
                          title: Text(
                            _cloudSync.history.isNotEmpty
                                ? 'Sync-Protokoll (${_cloudSync.history.length})'
                                : 'Sync-Protokoll',
                          ),
                        ),
                      ),
                      PopupMenuItem(
                        value: 'trash_conflicts',
                        child: ListTile(
                          dense: true,
                          contentPadding: EdgeInsets.zero,
                          leading: Icon(
                            Icons.restore_from_trash,
                            color: repo.unresolvedConflicts.isNotEmpty
                                ? StageColors.amber
                                : null,
                          ),
                          title: Text(
                            repo.unresolvedConflicts.isNotEmpty
                                ? 'Papierkorb & Konflikte (${repo.unresolvedConflicts.length})'
                                : 'Papierkorb & Konflikte',
                          ),
                        ),
                      ),
                      if (_lan.isMaster && activeSetlist != null)
                        PopupMenuItem(
                          value: 'lan_push_setlist',
                          child: ListTile(
                            dense: true,
                            contentPadding: EdgeInsets.zero,
                            leading: Icon(
                              Icons.wifi_tethering,
                              color: StageColors.green,
                            ),
                            title: const Text('Setlist an Slaves senden (WLAN)'),
                          ),
                        ),
                      if (showDesktopPreviewMenu) ...[
                        const PopupMenuDivider(),
                        PopupMenuItem(
                          value: 'preview_off',
                          child: ListTile(
                            dense: true,
                            contentPadding: EdgeInsets.zero,
                            leading: Icon(
                              widget.previewMode == IpadPreviewMode.off
                                  ? Icons.check
                                  : Icons.desktop_windows,
                              size: 18,
                            ),
                            title: const Text('Desktop / Vollbild'),
                          ),
                        ),
                        PopupMenuItem(
                          value: 'preview_land',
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
                          value: 'preview_port',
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
                    ],
                    child: Container(
                      height: 36,
                      padding: EdgeInsets.symmetric(
                        horizontal: isPhone ? 8 : 10,
                      ),
                      decoration: BoxDecoration(
                        color: StageColors.bgElevated,
                        borderRadius: BorderRadius.circular(8),
                        border: Border.all(color: StageColors.border),
                      ),
                      child: Row(
                        mainAxisSize: MainAxisSize.min,
                        children: [
                          Icon(
                            Icons.apps_rounded,
                            size: isPhone ? 19 : 20,
                            color: StageColors.cyan,
                          ),
                          if (!isPhone) ...[
                            const SizedBox(width: 5),
                            Text(
                              'Menü',
                              style: TextStyle(
                                fontSize: 12,
                                fontWeight: FontWeight.w700,
                                color: StageColors.textPrimary,
                              ),
                            ),
                          ],
                          const SizedBox(width: 2),
                          Icon(
                            Icons.arrow_drop_down,
                            size: 18,
                            color: StageColors.textMuted,
                          ),
                        ],
                      ),
                    ),
                  ),
                ],
              ),
            ),

            // === MAIN CONTENT AREA (Overlay drawer on iPhone, split view on tablet/desktop) ===
            Expanded(
              child: isPhone
                  ? Stack(
                      children: [
                        Positioned.fill(child: viewerWidget),
                        if (_sidebarVisible) ...[
                          Positioned.fill(
                            child: GestureDetector(
                              onTap: () =>
                                  setState(() => _sidebarVisible = false),
                              child: Container(
                                color: Colors.black.withValues(alpha: 0.55),
                              ),
                            ),
                          ),
                          Positioned(
                            top: 0,
                            bottom: 0,
                            left: 0,
                            child: Material(
                              elevation: 12,
                              color: StageColors.bgSurface,
                              child: sidebarWidget,
                            ),
                          ),
                        ],
                      ],
                    )
                  : Row(
                      children: [
                        if (_sidebarVisible) ...[
                          sidebarWidget,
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
                        Expanded(child: viewerWidget),
                      ],
                    ),
            ),

            // === CONFIGURABLE BOTTOM STATUS BAR ===
            Container(
              padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 6),
              decoration: BoxDecoration(
                color: StageColors.bgSurface,
                border: Border(top: BorderSide(color: StageColors.border)),
              ),
              child: Row(
                children: [
                  // Permanent, non-deselectable active user indicator
                  Tooltip(
                    message:
                        'Aktiver Benutzer: ${activeUser.displayName} (Wechsel in Setup)',
                    child: Container(
                      padding: const EdgeInsets.symmetric(
                        horizontal: 9,
                        vertical: 5,
                      ),
                      decoration: BoxDecoration(
                        color: StageColors.cyan.withValues(alpha: 0.14),
                        borderRadius: BorderRadius.circular(8),
                        border: Border.all(
                          color: StageColors.cyan.withValues(alpha: 0.55),
                        ),
                      ),
                      child: Row(
                        mainAxisSize: MainAxisSize.min,
                        children: [
                          Icon(
                            Icons.person,
                            size: 14,
                            color: StageColors.cyan,
                          ),
                          const SizedBox(width: 5),
                          Text(
                            activeUser.displayName,
                            style: TextStyle(
                              fontSize: 12.5,
                              fontWeight: FontWeight.w800,
                              color: StageColors.textPrimary,
                            ),
                          ),
                        ],
                      ),
                    ),
                  ),
                  const SizedBox(width: 8),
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
    required this.foregroundColor,
    required this.icon,
    required this.label,
    required this.onTap,
  });

  final double height;
  final Color backgroundColor;
  final Color borderColor;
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
            border: Border.all(color: borderColor, width: 1.2),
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
