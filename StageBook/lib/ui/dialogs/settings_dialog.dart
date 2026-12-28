import 'dart:io';

import 'package:file_picker/file_picker.dart';
import 'package:flutter/foundation.dart';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:path/path.dart' as p;
import 'package:uuid/uuid.dart';

import '../../data/stagebook_repository.dart';
import '../../models/stagebook_models.dart';
import '../../network/stageplayer_client.dart';
import '../../services/cloud_sync_service.dart';
import '../../services/local_backup_service.dart';
import '../../services/midi_input_service.dart';
import '../../services/midi_output_service.dart';
import '../../utils/pin_security.dart';
import '../../utils/sync_invite_code.dart';
import '../theme/stage_theme.dart';
import '../widgets/empty_sheet_background.dart';
import 'bandhelper_import_dialog.dart';
import 'sync_log_dialog.dart';
import 'trash_and_conflicts_dialog.dart';

enum _ParamCategory { users, singers, guitars, keys, genres }

enum _MidiLearnTarget { none, sidebar, pageNext, pagePrev }

class SettingsDialog extends StatefulWidget {
  const SettingsDialog({
    super.key,
    required this.repository,
    required this.initialSettings,
    required this.stagePlayerClient,
    required this.midiInputService,
    required this.midiOutputService,
    required this.onSave,
    this.cloudSyncService,
    this.onOpenBandHelperImport,
    this.currentSongViewMode,
    this.onChangeCurrentSongViewMode,
    this.initialTab = 0,
  });

  final StageBookRepository repository;
  final AppSettings initialSettings;
  final StagePlayerClient stagePlayerClient;
  final MidiInputService midiInputService;
  final MidiOutputService midiOutputService;
  final CloudSyncService? cloudSyncService;
  final Future<void> Function(AppSettings updated) onSave;
  final VoidCallback? onOpenBandHelperImport;
  final ViewMode? currentSongViewMode;
  final ValueChanged<ViewMode>? onChangeCurrentSongViewMode;
  final int initialTab;

  @override
  State<SettingsDialog> createState() => _SettingsDialogState();
}

class _SettingsDialogState extends State<SettingsDialog>
    with SingleTickerProviderStateMixin {
  final _uuid = const Uuid();
  late final TabController _tabController;

  late final TextEditingController _defaultDurCtrl;
  late final TextEditingController _hostCtrl;
  late final TextEditingController _oscPortCtrl;
  late final TextEditingController _webPortCtrl;
  late final TextEditingController _lanPortCtrl;
  late final TextEditingController _deviceCtrl;
  late final TextEditingController _midiNumCtrl;
  late final TextEditingController _midiMinValCtrl;
  late final TextEditingController _midiNextNumCtrl;
  late final TextEditingController _midiNextMinValCtrl;
  late final TextEditingController _midiPrevNumCtrl;
  late final TextEditingController _midiPrevMinValCtrl;
  late final TextEditingController _sbUrlCtrl;
  late final TextEditingController _sbAnonKeyCtrl;
  late final TextEditingController _sbWorkspaceCtrl;
  late final TextEditingController _sbEmailCtrl;
  late final TextEditingController _sbPasswordCtrl;

  late String _selectedUserId;
  late StageThemePreset _selectedTheme;
  late EmptySheetBackgroundMode _emptySheetBackground;
  late double _personalNotesFontSizePt;
  late PersonalNotesColorScheme _personalNotesColorScheme;
  late ViewMode _userPreferredViewMode;
  late String _userSwitchPinHash;
  late String _userSwitchRecoveryHash;
  late bool _cloudSyncEnabled;
  late bool _cloudAutoSyncOnStart;
  bool _cloudBusy = false;
  String? _cloudStatus;
  bool _cloudStatusOk = true;
  late Map<String, List<String>> _workingUserFields;
  late Map<String, bool> _workingUserAutoSidebarOnPlay;
  late Map<String, MidiSidebarTriggerConfig> _workingUserMidiSidebarToggle;
  late Map<String, MidiSidebarTriggerConfig> _workingUserMidiPageNext;
  late Map<String, MidiSidebarTriggerConfig> _workingUserMidiPagePrev;
  late bool _sendOscWhenMaster;
  late bool _sendMidiOnSongSelect;
  late bool _autoSidebarOnPlay;
  late MidiSidebarTriggerConfig _midiCfg;
  late MidiSidebarTriggerConfig _midiPageNextCfg;
  late MidiSidebarTriggerConfig _midiPagePrevCfg;

  _ParamCategory _paramCategory = _ParamCategory.users;

  List<String> _availablePorts = <String>[];
  List<String> _availableOutputPorts = <String>[];
  String? _bleStatus;
  _MidiLearnTarget _learnTarget = _MidiLearnTarget.none;
  String? _lastMidiText;
  String? _testResult;
  bool _testOk = false;
  bool _testing = false;
  bool _backupBusy = false;
  String? _backupStatus;
  bool _backupStatusOk = true;
  List<File> _localBackups = const <File>[];

  void Function(MidiIncomingMessage msg)? _prevOnMessage;

  @override
  void initState() {
    super.initState();
    _tabController = TabController(
      length: 5,
      initialIndex: widget.initialTab.clamp(0, 4),
      vsync: this,
    );
    final s = widget.initialSettings;
    final users = widget.repository.db.users;
    final activeId = widget.repository.activeUser.id;

    _selectedUserId = users.any((u) => u.id == activeId)
        ? activeId
        : (users.isNotEmpty ? users.first.id : s.activeUserId);
    _selectedTheme = s.themePreset;
    _emptySheetBackground = s.emptySheetBackground;
    _personalNotesFontSizePt = s.personalNotesFontSizePt.clamp(10.0, 32.0);
    _personalNotesColorScheme = s.personalNotesColorScheme;
    _userPreferredViewMode = widget.currentSongViewMode ??
        widget.repository.activeUser.preferredViewMode;
    _userSwitchPinHash = s.userSwitchPinHash;
    _userSwitchRecoveryHash = s.userSwitchRecoveryHash;
    _workingUserFields = {
      for (final entry in s.userSetlistFields.entries)
        entry.key: List<String>.from(entry.value),
    };
    _workingUserAutoSidebarOnPlay =
        Map<String, bool>.from(s.userAutoSidebarOnStagePlayerPlay);
    _workingUserMidiSidebarToggle = {
      for (final entry in s.userMidiSidebarToggle.entries)
        entry.key: entry.value.copy(),
    };
    _workingUserMidiPageNext = {
      for (final entry in s.userMidiPageNext.entries)
        entry.key: entry.value.copy(),
    };
    _workingUserMidiPagePrev = {
      for (final entry in s.userMidiPagePrev.entries)
        entry.key: entry.value.copy(),
    };
    _defaultDurCtrl = TextEditingController(
      text: _formatMmSs(s.defaultSongDurationSec),
    );
    _hostCtrl = TextEditingController(text: s.stagePlayerHost);
    _oscPortCtrl = TextEditingController(text: s.stagePlayerOscPort.toString());
    _webPortCtrl = TextEditingController(text: s.stagePlayerWebPort.toString());
    _lanPortCtrl = TextEditingController(text: s.lanBroadcastPort.toString());
    _deviceCtrl = TextEditingController(text: s.deviceName);
    _sendOscWhenMaster = s.sendOscWhenMaster;
    _sendMidiOnSongSelect = s.sendMidiOnSongSelect;
    _autoSidebarOnPlay = false;
    _midiCfg = MidiSidebarTriggerConfig();
    _midiPageNextCfg = MidiSidebarTriggerConfig(number: 66);
    _midiPagePrevCfg = MidiSidebarTriggerConfig(number: 67);
    _midiNumCtrl = TextEditingController(text: _midiCfg.number.toString());
    _midiMinValCtrl = TextEditingController(text: _midiCfg.minValue.toString());
    _midiNextNumCtrl =
        TextEditingController(text: _midiPageNextCfg.number.toString());
    _midiNextMinValCtrl =
        TextEditingController(text: _midiPageNextCfg.minValue.toString());
    _midiPrevNumCtrl =
        TextEditingController(text: _midiPagePrevCfg.number.toString());
    _midiPrevMinValCtrl =
        TextEditingController(text: _midiPagePrevCfg.minValue.toString());
    _sbUrlCtrl = TextEditingController(text: s.cloudSync.supabaseUrl);
    _sbAnonKeyCtrl = TextEditingController(text: s.cloudSync.supabaseAnonKey);
    _sbWorkspaceCtrl = TextEditingController(text: s.cloudSync.workspaceId);
    _sbEmailCtrl = TextEditingController(text: s.cloudSync.userEmail);
    _sbPasswordCtrl = TextEditingController();
    _cloudSyncEnabled = s.cloudSync.enabled;
    _cloudAutoSyncOnStart = s.cloudSync.autoSyncOnStart;
    _loadUserMidiAutoIntoControls(_selectedUserId);

    _availablePorts = widget.midiInputService.listInputPorts();
    _lastMidiText = widget.midiInputService.lastMessage?.toDisplayString();
    _prevOnMessage = widget.midiInputService.onMessage;
    widget.midiInputService.onMessage = _handleMidiIncoming;
    _refreshPorts();
    _refreshLocalBackups();
  }

  Future<void> _refreshLocalBackups() async {
    try {
      final list = await LocalBackupService.listLocalBackups();
      if (mounted) {
        setState(() => _localBackups = list);
      }
    } catch (_) {}
  }

  String _formatMmSs(int sec) {
    final safe = sec.clamp(30, 1800);
    final m = safe ~/ 60;
    final s = safe % 60;
    return '$m:${s.toString().padLeft(2, '0')}';
  }

  int _parseDurationSec(String raw, int fallback) {
    final t = raw.trim();
    if (t.isEmpty) return fallback;
    if (t.contains(':')) {
      final parts = t.split(':');
      final m = int.tryParse(parts[0].trim());
      final s = parts.length > 1 ? int.tryParse(parts[1].trim()) : 0;
      if (m == null || s == null) return fallback;
      return (m * 60 + s).clamp(30, 1800);
    }
    final sec = int.tryParse(t);
    if (sec == null) return fallback;
    return sec.clamp(30, 1800);
  }

  List<String> _fieldsForSelectedUser() {
    final exact = _workingUserFields[_selectedUserId];
    if (exact != null) return exact;
    final lower = _selectedUserId.toLowerCase();
    for (final entry in _workingUserFields.entries) {
      if (entry.key.toLowerCase() == lower) {
        return entry.value;
      }
    }
    return defaultSetlistFieldsForUser(_selectedUserId);
  }

  void _toggleFieldForSelectedUser(String field, bool selected) {
    setState(() {
      final current = List<String>.from(_fieldsForSelectedUser());
      if (selected) {
        if (!current.contains(field)) current.add(field);
      } else {
        current.remove(field);
      }
      _workingUserFields[_selectedUserId] = current;
    });
  }

  String _userDisplayName(String userId) {
    for (final u in widget.repository.db.users) {
      if (u.id == userId) return u.displayName;
    }
    return userId;
  }

  void _handleMidiIncoming(MidiIncomingMessage msg) {
    if (!mounted) return;
    setState(() {
      _lastMidiText = msg.toDisplayString();
      if (_learnTarget != _MidiLearnTarget.none) {
        final minVal = msg.type == MidiInTriggerType.controlChange
            ? (msg.value > 0 ? msg.value.clamp(1, 64) : 1)
            : 1;
        switch (_learnTarget) {
          case _MidiLearnTarget.sidebar:
            _midiCfg
              ..triggerType = msg.type
              ..channel = msg.channel
              ..number = msg.number
              ..minValue = minVal;
            _midiNumCtrl.text = msg.number.toString();
            _midiMinValCtrl.text = minVal.toString();
          case _MidiLearnTarget.pageNext:
            _midiPageNextCfg
              ..triggerType = msg.type
              ..channel = msg.channel
              ..number = msg.number
              ..minValue = minVal;
            _midiNextNumCtrl.text = msg.number.toString();
            _midiNextMinValCtrl.text = minVal.toString();
          case _MidiLearnTarget.pagePrev:
            _midiPagePrevCfg
              ..triggerType = msg.type
              ..channel = msg.channel
              ..number = msg.number
              ..minValue = minVal;
            _midiPrevNumCtrl.text = msg.number.toString();
            _midiPrevMinValCtrl.text = minVal.toString();
          case _MidiLearnTarget.none:
            break;
        }
        _learnTarget = _MidiLearnTarget.none;
      }
    });
  }

  void _toggleMidiLearn(_MidiLearnTarget target) {
    if (_learnTarget != target) {
      if (!widget.midiInputService.isListening) {
        final filter = switch (target) {
          _MidiLearnTarget.sidebar => _midiCfg.portName,
          _MidiLearnTarget.pageNext => _midiPageNextCfg.portName,
          _MidiLearnTarget.pagePrev => _midiPagePrevCfg.portName,
          _MidiLearnTarget.none => '*ALL*',
        };
        widget.midiInputService.startListening(portFilter: filter);
      }
      setState(() => _learnTarget = target);
    } else {
      setState(() => _learnTarget = _MidiLearnTarget.none);
    }
  }

  Future<void> _refreshPorts() async {
    final inPorts = await widget.midiInputService.refreshInputPorts();
    final outPorts = await widget.midiOutputService.listOutputPorts();
    if (!mounted) return;
    setState(() {
      _availablePorts = inPorts;
      _availableOutputPorts = outPorts;
    });
  }

  Future<void> _openBluetoothMidi() async {
    final msg = await widget.midiOutputService.openBluetoothMidiPicker();
    await _refreshPorts();
    if (!mounted) return;
    setState(() => _bleStatus = msg);
  }

  @override
  void dispose() {
    _tabController.dispose();
    widget.midiInputService.onMessage = _prevOnMessage;
    _defaultDurCtrl.dispose();
    _hostCtrl.dispose();
    _oscPortCtrl.dispose();
    _webPortCtrl.dispose();
    _lanPortCtrl.dispose();
    _deviceCtrl.dispose();
    _midiNumCtrl.dispose();
    _midiMinValCtrl.dispose();
    _midiNextNumCtrl.dispose();
    _midiNextMinValCtrl.dispose();
    _midiPrevNumCtrl.dispose();
    _midiPrevMinValCtrl.dispose();
    _sbUrlCtrl.dispose();
    _sbAnonKeyCtrl.dispose();
    _sbWorkspaceCtrl.dispose();
    _sbEmailCtrl.dispose();
    _sbPasswordCtrl.dispose();
    super.dispose();
  }

  void _commitCurrentUserMidiAuto() {
    _midiCfg.number =
        (int.tryParse(_midiNumCtrl.text.trim()) ?? 64).clamp(0, 127);
    _midiCfg.minValue =
        (int.tryParse(_midiMinValCtrl.text.trim()) ?? 64).clamp(0, 127);
    _midiPageNextCfg.number =
        (int.tryParse(_midiNextNumCtrl.text.trim()) ?? 66).clamp(0, 127);
    _midiPageNextCfg.minValue =
        (int.tryParse(_midiNextMinValCtrl.text.trim()) ?? 64).clamp(0, 127);
    _midiPagePrevCfg.number =
        (int.tryParse(_midiPrevNumCtrl.text.trim()) ?? 67).clamp(0, 127);
    _midiPagePrevCfg.minValue =
        (int.tryParse(_midiPrevMinValCtrl.text.trim()) ?? 64).clamp(0, 127);
    final lower = _selectedUserId.toLowerCase();
    _workingUserAutoSidebarOnPlay
        .removeWhere((k, _) => k.toLowerCase() == lower && k != _selectedUserId);
    _workingUserMidiSidebarToggle
        .removeWhere((k, _) => k.toLowerCase() == lower && k != _selectedUserId);
    _workingUserMidiPageNext
        .removeWhere((k, _) => k.toLowerCase() == lower && k != _selectedUserId);
    _workingUserMidiPagePrev
        .removeWhere((k, _) => k.toLowerCase() == lower && k != _selectedUserId);
    _workingUserAutoSidebarOnPlay[_selectedUserId] = _autoSidebarOnPlay;
    _workingUserMidiSidebarToggle[_selectedUserId] = _midiCfg.copy();
    _workingUserMidiPageNext[_selectedUserId] = _midiPageNextCfg.copy();
    _workingUserMidiPagePrev[_selectedUserId] = _midiPagePrevCfg.copy();
  }

  MidiSidebarTriggerConfig? _lookupTriggerMap(
    Map<String, MidiSidebarTriggerConfig> map,
    String userId,
  ) {
    final exact = map[userId];
    if (exact != null) return exact;
    final lower = userId.toLowerCase();
    for (final entry in map.entries) {
      if (entry.key.toLowerCase() == lower) return entry.value;
    }
    return null;
  }

  void _loadUserMidiAutoIntoControls(String userId) {
    final lower = userId.toLowerCase();
    bool? autoVal = _workingUserAutoSidebarOnPlay[userId];
    if (autoVal == null) {
      for (final entry in _workingUserAutoSidebarOnPlay.entries) {
        if (entry.key.toLowerCase() == lower) {
          autoVal = entry.value;
          break;
        }
      }
    }
    _autoSidebarOnPlay = autoVal ??
        widget.initialSettings.autoSidebarOnStagePlayerPlayForUser(userId);

    _midiCfg = _lookupTriggerMap(_workingUserMidiSidebarToggle, userId)?.copy() ??
        widget.initialSettings.midiSidebarToggleForUser(userId);
    _midiNumCtrl.text = _midiCfg.number.toString();
    _midiMinValCtrl.text = _midiCfg.minValue.toString();

    _midiPageNextCfg =
        _lookupTriggerMap(_workingUserMidiPageNext, userId)?.copy() ??
            widget.initialSettings.midiPageNextForUser(userId);
    _midiNextNumCtrl.text = _midiPageNextCfg.number.toString();
    _midiNextMinValCtrl.text = _midiPageNextCfg.minValue.toString();

    _midiPagePrevCfg =
        _lookupTriggerMap(_workingUserMidiPagePrev, userId)?.copy() ??
            widget.initialSettings.midiPagePrevForUser(userId);
    _midiPrevNumCtrl.text = _midiPagePrevCfg.number.toString();
    _midiPrevMinValCtrl.text = _midiPagePrevCfg.minValue.toString();

    _learnTarget = _MidiLearnTarget.none;
  }

  AppSettings _buildSettings() {
    final s = widget.initialSettings;
    _commitCurrentUserMidiAuto();

    final defaultDur = _parseDurationSec(
      _defaultDurCtrl.text,
      s.defaultSongDurationSec,
    );

    final users = widget.repository.db.users;
    final safeUserId = users.any((u) => u.id == _selectedUserId)
        ? _selectedUserId
        : (users.isNotEmpty ? users.first.id : s.activeUserId);

    final finalUserAuto =
        Map<String, bool>.from(_workingUserAutoSidebarOnPlay);
    final finalUserMidi = {
      for (final entry in _workingUserMidiSidebarToggle.entries)
        entry.key: entry.value.copy(),
    };
    final finalUserPageNext = {
      for (final entry in _workingUserMidiPageNext.entries)
        entry.key: entry.value.copy(),
    };
    final finalUserPagePrev = {
      for (final entry in _workingUserMidiPagePrev.entries)
        entry.key: entry.value.copy(),
    };

    return AppSettings(
      activeUserId: safeUserId,
      activeSetlistId: s.activeSetlistId,
      stagePlayerHost:
          _hostCtrl.text.trim().isEmpty ? '127.0.0.1' : _hostCtrl.text.trim(),
      stagePlayerOscPort: int.tryParse(_oscPortCtrl.text.trim()) ?? 9000,
      stagePlayerWebPort: int.tryParse(_webPortCtrl.text.trim()) ?? 8080,
      lanBroadcastPort: int.tryParse(_lanPortCtrl.text.trim()) ?? 45460,
      deviceName:
          _deviceCtrl.text.trim().isEmpty ? 'StageBook' : _deviceCtrl.text.trim(),
      sendOscWhenMaster: _sendOscWhenMaster,
      sendMidiOnSongSelect: _sendMidiOnSongSelect,
      startAsMaster: s.startAsMaster,
      sidebarWidth: s.sidebarWidth,
      autoSidebarOnStagePlayerPlay: finalUserAuto[safeUserId] ?? false,
      defaultSongDurationSec: defaultDur,
      targetSetDurationMin: s.targetSetDurationMin,
      themePreset: _selectedTheme,
      displayDensity: StageDisplayDensity.compact,
      emptySheetBackground: _emptySheetBackground,
      personalNotesFontSizePt: _personalNotesFontSizePt,
      personalNotesColorScheme: _personalNotesColorScheme,
      userSwitchPinHash: _userSwitchPinHash,
      userSwitchRecoveryHash: _userSwitchRecoveryHash,
      cloudSync: CloudSyncConfig(
        enabled: _cloudSyncEnabled,
        supabaseUrl: _sbUrlCtrl.text.trim(),
        supabaseAnonKey: _sbAnonKeyCtrl.text.trim(),
        workspaceId: _sbWorkspaceCtrl.text.trim().isEmpty
            ? 'sound-celebration'
            : _sbWorkspaceCtrl.text.trim(),
        userEmail: _sbEmailCtrl.text.trim(),
        autoSyncOnStart: _cloudAutoSyncOnStart,
        lastSyncedAt: widget.repository.db.settings.cloudSync.lastSyncedAt ??
            s.cloudSync.lastSyncedAt,
      ),
      userSetlistFields: {
        for (final entry in _workingUserFields.entries)
          entry.key: List<String>.from(entry.value),
      },
      userAutoSidebarOnStagePlayerPlay: finalUserAuto,
      userMidiSidebarToggle: finalUserMidi,
      userMidiPageNext: finalUserPageNext,
      userMidiPagePrev: finalUserPagePrev,
      midiSidebarToggle:
          finalUserMidi[safeUserId]?.copy() ?? MidiSidebarTriggerConfig(),
      bottomBarFields: List<String>.from(s.bottomBarFields),
    );
  }

  Future<void> _testConnection() async {
    setState(() {
      _testing = true;
      _testResult = null;
    });
    final tempClient = StagePlayerClient(
      host: _hostCtrl.text.trim().isEmpty ? '127.0.0.1' : _hostCtrl.text.trim(),
      oscPort: int.tryParse(_oscPortCtrl.text.trim()) ?? 9000,
      webPort: int.tryParse(_webPortCtrl.text.trim()) ?? 8080,
    );
    try {
      final st = await tempClient.fetchStateOnce();
      setState(() {
        _testOk = true;
        _testResult =
            'Verbunden! Aktueller Song: "${st.loadedSongTitle}" • Bibliothek: ${st.librarySongNames.length} Songs';
      });
    } catch (e) {
      setState(() {
        _testOk = false;
        _testResult = 'Keine Verbindung: $e';
      });
    } finally {
      tempClient.dispose();
      if (mounted) setState(() => _testing = false);
    }
  }

  Future<void> _sendTestOsc() async {
    final s = _buildSettings();
    final tempClient = StagePlayerClient(
      host: s.stagePlayerHost,
      oscPort: s.stagePlayerOscPort,
      webPort: s.stagePlayerWebPort,
    );
    final ok = await tempClient.sendSelectSongByName('__StageBook_Test__');
    tempClient.dispose();
    setState(() {
      _testOk = ok;
      _testResult = ok
          ? 'OSC-Testpaket an ${s.stagePlayerHost}:${s.stagePlayerOscPort} gesendet.'
          : 'OSC-Senden fehlgeschlagen.';
    });
  }

  // === PARAMETER CRUD DIALOGS ===

  Future<void> _editUserDialog({BandUser? existing}) async {
    final nameCtrl = TextEditingController(text: existing?.displayName ?? '');
    var viewMode = existing?.preferredViewMode ?? ViewMode.document;
    var contrast = existing?.contrastPreset ?? ContrastPreset.whiteOnBlack;
    final fontCtrl = TextEditingController(
      text: (existing?.defaultFontSizePt ?? 28.0).round().toString(),
    );

    final ok = await showDialog<bool>(
      context: context,
      builder: (ctx) => StatefulBuilder(
        builder: (ctx, setDlg) => AlertDialog(
          title: Text(existing == null ? 'Neuer Benutzer' : 'Benutzer bearbeiten'),
          content: SizedBox(
            width: 420,
            child: Column(
              mainAxisSize: MainAxisSize.min,
              children: [
                TextField(
                  controller: nameCtrl,
                  autofocus: true,
                  decoration: const InputDecoration(labelText: 'Anzeigename *'),
                ),
                const SizedBox(height: 10),
                DropdownButtonFormField<ViewMode>(
                  initialValue: viewMode,
                  decoration: const InputDecoration(labelText: 'Standard-Ansicht'),
                  items: const [
                    DropdownMenuItem(
                      value: ViewMode.document,
                      child: Text('PDF / Bild (Dokument)'),
                    ),
                    DropdownMenuItem(
                      value: ViewMode.reflowText,
                      child: Text('Persönlicher Reflow-Text'),
                    ),
                  ],
                  onChanged: (v) {
                    if (v != null) setDlg(() => viewMode = v);
                  },
                ),
                const SizedBox(height: 10),
                Row(
                  children: [
                    Expanded(
                      flex: 2,
                      child: DropdownButtonFormField<ContrastPreset>(
                        initialValue: contrast,
                        decoration:
                            const InputDecoration(labelText: 'Text-Kontrast'),
                        items: ContrastPreset.values
                            .map((c) => DropdownMenuItem(
                                  value: c,
                                  child: Text(contrastColorsFor(c).label),
                                ))
                            .toList(),
                        onChanged: (v) {
                          if (v != null) setDlg(() => contrast = v);
                        },
                      ),
                    ),
                    const SizedBox(width: 8),
                    Expanded(
                      child: TextField(
                        controller: fontCtrl,
                        keyboardType: TextInputType.number,
                        decoration: const InputDecoration(labelText: 'Schrift (pt)'),
                      ),
                    ),
                  ],
                ),
              ],
            ),
          ),
          actions: [
            TextButton(
              onPressed: () => Navigator.pop(ctx, false),
              child: const Text('Abbrechen'),
            ),
            FilledButton(
              onPressed: () {
                if (nameCtrl.text.trim().isEmpty) return;
                Navigator.pop(ctx, true);
              },
              child: const Text('Speichern'),
            ),
          ],
        ),
      ),
    );

    if (ok == true) {
      final name = nameCtrl.text.trim();
      final fontPt =
          (double.tryParse(fontCtrl.text.trim()) ?? 28.0).clamp(14.0, 64.0);
      final user = existing != null
          ? (existing
            ..displayName = name
            ..preferredViewMode = viewMode
            ..contrastPreset = contrast
            ..defaultFontSizePt = fontPt)
          : BandUser(
              id: name,
              displayName: name,
              preferredViewMode: viewMode,
              contrastPreset: contrast,
              defaultFontSizePt: fontPt,
            );
      await widget.repository.upsertUser(user);
      if (mounted) setState(() {});
    }
  }

  Future<void> _editNamedColorOptionDialog({
    required String title,
    required List<NamedColorOption> targetList,
    required Future<void> Function(List<NamedColorOption>) onCommit,
    NamedColorOption? existing,
  }) async {
    final nameCtrl = TextEditingController(text: existing?.name ?? '');
    final aliasCtrl =
        TextEditingController(text: existing?.aliases.join(', ') ?? '');
    var colorValue =
        existing?.colorValue ?? kConfigurableColorSwatches.first.toARGB32();

    final ok = await showDialog<bool>(
      context: context,
      builder: (ctx) => StatefulBuilder(
        builder: (ctx, setDlg) => AlertDialog(
          title: Text(existing == null ? '$title anlegen' : '$title bearbeiten'),
          content: SizedBox(
            width: 440,
            child: Column(
              mainAxisSize: MainAxisSize.min,
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                TextField(
                  controller: nameCtrl,
                  autofocus: true,
                  decoration: const InputDecoration(labelText: 'Name *'),
                ),
                const SizedBox(height: 10),
                TextField(
                  controller: aliasCtrl,
                  decoration: const InputDecoration(
                    labelText: 'Aliase / Schreibweisen (kommagetrennt, opt.)',
                    hintText: 'z.B. Akustik, Acoustic',
                  ),
                ),
                const SizedBox(height: 12),
                Text(
                  'Farbe:',
                  style: TextStyle(fontSize: 12, color: StageColors.textMuted),
                ),
                const SizedBox(height: 8),
                Wrap(
                  spacing: 8,
                  runSpacing: 8,
                  children: kConfigurableColorSwatches.map((swatch) {
                    final selected = swatch.toARGB32() == colorValue;
                    return InkWell(
                      onTap: () =>
                          setDlg(() => colorValue = swatch.toARGB32()),
                      borderRadius: BorderRadius.circular(16),
                      child: Container(
                        width: 28,
                        height: 28,
                        decoration: BoxDecoration(
                          color: swatch,
                          shape: BoxShape.circle,
                          border: Border.all(
                            color: selected
                                ? StageColors.textPrimary
                                : Colors.transparent,
                            width: 2.5,
                          ),
                        ),
                        child: selected
                            ? const Icon(Icons.check,
                                size: 16, color: Colors.black)
                            : null,
                      ),
                    );
                  }).toList(),
                ),
              ],
            ),
          ),
          actions: [
            TextButton(
              onPressed: () => Navigator.pop(ctx, false),
              child: const Text('Abbrechen'),
            ),
            FilledButton(
              onPressed: () {
                if (nameCtrl.text.trim().isEmpty) return;
                Navigator.pop(ctx, true);
              },
              child: const Text('Speichern'),
            ),
          ],
        ),
      ),
    );

    if (ok == true) {
      final aliases = aliasCtrl.text
          .split(',')
          .map((e) => e.trim())
          .where((e) => e.isNotEmpty)
          .toList();
      final updated = targetList.map((e) => e.copy()).toList();
      if (existing != null) {
        final idx = updated.indexWhere((e) => e.id == existing.id);
        if (idx >= 0) {
          updated[idx]
            ..name = nameCtrl.text.trim()
            ..colorValue = colorValue
            ..aliases = aliases;
        }
      } else {
        updated.add(NamedColorOption(
          id: 'opt_${_uuid.v4().substring(0, 8)}',
          name: nameCtrl.text.trim(),
          colorValue: colorValue,
          aliases: aliases,
        ));
      }
      await onCommit(updated);
      if (mounted) setState(() {});
    }
  }

  Future<bool> _confirmDelete(String title, String body) async {
    final res = await showDialog<bool>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: Text(title),
        content: Text(body),
        actions: [
          TextButton(
            onPressed: () => Navigator.pop(ctx, false),
            child: const Text('Abbrechen'),
          ),
          FilledButton(
            onPressed: () => Navigator.pop(ctx, true),
            style: FilledButton.styleFrom(backgroundColor: StageColors.red),
            child: const Text('Löschen'),
          ),
        ],
      ),
    );
    return res == true;
  }

  Future<void> _persistPinState(String pinHash, String recoveryHash) async {
    setState(() {
      _userSwitchPinHash = pinHash;
      _userSwitchRecoveryHash = recoveryHash;
    });
    widget.repository.db.settings
      ..userSwitchPinHash = pinHash
      ..userSwitchRecoveryHash = recoveryHash;
    await widget.repository.save();
  }

  Future<bool> _openPinRecoveryDialog() async {
    final codeCtrl = TextEditingController();
    final phraseCtrl = TextEditingController();
    String? errorMsg;

    final recovered = await showDialog<bool>(
      context: context,
      builder: (ctx) => StatefulBuilder(
        builder: (ctx, setDlg) => AlertDialog(
          title: Row(
            children: [
              Icon(Icons.lock_reset, color: StageColors.amber),
              const SizedBox(width: 8),
              const Flexible(
                child: Text(
                  'PIN wiederherstellen',
                  overflow: TextOverflow.ellipsis,
                ),
              ),
            ],
          ),
          content: SizedBox(
            width: 440,
            child: SingleChildScrollView(
              child: Column(
                mainAxisSize: MainAxisSize.min,
                crossAxisAlignment: CrossAxisAlignment.stretch,
                children: [
                  const Text(
                    '1. Mit Wiederherstellungscode zurücksetzen:',
                    style: TextStyle(fontWeight: FontWeight.w700, fontSize: 13),
                  ),
                  const SizedBox(height: 6),
                  TextField(
                    controller: codeCtrl,
                    textCapitalization: TextCapitalization.characters,
                    decoration: const InputDecoration(
                      labelText: '8-stelliger Wiederherstellungscode',
                      hintText: 'z. B. A7K3-9M2P',
                    ),
                  ),
                  const SizedBox(height: 8),
                  FilledButton.tonalIcon(
                    onPressed: () {
                      if (verifyRecoveryCode(
                        codeCtrl.text,
                        _userSwitchRecoveryHash,
                      )) {
                        Navigator.pop(ctx, true);
                      } else {
                        setDlg(
                          () => errorMsg =
                              'Wiederherstellungscode ist ungültig.',
                        );
                      }
                    },
                    icon: const Icon(Icons.key, size: 17),
                    label: const Text('Mit Code entsperren & PIN löschen'),
                  ),
                  const Divider(height: 24),
                  const Text(
                    '2. Notfall-Reset ohne Code (Bühne):',
                    style: TextStyle(fontWeight: FontWeight.w700, fontSize: 13),
                  ),
                  const SizedBox(height: 4),
                  Text(
                    'Falls der Code nicht griffbereit ist, gib exakt "$kEmergencyPinResetPhrase" ein:',
                    style: TextStyle(
                      fontSize: 12,
                      color: StageColors.textMuted,
                    ),
                  ),
                  const SizedBox(height: 6),
                  TextField(
                    controller: phraseCtrl,
                    decoration: const InputDecoration(
                      labelText: 'Bestätigungstext',
                      hintText: kEmergencyPinResetPhrase,
                    ),
                  ),
                  const SizedBox(height: 8),
                  OutlinedButton.icon(
                    onPressed: () {
                      if (matchesEmergencyResetPhrase(phraseCtrl.text)) {
                        Navigator.pop(ctx, true);
                      } else {
                        setDlg(
                          () => errorMsg =
                              'Bitte exakt "$kEmergencyPinResetPhrase" eingeben.',
                        );
                      }
                    },
                    icon: Icon(
                      Icons.warning_amber_rounded,
                      size: 17,
                      color: StageColors.amber,
                    ),
                    label: const Text('Notfall-Reset durchführen'),
                  ),
                  if (errorMsg != null) ...[
                    const SizedBox(height: 10),
                    Text(
                      errorMsg!,
                      style: TextStyle(
                        fontSize: 12,
                        fontWeight: FontWeight.w600,
                        color: StageColors.red,
                      ),
                    ),
                  ],
                ],
              ),
            ),
          ),
          actions: [
            TextButton(
              onPressed: () => Navigator.pop(ctx, false),
              child: const Text('Abbrechen'),
            ),
          ],
        ),
      ),
    );

    codeCtrl.dispose();
    phraseCtrl.dispose();

    if (recovered == true) {
      await _persistPinState('', '');
      if (mounted) {
        ScaffoldMessenger.of(context).showSnackBar(
          const SnackBar(
            content: Text(
              'Benutzerwechsel-PIN wurde zurückgesetzt. Du kannst bei Bedarf eine neue PIN vergeben.',
            ),
          ),
        );
      }
      return true;
    }
    return false;
  }

  Future<bool> _openVerifyCurrentPinDialog(String title) async {
    if (_userSwitchPinHash.isEmpty) return true;
    final pinCtrl = TextEditingController();
    String? errorMsg;

    final verified = await showDialog<bool>(
      context: context,
      builder: (ctx) => StatefulBuilder(
        builder: (ctx, setDlg) => AlertDialog(
          title: Row(
            children: [
              Icon(Icons.lock_outline, color: StageColors.cyan),
              const SizedBox(width: 8),
              Flexible(child: Text(title, overflow: TextOverflow.ellipsis)),
            ],
          ),
          content: SizedBox(
            width: 360,
            child: Column(
              mainAxisSize: MainAxisSize.min,
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                TextField(
                  controller: pinCtrl,
                  autofocus: true,
                  obscureText: true,
                  keyboardType: TextInputType.number,
                  maxLength: 4,
                  inputFormatters: [FilteringTextInputFormatter.digitsOnly],
                  decoration: const InputDecoration(
                    labelText: 'Aktuelle 4-stellige PIN',
                  ),
                ),
                if (errorMsg != null)
                  Padding(
                    padding: const EdgeInsets.only(top: 4),
                    child: Text(
                      errorMsg!,
                      style: TextStyle(
                        fontSize: 12,
                        fontWeight: FontWeight.w600,
                        color: StageColors.red,
                      ),
                    ),
                  ),
                Align(
                  alignment: Alignment.centerLeft,
                  child: TextButton(
                    onPressed: () async {
                      final reset = await _openPinRecoveryDialog();
                      if (reset && ctx.mounted) {
                        Navigator.pop(ctx, true);
                      }
                    },
                    child: const Text('PIN vergessen?'),
                  ),
                ),
              ],
            ),
          ),
          actions: [
            TextButton(
              onPressed: () => Navigator.pop(ctx, false),
              child: const Text('Abbrechen'),
            ),
            FilledButton(
              onPressed: () {
                if (verifyUserSwitchPin(pinCtrl.text, _userSwitchPinHash)) {
                  Navigator.pop(ctx, true);
                } else {
                  setDlg(() => errorMsg = 'Falsche PIN. Bitte erneut prüfen.');
                }
              },
              child: const Text('Bestätigen'),
            ),
          ],
        ),
      ),
    );
    pinCtrl.dispose();
    return verified == true;
  }

  Future<void> _openSetPinDialog() async {
    final pinCtrl = TextEditingController();
    final confirmCtrl = TextEditingController();
    String? errorMsg;

    final newPin = await showDialog<String>(
      context: context,
      builder: (ctx) => StatefulBuilder(
        builder: (ctx, setDlg) => AlertDialog(
          title: Row(
            children: [
              Icon(Icons.pin_outlined, color: StageColors.cyan),
              const SizedBox(width: 8),
              const Text('4-stellige PIN setzen'),
            ],
          ),
          content: SizedBox(
            width: 380,
            child: Column(
              mainAxisSize: MainAxisSize.min,
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                Text(
                  'Schützt vor versehentlichem Benutzerwechsel auf diesem Gerät.',
                  style: TextStyle(fontSize: 12.5, color: StageColors.textMuted),
                ),
                const SizedBox(height: 10),
                TextField(
                  controller: pinCtrl,
                  autofocus: true,
                  obscureText: true,
                  keyboardType: TextInputType.number,
                  maxLength: 4,
                  inputFormatters: [FilteringTextInputFormatter.digitsOnly],
                  decoration: const InputDecoration(
                    labelText: 'Neue 4-stellige PIN',
                  ),
                ),
                const SizedBox(height: 8),
                TextField(
                  controller: confirmCtrl,
                  obscureText: true,
                  keyboardType: TextInputType.number,
                  maxLength: 4,
                  inputFormatters: [FilteringTextInputFormatter.digitsOnly],
                  decoration: const InputDecoration(
                    labelText: 'PIN bestätigen',
                  ),
                ),
                if (errorMsg != null)
                  Padding(
                    padding: const EdgeInsets.only(top: 6),
                    child: Text(
                      errorMsg!,
                      style: TextStyle(
                        fontSize: 12,
                        fontWeight: FontWeight.w600,
                        color: StageColors.red,
                      ),
                    ),
                  ),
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
                final pin = pinCtrl.text.trim();
                final confirm = confirmCtrl.text.trim();
                if (!isValidFourDigitPin(pin)) {
                  setDlg(
                    () => errorMsg = 'Bitte genau 4 Ziffern eingeben.',
                  );
                  return;
                }
                if (pin != confirm) {
                  setDlg(
                    () => errorMsg = 'Die beiden PINs stimmen nicht überein.',
                  );
                  return;
                }
                Navigator.pop(ctx, pin);
              },
              child: const Text('PIN speichern'),
            ),
          ],
        ),
      ),
    );
    pinCtrl.dispose();
    confirmCtrl.dispose();

    if (newPin == null) return;

    final recoveryCode = generateRecoveryCode();
    await _persistPinState(
      hashUserSwitchPin(newPin),
      hashRecoveryCode(recoveryCode),
    );

    if (!mounted) return;
    await showDialog<void>(
      context: context,
      barrierDismissible: false,
      builder: (ctx) => AlertDialog(
        title: Row(
          children: [
            Icon(Icons.key, color: StageColors.amber),
            const SizedBox(width: 8),
            const Flexible(
              child: Text(
                'Wiederherstellungscode sichern',
                overflow: TextOverflow.ellipsis,
              ),
            ),
          ],
        ),
        content: SizedBox(
          width: 420,
          child: Column(
            mainAxisSize: MainAxisSize.min,
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              Text(
                'Notiere diesen Code oder mache einen Screenshot. Er wird nur einmal angezeigt:',
                style: TextStyle(fontSize: 12.5, color: StageColors.textMuted),
              ),
              const SizedBox(height: 12),
              Container(
                padding: const EdgeInsets.symmetric(
                  horizontal: 14,
                  vertical: 14,
                ),
                decoration: BoxDecoration(
                  color: StageColors.bgMain,
                  borderRadius: BorderRadius.circular(10),
                  border: Border.all(color: StageColors.amber, width: 1.5),
                ),
                child: SelectableText(
                  recoveryCode,
                  textAlign: TextAlign.center,
                  style: TextStyle(
                    fontFamily: 'monospace',
                    fontSize: 26,
                    fontWeight: FontWeight.w800,
                    letterSpacing: 2.0,
                    color: StageColors.amber,
                  ),
                ),
              ),
              const SizedBox(height: 12),
              Text(
                'Hinweis: Im Bühnen-Notfall ist offline auch ein Reset durch Eingabe von "$kEmergencyPinResetPhrase" möglich.',
                style: TextStyle(fontSize: 11.5, color: StageColors.textMuted),
              ),
            ],
          ),
        ),
        actions: [
          FilledButton(
            onPressed: () => Navigator.pop(ctx),
            child: const Text('Notiert'),
          ),
        ],
      ),
    );
  }

  Future<void> _openChangePinDialog() async {
    final ok = await _openVerifyCurrentPinDialog('Aktuelle PIN prüfen');
    if (!ok || !mounted) return;
    await _openSetPinDialog();
  }

  Future<void> _openRemovePinDialog() async {
    final ok = await _openVerifyCurrentPinDialog('PIN zum Entfernen prüfen');
    if (!ok || !mounted) return;
    await _persistPinState('', '');
    if (mounted) {
      ScaffoldMessenger.of(context).showSnackBar(
        const SnackBar(content: Text('Benutzerwechsel-PIN wurde entfernt.')),
      );
    }
  }

  Future<bool> _confirmAndSwitchUser(String targetUserId) async {
    final fromName = _userDisplayName(_selectedUserId);
    final toName = _userDisplayName(targetUserId);
    final pinCtrl = TextEditingController();
    String? errorMsg;

    final confirmed = await showDialog<bool>(
      context: context,
      builder: (ctx) => StatefulBuilder(
        builder: (ctx, setDlg) {
          final pinActive = _userSwitchPinHash.isNotEmpty;
          return AlertDialog(
            title: Row(
              children: [
                Icon(Icons.warning_amber_rounded, color: StageColors.amber),
                const SizedBox(width: 8),
                const Text('Benutzer wechseln?'),
              ],
            ),
            content: SizedBox(
              width: 430,
              child: Column(
                mainAxisSize: MainAxisSize.min,
                crossAxisAlignment: CrossAxisAlignment.stretch,
                children: [
                  Text(
                    'Wechsel von "$fromName" zu "$toName".',
                    style: const TextStyle(
                      fontWeight: FontWeight.w800,
                      fontSize: 14,
                    ),
                  ),
                  const SizedBox(height: 8),
                  Text(
                    'Persönliche Dokumente, Songtexte, Notizen, Setlist-Felder '
                    'sowie SP-/MIDI-Automatik werden auf "$toName" umgestellt. '
                    'Im Live-Betrieb sollte auf diesem Gerät nur der eigene Benutzer aktiv sein.',
                    style: TextStyle(
                      fontSize: 12.5,
                      color: StageColors.textMuted,
                    ),
                  ),
                  if (pinActive) ...[
                    const SizedBox(height: 12),
                    TextField(
                      controller: pinCtrl,
                      autofocus: true,
                      obscureText: true,
                      keyboardType: TextInputType.number,
                      maxLength: 4,
                      inputFormatters: [FilteringTextInputFormatter.digitsOnly],
                      decoration: const InputDecoration(
                        labelText: '4-stellige PIN',
                      ),
                    ),
                    if (errorMsg != null)
                      Padding(
                        padding: const EdgeInsets.only(top: 4),
                        child: Text(
                          errorMsg!,
                          style: TextStyle(
                            fontSize: 12,
                            fontWeight: FontWeight.w600,
                            color: StageColors.red,
                          ),
                        ),
                      ),
                    Align(
                      alignment: Alignment.centerLeft,
                      child: TextButton(
                        onPressed: () async {
                          final reset = await _openPinRecoveryDialog();
                          if (reset && ctx.mounted) {
                            setDlg(() => errorMsg = null);
                          }
                        },
                        child: const Text('PIN vergessen?'),
                      ),
                    ),
                  ],
                ],
              ),
            ),
            actions: [
              TextButton(
                onPressed: () => Navigator.pop(ctx, false),
                child: const Text('Abbrechen'),
              ),
              FilledButton(
                onPressed: () {
                  if (_userSwitchPinHash.isNotEmpty &&
                      !verifyUserSwitchPin(pinCtrl.text, _userSwitchPinHash)) {
                    setDlg(
                      () => errorMsg = 'Falsche PIN. Bitte erneut prüfen.',
                    );
                    return;
                  }
                  Navigator.pop(ctx, true);
                },
                style: FilledButton.styleFrom(
                  backgroundColor: StageColors.amber,
                ),
                child: const Text('Benutzer wechseln'),
              ),
            ],
          );
        },
      ),
    );
    pinCtrl.dispose();
    return confirmed == true;
  }

  // === TAB 1: DESIGN & ANZEIGE ===
  Widget _buildDesignTab() {
    final users = widget.repository.db.users;
    return SingleChildScrollView(
      padding: const EdgeInsets.only(top: 12, right: 4),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Row(
            children: [
              Expanded(
                flex: 3,
                child: DropdownButtonFormField<String>(
                  initialValue: users.any((u) => u.id == _selectedUserId)
                      ? _selectedUserId
                      : (users.isNotEmpty ? users.first.id : null),
                  isExpanded: true,
                  decoration: const InputDecoration(
                    labelText: 'Aktiver Benutzer auf diesem Gerät',
                  ),
                  items: users.map((u) {
                    return DropdownMenuItem(
                      value: u.id,
                      child: Text(
                        u.displayName,
                        overflow: TextOverflow.ellipsis,
                      ),
                    );
                  }).toList(),
                  onChanged: (v) async {
                    if (v == null || v == _selectedUserId) return;
                    final ok = await _confirmAndSwitchUser(v);
                    if (!ok || !mounted) return;
                    setState(() {
                      _commitCurrentUserMidiAuto();
                      _selectedUserId = v;
                      final targetUser = widget.repository.db.users
                          .cast<BandUser?>()
                          .firstWhere(
                            (u) => u?.id == v,
                            orElse: () => null,
                          );
                      if (targetUser != null) {
                        _userPreferredViewMode = targetUser.preferredViewMode;
                      }
                      _loadUserMidiAutoIntoControls(v);
                    });
                  },
                ),
              ),
              const SizedBox(width: 10),
              Expanded(
                flex: 2,
                child: TextField(
                  controller: _defaultDurCtrl,
                  decoration: const InputDecoration(
                    labelText: 'Standard-Songdauer',
                    hintText: '3:15',
                  ),
                ),
              ),
            ],
          ),
          const SizedBox(height: 10),
          Container(
            padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 7),
            decoration: BoxDecoration(
              color: StageColors.bgMain,
              borderRadius: BorderRadius.circular(8),
              border: Border.all(
                color: _userSwitchPinHash.isNotEmpty
                    ? StageColors.green.withValues(alpha: 0.55)
                    : StageColors.border,
              ),
            ),
            child: Wrap(
              spacing: 8,
              runSpacing: 6,
              alignment: WrapAlignment.spaceBetween,
              crossAxisAlignment: WrapCrossAlignment.center,
              children: [
                Row(
                  mainAxisSize: MainAxisSize.min,
                  children: [
                    Icon(
                      _userSwitchPinHash.isNotEmpty
                          ? Icons.lock
                          : Icons.lock_open_outlined,
                      size: 16,
                      color: _userSwitchPinHash.isNotEmpty
                          ? StageColors.green
                          : StageColors.textMuted,
                    ),
                    const SizedBox(width: 6),
                    Text(
                      _userSwitchPinHash.isNotEmpty
                          ? 'Benutzerwechsel-PIN: Aktiv (4-stellig)'
                          : 'Benutzerwechsel-PIN: Aus (optional)',
                      style: TextStyle(
                        fontSize: 12,
                        fontWeight: FontWeight.w600,
                        color: _userSwitchPinHash.isNotEmpty
                            ? StageColors.green
                            : StageColors.textMuted,
                      ),
                    ),
                  ],
                ),
                if (_userSwitchPinHash.isEmpty)
                  OutlinedButton.icon(
                    onPressed: _openSetPinDialog,
                    icon: const Icon(Icons.pin_outlined, size: 15),
                    label: const Text('4-stellige PIN setzen'),
                  )
                else
                  Wrap(
                    spacing: 6,
                    children: [
                      OutlinedButton(
                        onPressed: _openChangePinDialog,
                        child: const Text('Ändern'),
                      ),
                      TextButton(
                        onPressed: _openRemovePinDialog,
                        style: TextButton.styleFrom(
                          foregroundColor: StageColors.red,
                        ),
                        child: const Text('Entfernen'),
                      ),
                    ],
                  ),
              ],
            ),
          ),
          const SizedBox(height: 16),
          Text(
            'Farb- & Darstellungs-Design',
            style: TextStyle(
              fontSize: 13.5,
              fontWeight: FontWeight.w700,
              color: StageColors.cyan,
            ),
          ),
          const SizedBox(height: 8),
          Wrap(
            spacing: 10,
            runSpacing: 10,
            children: kStageDesignThemes.map((design) {
              final selected = design.preset == _selectedTheme;
              return InkWell(
                onTap: () => setState(() => _selectedTheme = design.preset),
                borderRadius: BorderRadius.circular(10),
                child: Container(
                  width: 230,
                  padding: const EdgeInsets.all(10),
                  decoration: BoxDecoration(
                    color: design.bgSurface,
                    borderRadius: BorderRadius.circular(10),
                    border: Border.all(
                      color: selected ? design.cyan : design.border,
                      width: selected ? 2.2 : 1.0,
                    ),
                  ),
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Row(
                        children: [
                          Container(
                            width: 14,
                            height: 14,
                            decoration: BoxDecoration(
                              color: design.cyan,
                              shape: BoxShape.circle,
                            ),
                          ),
                          const SizedBox(width: 4),
                          Container(
                            width: 14,
                            height: 14,
                            decoration: BoxDecoration(
                              color: design.bgMain,
                              shape: BoxShape.circle,
                              border: Border.all(color: design.border),
                            ),
                          ),
                          const SizedBox(width: 4),
                          Container(
                            width: 14,
                            height: 14,
                            decoration: BoxDecoration(
                              color: design.green,
                              shape: BoxShape.circle,
                            ),
                          ),
                          const SizedBox(width: 4),
                          Container(
                            width: 14,
                            height: 14,
                            decoration: BoxDecoration(
                              color: design.amber,
                              shape: BoxShape.circle,
                            ),
                          ),
                          const Spacer(),
                          if (selected)
                            Icon(Icons.check_circle,
                                size: 17, color: design.cyan),
                        ],
                      ),
                      const SizedBox(height: 8),
                      Text(
                        design.name,
                        style: TextStyle(
                          fontWeight: FontWeight.w800,
                          fontSize: 13,
                          color: design.textPrimary,
                        ),
                      ),
                      const SizedBox(height: 2),
                      Text(
                        design.subtitle,
                        maxLines: 2,
                        overflow: TextOverflow.ellipsis,
                        style: TextStyle(
                          fontSize: 11,
                          color: design.textMuted,
                        ),
                      ),
                    ],
                  ),
                ),
              );
            }).toList(),
          ),
          const SizedBox(height: 16),
          Row(
            children: [
              Text(
                'Ansicht (PDF / Text):',
                style: TextStyle(
                  fontSize: 13,
                  fontWeight: FontWeight.w700,
                  color: StageColors.textPrimary,
                ),
              ),
              const SizedBox(width: 12),
              Flexible(
                child: SegmentedButton<ViewMode>(
                  showSelectedIcon: false,
                  segments: const [
                    ButtonSegment(
                      value: ViewMode.document,
                      icon: Icon(Icons.picture_as_pdf_outlined, size: 16),
                      label: Text('PDF / Bild'),
                    ),
                    ButtonSegment(
                      value: ViewMode.reflowText,
                      icon: Icon(Icons.text_fields, size: 16),
                      label: Text('Persönlicher Text'),
                    ),
                  ],
                  selected: {_userPreferredViewMode},
                  onSelectionChanged: (s) {
                    final next = s.first;
                    setState(() => _userPreferredViewMode = next);
                  },
                ),
              ),
            ],
          ),
          const Divider(height: 24),
          Text(
            'Hintergrund ohne Text / Dokument:',
            style: TextStyle(
              fontSize: 13,
              fontWeight: FontWeight.w700,
              color: StageColors.textPrimary,
            ),
          ),
          const SizedBox(height: 8),
          Wrap(
            spacing: 8,
            runSpacing: 8,
            children: EmptySheetBackgroundMode.values.map((mode) {
              final selected = _emptySheetBackground == mode;
              return ChoiceChip(
                label: Text(emptyBackgroundModeLabel(mode)),
                selected: selected,
                selectedColor: StageColors.cyan.withValues(alpha: 0.28),
                onSelected: (_) =>
                    setState(() => _emptySheetBackground = mode),
              );
            }).toList(),
          ),
          const Divider(height: 24),
          Row(
            children: [
              Text(
                'Schriftgröße persönliche Notiz (global):',
                style: TextStyle(
                  fontSize: 13,
                  fontWeight: FontWeight.w700,
                  color: StageColors.textPrimary,
                ),
              ),
              const SizedBox(width: 8),
              Container(
                padding: const EdgeInsets.symmetric(horizontal: 7, vertical: 2),
                decoration: BoxDecoration(
                  color: StageColors.amber.withValues(alpha: 0.18),
                  borderRadius: BorderRadius.circular(8),
                ),
                child: Text(
                  '${_personalNotesFontSizePt.round()} pt',
                  style: TextStyle(
                    fontSize: 12,
                    fontWeight: FontWeight.w800,
                    color: StageColors.amber,
                  ),
                ),
              ),
            ],
          ),
          Slider(
            min: 10,
            max: 32,
            divisions: 22,
            value: _personalNotesFontSizePt.clamp(10.0, 32.0),
            label: '${_personalNotesFontSizePt.round()} pt',
            onChanged: (v) => setState(() => _personalNotesFontSizePt = v),
          ),
          const SizedBox(height: 4),
          Text(
            'Farbschema persönliche Notizen:',
            style: TextStyle(
              fontSize: 12.5,
              fontWeight: FontWeight.w700,
              color: StageColors.textPrimary,
            ),
          ),
          const SizedBox(height: 6),
          Wrap(
            spacing: 6,
            runSpacing: 6,
            children: PersonalNotesColorScheme.values.map((scheme) {
              final pal = personalNotesPaletteFor(scheme);
              final selected = _personalNotesColorScheme == scheme;
              return ChoiceChip(
                label: Text(pal.label),
                selected: selected,
                selectedColor: pal.border.withValues(alpha: 0.30),
                avatar: Container(
                  width: 12,
                  height: 12,
                  decoration: BoxDecoration(
                    color: pal.background,
                    shape: BoxShape.circle,
                    border: Border.all(color: pal.border, width: 1.5),
                  ),
                ),
                onSelected: (_) =>
                    setState(() => _personalNotesColorScheme = scheme),
              );
            }).toList(),
          ),
          const SizedBox(height: 10),
          Builder(
            builder: (_) {
              final pal = personalNotesPaletteFor(_personalNotesColorScheme);
              return Container(
                width: double.infinity,
                padding:
                    const EdgeInsets.symmetric(horizontal: 10, vertical: 8),
                decoration: BoxDecoration(
                  color: pal.background,
                  borderRadius: BorderRadius.circular(8),
                  border: Border.all(color: pal.border),
                ),
                child: Row(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    Icon(
                      Icons.sticky_note_2,
                      size: (_personalNotesFontSizePt + 2).clamp(14.0, 26.0),
                      color: pal.icon,
                    ),
                    const SizedBox(width: 6),
                    Expanded(
                      child: Text(
                        'Beispiel-Notiz: Auftakt 4 Takte auf Hi-Hat, danach Einsatz! (Feld wächst automatisch mit.)',
                        softWrap: true,
                        style: TextStyle(
                          fontSize: _personalNotesFontSizePt,
                          height: 1.25,
                          fontWeight: FontWeight.w600,
                          color: pal.text,
                        ),
                      ),
                    ),
                  ],
                ),
              );
            },
          ),
          const Divider(height: 24),
          Text(
            'Sichtbare Felder in der Setlist (${_userDisplayName(_selectedUserId)}):',
            style: const TextStyle(
              fontSize: 13,
              fontWeight: FontWeight.w700,
            ),
          ),
          const SizedBox(height: 8),
          Wrap(
            spacing: 6,
            runSpacing: 6,
            children: kAllSetlistRowFields.map((field) {
              final activeFields = _fieldsForSelectedUser();
              final isSelected = activeFields.contains(field);
              return FilterChip(
                label: Text(kSetlistRowFieldLabels[field] ?? field),
                selected: isSelected,
                onSelected: (v) => _toggleFieldForSelectedUser(field, v),
              );
            }).toList(),
          ),
        ],
      ),
    );
  }

  // === TAB 2: PARAMETER & STAMMDATEN ===
  Widget _buildParametersTab() {
    final repo = widget.repository;
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        const SizedBox(height: 10),
        Wrap(
          spacing: 6,
          runSpacing: 6,
          crossAxisAlignment: WrapCrossAlignment.center,
          children: [
            ChoiceChip(
              avatar: const Icon(Icons.people_outline, size: 16),
              label: Text('User (${repo.db.users.length})'),
              selected: _paramCategory == _ParamCategory.users,
              onSelected: (_) =>
                  setState(() => _paramCategory = _ParamCategory.users),
            ),
            ChoiceChip(
              avatar: const Icon(Icons.mic_none, size: 16),
              label: Text('Sänger (${repo.db.singers.length})'),
              selected: _paramCategory == _ParamCategory.singers,
              onSelected: (_) =>
                  setState(() => _paramCategory = _ParamCategory.singers),
            ),
            ChoiceChip(
              avatar: const Icon(Icons.music_note, size: 16),
              label: Text('Gitarren (${repo.db.guitars.length})'),
              selected: _paramCategory == _ParamCategory.guitars,
              onSelected: (_) =>
                  setState(() => _paramCategory = _ParamCategory.guitars),
            ),
            ChoiceChip(
              avatar: const Icon(Icons.piano_outlined, size: 16),
              label: Text('Keys (${repo.db.keysOptions.length})'),
              selected: _paramCategory == _ParamCategory.keys,
              onSelected: (_) =>
                  setState(() => _paramCategory = _ParamCategory.keys),
            ),
            ChoiceChip(
              avatar: const Icon(Icons.category_outlined, size: 16),
              label: Text('Genre (${repo.db.genres.length})'),
              selected: _paramCategory == _ParamCategory.genres,
              onSelected: (_) =>
                  setState(() => _paramCategory = _ParamCategory.genres),
            ),
          ],
        ),
        const SizedBox(height: 10),
        const Divider(height: 1),
        Expanded(child: _buildParameterCategoryBody()),
      ],
    );
  }

  Widget _buildParameterCategoryBody() {
    final repo = widget.repository;
    switch (_paramCategory) {
      case _ParamCategory.users:
        final users = repo.db.users;
        return Column(
          children: [
            Padding(
              padding: const EdgeInsets.symmetric(vertical: 8),
              child: Row(
                children: [
                  Text(
                    'Bandmitglieder / Profile',
                    style: TextStyle(
                      fontWeight: FontWeight.w700,
                      color: StageColors.textMuted,
                    ),
                  ),
                  const Spacer(),
                  FilledButton.tonalIcon(
                    onPressed: () => _editUserDialog(),
                    icon: const Icon(Icons.person_add_outlined, size: 16),
                    label: const Text('User hinzufügen'),
                  ),
                ],
              ),
            ),
            Expanded(
              child: ListView.separated(
                itemCount: users.length,
                separatorBuilder: (_, _) => const Divider(height: 1),
                itemBuilder: (_, i) {
                  final u = users[i];
                  return ListTile(
                    dense: true,
                    leading: CircleAvatar(
                      radius: 14,
                      backgroundColor: StageColors.cyan.withValues(alpha: 0.2),
                      child: Text(
                        u.displayName.isNotEmpty
                            ? u.displayName[0].toUpperCase()
                            : '?',
                        style: TextStyle(
                          fontSize: 12,
                          fontWeight: FontWeight.w800,
                          color: StageColors.cyan,
                        ),
                      ),
                    ),
                    title: Text(
                      u.displayName,
                      style: const TextStyle(fontWeight: FontWeight.w700),
                    ),
                    subtitle: Text(
                      '${u.preferredViewMode == ViewMode.reflowText ? 'Reflow-Text' : 'PDF/Bild'}'
                      ' • ${contrastColorsFor(u.contrastPreset).label}'
                      ' • ${u.defaultFontSizePt.round()} pt',
                      style: const TextStyle(fontSize: 11.5),
                    ),
                    trailing: Row(
                      mainAxisSize: MainAxisSize.min,
                      children: [
                        IconButton(
                          tooltip: 'Bearbeiten',
                          icon: const Icon(Icons.edit_outlined, size: 18),
                          onPressed: () => _editUserDialog(existing: u),
                        ),
                        IconButton(
                          tooltip: 'Löschen',
                          icon: Icon(
                            Icons.delete_outline,
                            size: 18,
                            color: users.length > 1
                                ? StageColors.red
                                : StageColors.textMuted,
                          ),
                          onPressed: users.length > 1
                              ? () async {
                                  if (await _confirmDelete(
                                    'Benutzer löschen?',
                                    '"${u.displayName}" wird aus der Benutzerliste entfernt.',
                                  )) {
                                    await repo.deleteUser(u.id);
                                    if (mounted) setState(() {});
                                  }
                                }
                              : null,
                        ),
                      ],
                    ),
                  );
                },
              ),
            ),
          ],
        );

      case _ParamCategory.singers:
        return _buildNamedColorList(
          heading: 'Sänger & Farbcodierung',
          addLabel: 'Sänger hinzufügen',
          itemLabel: 'Sänger',
          items: repo.db.singers,
          onCommit: (next) => repo.replaceParameterLists(singers: next),
          onReset: () =>
              repo.replaceParameterLists(singers: defaultSingerOptions()),
        );

      case _ParamCategory.guitars:
        return _buildNamedColorList(
          heading: 'Gitarren & Farbcodierung',
          addLabel: 'Gitarre hinzufügen',
          itemLabel: 'Gitarre',
          items: repo.db.guitars,
          onCommit: (next) => repo.replaceParameterLists(guitars: next),
          onReset: () =>
              repo.replaceParameterLists(guitars: defaultGuitarOptions()),
        );

      case _ParamCategory.keys:
        return _buildNamedColorList(
          heading: 'Keys-Sounds / Instrumente',
          addLabel: 'Keys-Eintrag hinzufügen',
          itemLabel: 'Keys-Eintrag',
          items: repo.db.keysOptions,
          onCommit: (next) => repo.replaceParameterLists(keysOptions: next),
          onReset: () =>
              repo.replaceParameterLists(keysOptions: defaultKeysOptions()),
        );

      case _ParamCategory.genres:
        return _buildNamedColorList(
          heading: 'Genres / Musikstile',
          addLabel: 'Genre hinzufügen',
          itemLabel: 'Genre',
          items: repo.db.genres,
          onCommit: (next) => repo.replaceParameterLists(genres: next),
          onReset: () =>
              repo.replaceParameterLists(genres: defaultGenreOptions()),
        );
    }
  }

  Widget _buildNamedColorList({
    required String heading,
    required String addLabel,
    required String itemLabel,
    required List<NamedColorOption> items,
    required Future<void> Function(List<NamedColorOption>) onCommit,
    required Future<void> Function() onReset,
  }) {
    return Column(
      children: [
        Padding(
          padding: const EdgeInsets.symmetric(vertical: 8),
          child: Row(
            children: [
              Text(
                heading,
                style: TextStyle(
                  fontWeight: FontWeight.w700,
                  color: StageColors.textMuted,
                ),
              ),
              const Spacer(),
              TextButton(
                onPressed: () async {
                  await onReset();
                  if (mounted) setState(() {});
                },
                child: const Text('Standard'),
              ),
              const SizedBox(width: 6),
              FilledButton.tonalIcon(
                onPressed: () => _editNamedColorOptionDialog(
                  title: itemLabel,
                  targetList: items,
                  onCommit: onCommit,
                ),
                icon: const Icon(Icons.add, size: 16),
                label: Text(addLabel),
              ),
            ],
          ),
        ),
        Expanded(
          child: ListView.separated(
            itemCount: items.length,
            separatorBuilder: (_, _) => const Divider(height: 1),
            itemBuilder: (_, i) {
              final opt = items[i];
              final c = Color(opt.colorValue);
              return ListTile(
                dense: true,
                leading: Container(
                  width: 22,
                  height: 22,
                  decoration: BoxDecoration(
                    color: c,
                    shape: BoxShape.circle,
                    border: Border.all(
                      color: StageColors.textPrimary.withValues(alpha: 0.35),
                    ),
                  ),
                ),
                title: Text(
                  opt.name,
                  style: const TextStyle(fontWeight: FontWeight.w700),
                ),
                subtitle: opt.aliases.isNotEmpty
                    ? Text(
                        'Aliase: ${opt.aliases.join(', ')}',
                        style: const TextStyle(fontSize: 11.5),
                      )
                    : null,
                trailing: Row(
                  mainAxisSize: MainAxisSize.min,
                  children: [
                    IconButton(
                      icon: const Icon(Icons.arrow_upward, size: 16),
                      onPressed: i > 0
                          ? () async {
                              final next = items.map((e) => e.copy()).toList();
                              final moved = next.removeAt(i);
                              next.insert(i - 1, moved);
                              await onCommit(next);
                              if (mounted) setState(() {});
                            }
                          : null,
                    ),
                    IconButton(
                      icon: const Icon(Icons.arrow_downward, size: 16),
                      onPressed: i < items.length - 1
                          ? () async {
                              final next = items.map((e) => e.copy()).toList();
                              final moved = next.removeAt(i);
                              next.insert(i + 1, moved);
                              await onCommit(next);
                              if (mounted) setState(() {});
                            }
                          : null,
                    ),
                    IconButton(
                      tooltip: 'Bearbeiten',
                      icon: const Icon(Icons.edit_outlined, size: 18),
                      onPressed: () => _editNamedColorOptionDialog(
                        title: itemLabel,
                        targetList: items,
                        onCommit: onCommit,
                        existing: opt,
                      ),
                    ),
                    IconButton(
                      tooltip: 'Löschen',
                      icon: Icon(
                        Icons.delete_outline,
                        size: 18,
                        color: StageColors.red,
                      ),
                      onPressed: () async {
                        if (await _confirmDelete(
                          '$itemLabel löschen?',
                          '"${opt.name}" wird entfernt.',
                        )) {
                          final next = items
                              .where((e) => e.id != opt.id)
                              .map((e) => e.copy())
                              .toList();
                          await onCommit(next);
                          if (mounted) setState(() {});
                        }
                      },
                    ),
                  ],
                ),
              );
            },
          ),
        ),
      ],
    );
  }

  // === TAB 3: STAGEPLAYER & WLAN ===
  Widget _buildNetworkTab() {
    return SingleChildScrollView(
      padding: const EdgeInsets.only(top: 12, right: 4),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          TextField(
            controller: _deviceCtrl,
            decoration: const InputDecoration(
              labelText: 'Gerätename im Bühnen-WLAN',
            ),
          ),
          const SizedBox(height: 10),
          TextField(
            controller: _hostCtrl,
            decoration: const InputDecoration(
              labelText: 'StagePlayer Pro IP / Hostname',
              hintText: '127.0.0.1 oder 192.168.1.10',
            ),
          ),
          const SizedBox(height: 10),
          Row(
            children: [
              Expanded(
                child: TextField(
                  controller: _oscPortCtrl,
                  keyboardType: TextInputType.number,
                  decoration: const InputDecoration(
                    labelText: 'OSC-Port (UDP)',
                  ),
                ),
              ),
              const SizedBox(width: 8),
              Expanded(
                child: TextField(
                  controller: _webPortCtrl,
                  keyboardType: TextInputType.number,
                  decoration: const InputDecoration(
                    labelText: 'Web/WS-Port',
                  ),
                ),
              ),
              const SizedBox(width: 8),
              Expanded(
                child: TextField(
                  controller: _lanPortCtrl,
                  keyboardType: TextInputType.number,
                  decoration: const InputDecoration(
                    labelText: 'LAN-Broadcast',
                  ),
                ),
              ),
            ],
          ),
          const SizedBox(height: 8),
          SwitchListTile(
            contentPadding: EdgeInsets.zero,
            title: const Text('OSC an StagePlayer Pro senden (nur als Master)'),
            value: _sendOscWhenMaster,
            onChanged: (v) => setState(() => _sendOscWhenMaster = v),
          ),
          const SizedBox(height: 6),
          Wrap(
            spacing: 8,
            runSpacing: 6,
            children: [
              OutlinedButton.icon(
                onPressed: _testing ? null : _testConnection,
                icon: const Icon(Icons.wifi_find, size: 17),
                label: Text(
                  _testing ? 'Prüfe...' : 'Test StagePlayer (/api/state)',
                ),
              ),
              OutlinedButton.icon(
                onPressed: _sendTestOsc,
                icon: const Icon(Icons.send, size: 17),
                label: const Text('Test OSC senden'),
              ),
            ],
          ),
          if (_testResult != null) ...[
            const SizedBox(height: 10),
            Container(
              padding: const EdgeInsets.all(10),
              decoration: BoxDecoration(
                color: (_testOk ? StageColors.green : StageColors.red)
                    .withValues(alpha: 0.14),
                borderRadius: BorderRadius.circular(8),
                border: Border.all(
                  color: (_testOk ? StageColors.green : StageColors.red)
                      .withValues(alpha: 0.45),
                ),
              ),
              child: Text(
                _testResult!,
                style: TextStyle(
                  fontSize: 12,
                  color: _testOk ? StageColors.green : StageColors.red,
                ),
              ),
            ),
          ],
        ],
      ),
    );
  }

  // === TAB 4: MIDI-IN & AUTOMATIK ===
  Widget _buildMidiAutoTab() {
    final portItems = <String>['*ALL*', ..._availablePorts];
    if (!portItems.contains(_midiCfg.portName)) {
      portItems.add(_midiCfg.portName);
    }

    return SingleChildScrollView(
      padding: const EdgeInsets.only(top: 12, right: 4),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          SwitchListTile(
            contentPadding: EdgeInsets.zero,
            title: const Text(
              'Eigene MIDI-Presets bei Songwechsel automatisch senden',
            ),
            subtitle: Text(
              'Sendet die MIDI-Blöcke des aktiven Users an lokale CoreMIDI-/CME-WIDI-Ausgänge (${_availableOutputPorts.length} Port(s) erkannt)',
              style: TextStyle(fontSize: 11.5, color: StageColors.textMuted),
            ),
            value: _sendMidiOnSongSelect,
            onChanged: (v) => setState(() => _sendMidiOnSongSelect = v),
          ),
          Wrap(
            spacing: 8,
            runSpacing: 6,
            children: [
              FilledButton.tonalIcon(
                onPressed: _openBluetoothMidi,
                icon: const Icon(Icons.bluetooth_audio, size: 16),
                label: const Text('Bluetooth-MIDI (CME WIDI) koppeln'),
              ),
              OutlinedButton.icon(
                onPressed: _refreshPorts,
                icon: const Icon(Icons.refresh, size: 16),
                label: Text(
                  'Ports aktualisieren (${_availablePorts.length} In / ${_availableOutputPorts.length} Out)',
                ),
              ),
            ],
          ),
          if (_bleStatus != null)
            Padding(
              padding: const EdgeInsets.only(top: 6),
              child: Text(
                _bleStatus!,
                style: TextStyle(fontSize: 11.5, color: StageColors.cyan),
              ),
            ),
          const Divider(height: 18),
          Container(
            padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 7),
            margin: const EdgeInsets.only(bottom: 4),
            decoration: BoxDecoration(
              color: StageColors.cyan.withValues(alpha: 0.12),
              borderRadius: BorderRadius.circular(8),
              border: Border.all(
                color: StageColors.cyan.withValues(alpha: 0.40),
              ),
            ),
            child: Row(
              children: [
                Icon(Icons.person_outline, size: 17, color: StageColors.cyan),
                const SizedBox(width: 7),
                Expanded(
                  child: Text(
                    'Setlist ein-/ausklappen — Benutzer: ${_userDisplayName(_selectedUserId)}',
                    style: TextStyle(
                      fontSize: 12.5,
                      fontWeight: FontWeight.w700,
                      color: StageColors.textPrimary,
                    ),
                  ),
                ),
              ],
            ),
          ),
          SwitchListTile(
            contentPadding: EdgeInsets.zero,
            title: Text(
              'Setlist bei StagePlayer-Play automatisch ein-/ausklappen (${_userDisplayName(_selectedUserId)})',
            ),
            subtitle: Text(
              'Play → Setlist ausblenden • Stop → Setlist wieder einblenden (nur für ${_userDisplayName(_selectedUserId)})',
              style: TextStyle(fontSize: 11.5, color: StageColors.textMuted),
            ),
            value: _autoSidebarOnPlay,
            onChanged: (v) => setState(() => _autoSidebarOnPlay = v),
          ),
          const Divider(height: 16),
          SwitchListTile(
            contentPadding: EdgeInsets.zero,
            title: Text(
              'Setlist ein-/ausklappen per MIDI-In (${_userDisplayName(_selectedUserId)})',
            ),
            value: _midiCfg.enabled,
            onChanged: (v) => setState(() => _midiCfg.enabled = v),
          ),
          Row(
            children: [
              Expanded(
                child: DropdownButtonFormField<String>(
                  initialValue: _midiCfg.portName,
                  isExpanded: true,
                  decoration: const InputDecoration(
                    labelText: 'MIDI-Eingangsport',
                  ),
                  items: portItems.map((name) {
                    return DropdownMenuItem(
                      value: name,
                      child: Text(
                        name == '*ALL*' ? 'Alle MIDI-Eingänge' : name,
                        overflow: TextOverflow.ellipsis,
                      ),
                    );
                  }).toList(),
                  onChanged: (v) {
                    if (v != null) setState(() => _midiCfg.portName = v);
                  },
                ),
              ),
              const SizedBox(width: 6),
              IconButton(
                tooltip: 'MIDI-Ports neu suchen',
                icon: const Icon(Icons.refresh),
                onPressed: _refreshPorts,
              ),
            ],
          ),
          if (_availablePorts.isEmpty)
            Padding(
              padding: const EdgeInsets.only(top: 4),
              child: Text(
                'Kein lokaler MIDI-Eingangsport gefunden — USB-MIDI oder Bluetooth-MIDI (CME WIDI) verbinden und aktualisieren.',
                style: TextStyle(fontSize: 11, color: StageColors.textMuted),
              ),
            ),
          const SizedBox(height: 10),
          Row(
            children: [
              Expanded(
                flex: 2,
                child: DropdownButtonFormField<MidiInTriggerType>(
                  initialValue: _midiCfg.triggerType,
                  decoration: const InputDecoration(labelText: 'Typ'),
                  items: const [
                    DropdownMenuItem(
                      value: MidiInTriggerType.controlChange,
                      child: Text('CC'),
                    ),
                    DropdownMenuItem(
                      value: MidiInTriggerType.noteOn,
                      child: Text('Note On'),
                    ),
                    DropdownMenuItem(
                      value: MidiInTriggerType.programChange,
                      child: Text('PC'),
                    ),
                  ],
                  onChanged: (v) {
                    if (v != null) setState(() => _midiCfg.triggerType = v);
                  },
                ),
              ),
              const SizedBox(width: 6),
              Expanded(
                flex: 2,
                child: DropdownButtonFormField<int>(
                  initialValue: _midiCfg.channel.clamp(0, 16),
                  decoration: const InputDecoration(labelText: 'Kanal'),
                  items: [
                    const DropdownMenuItem(value: 0, child: Text('Alle')),
                    ...List.generate(
                      16,
                      (i) => DropdownMenuItem(
                        value: i + 1,
                        child: Text('Ch ${i + 1}'),
                      ),
                    ),
                  ],
                  onChanged: (v) {
                    if (v != null) setState(() => _midiCfg.channel = v);
                  },
                ),
              ),
              const SizedBox(width: 6),
              Expanded(
                child: TextField(
                  controller: _midiNumCtrl,
                  keyboardType: TextInputType.number,
                  decoration: const InputDecoration(labelText: 'Nr.'),
                ),
              ),
              if (_midiCfg.triggerType != MidiInTriggerType.programChange) ...[
                const SizedBox(width: 6),
                Expanded(
                  child: TextField(
                    controller: _midiMinValCtrl,
                    keyboardType: TextInputType.number,
                    decoration: const InputDecoration(labelText: 'Min.'),
                  ),
                ),
              ],
            ],
          ),
          const SizedBox(height: 10),
          Wrap(
            spacing: 8,
            runSpacing: 6,
            crossAxisAlignment: WrapCrossAlignment.center,
            children: [
              FilledButton.tonalIcon(
                onPressed: () => _toggleMidiLearn(_MidiLearnTarget.sidebar),
                icon: Icon(
                  _learnTarget == _MidiLearnTarget.sidebar
                      ? Icons.hearing
                      : Icons.fiber_manual_record,
                  size: 16,
                  color: _learnTarget == _MidiLearnTarget.sidebar
                      ? StageColors.amber
                      : StageColors.red,
                ),
                label: Text(
                  _learnTarget == _MidiLearnTarget.sidebar
                      ? 'Warte auf MIDI...'
                      : 'MIDI Learn',
                ),
              ),
              OutlinedButton.icon(
                onPressed: () => widget.midiInputService.triggerTestToggle(),
                icon: const Icon(Icons.swap_horiz, size: 16),
                label: const Text('Toggle testen'),
              ),
            ],
          ),
          const Divider(height: 22),
          Text(
            'MIDI-/Pedal-Blättern (${_userDisplayName(_selectedUserId)})',
            style: TextStyle(
              fontSize: 13,
              fontWeight: FontWeight.w700,
              color: StageColors.cyan,
            ),
          ),
          const SizedBox(height: 4),
          Text(
            'Bluetooth-Pedale im Tastaturmodus (PageUp/PageDown, Pfeiltasten, Leertaste) funktionieren automatisch.',
            style: TextStyle(fontSize: 11.5, color: StageColors.textMuted),
          ),
          const SizedBox(height: 6),
          _buildCompactMidiTriggerRow(
            title: 'Nächste Seite / Weiter scrollen',
            cfg: _midiPageNextCfg,
            numCtrl: _midiNextNumCtrl,
            minValCtrl: _midiNextMinValCtrl,
            target: _MidiLearnTarget.pageNext,
            portItems: portItems,
            onTest: () => widget.midiInputService.triggerTestPageNext(),
          ),
          const SizedBox(height: 8),
          _buildCompactMidiTriggerRow(
            title: 'Vorherige Seite / Zurück scrollen',
            cfg: _midiPagePrevCfg,
            numCtrl: _midiPrevNumCtrl,
            minValCtrl: _midiPrevMinValCtrl,
            target: _MidiLearnTarget.pagePrev,
            portItems: portItems,
            onTest: () => widget.midiInputService.triggerTestPagePrev(),
          ),
          if (_lastMidiText != null)
            Padding(
              padding: const EdgeInsets.only(top: 8),
              child: Text(
                'Zuletzt empfangen: $_lastMidiText',
                style: TextStyle(fontSize: 11.5, color: StageColors.textMuted),
              ),
            ),
        ],
      ),
    );
  }

  Widget _buildCompactMidiTriggerRow({
    required String title,
    required MidiSidebarTriggerConfig cfg,
    required TextEditingController numCtrl,
    required TextEditingController minValCtrl,
    required _MidiLearnTarget target,
    required List<String> portItems,
    required VoidCallback onTest,
  }) {
    final isLearning = _learnTarget == target;
    return Container(
      padding: const EdgeInsets.all(10),
      decoration: BoxDecoration(
        color: StageColors.bgMain,
        borderRadius: BorderRadius.circular(8),
        border: Border.all(
          color: cfg.enabled
              ? StageColors.cyan.withValues(alpha: 0.5)
              : StageColors.border,
        ),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          SwitchListTile(
            dense: true,
            contentPadding: EdgeInsets.zero,
            title: Text(
              title,
              style: const TextStyle(fontWeight: FontWeight.w700, fontSize: 13),
            ),
            value: cfg.enabled,
            onChanged: (v) => setState(() => cfg.enabled = v),
          ),
          if (cfg.enabled) ...[
            const SizedBox(height: 6),
            DropdownButtonFormField<String>(
              initialValue:
                  portItems.contains(cfg.portName) ? cfg.portName : '*ALL*',
              isExpanded: true,
              decoration: const InputDecoration(
                labelText: 'MIDI-Eingangsport',
                isDense: true,
              ),
              items: portItems
                  .map((name) => DropdownMenuItem(
                        value: name,
                        child: Text(
                          name == '*ALL*' ? 'Alle MIDI-Eingänge' : name,
                          overflow: TextOverflow.ellipsis,
                        ),
                      ))
                  .toList(),
              onChanged: (v) {
                if (v != null) setState(() => cfg.portName = v);
              },
            ),
            const SizedBox(height: 8),
            Row(
              children: [
                Expanded(
                  flex: 2,
                  child: DropdownButtonFormField<MidiInTriggerType>(
                    initialValue: cfg.triggerType,
                    decoration: const InputDecoration(
                      labelText: 'Typ',
                      isDense: true,
                    ),
                    items: const [
                      DropdownMenuItem(
                        value: MidiInTriggerType.controlChange,
                        child: Text('CC'),
                      ),
                      DropdownMenuItem(
                        value: MidiInTriggerType.noteOn,
                        child: Text('Note On'),
                      ),
                      DropdownMenuItem(
                        value: MidiInTriggerType.programChange,
                        child: Text('PC'),
                      ),
                    ],
                    onChanged: (v) {
                      if (v != null) setState(() => cfg.triggerType = v);
                    },
                  ),
                ),
                const SizedBox(width: 6),
                Expanded(
                  flex: 2,
                  child: DropdownButtonFormField<int>(
                    initialValue: cfg.channel.clamp(0, 16),
                    decoration: const InputDecoration(
                      labelText: 'Kanal',
                      isDense: true,
                    ),
                    items: [
                      const DropdownMenuItem(value: 0, child: Text('Alle')),
                      ...List.generate(
                        16,
                        (i) => DropdownMenuItem(
                          value: i + 1,
                          child: Text('Ch ${i + 1}'),
                        ),
                      ),
                    ],
                    onChanged: (v) {
                      if (v != null) setState(() => cfg.channel = v);
                    },
                  ),
                ),
                const SizedBox(width: 6),
                Expanded(
                  child: TextField(
                    controller: numCtrl,
                    keyboardType: TextInputType.number,
                    decoration: const InputDecoration(
                      labelText: 'Nr.',
                      isDense: true,
                    ),
                  ),
                ),
                if (cfg.triggerType != MidiInTriggerType.programChange) ...[
                  const SizedBox(width: 6),
                  Expanded(
                    child: TextField(
                      controller: minValCtrl,
                      keyboardType: TextInputType.number,
                      decoration: const InputDecoration(
                        labelText: 'Min.',
                        isDense: true,
                      ),
                    ),
                  ),
                ],
              ],
            ),
            const SizedBox(height: 8),
            Wrap(
              spacing: 8,
              runSpacing: 6,
              children: [
                FilledButton.tonalIcon(
                  onPressed: () => _toggleMidiLearn(target),
                  icon: Icon(
                    isLearning ? Icons.hearing : Icons.fiber_manual_record,
                    size: 15,
                    color: isLearning ? StageColors.amber : StageColors.red,
                  ),
                  label: Text(
                    isLearning ? 'Warte auf MIDI...' : 'MIDI Learn',
                  ),
                ),
                OutlinedButton.icon(
                  onPressed: onTest,
                  icon: const Icon(Icons.play_arrow, size: 15),
                  label: const Text('Testen'),
                ),
              ],
            ),
          ],
        ],
      ),
    );
  }

  Future<void> _saveBackupToAppFolder() async {
    setState(() {
      _backupBusy = true;
      _backupStatus = 'Lokales Backup wird erstellt...';
      _backupStatusOk = true;
    });
    try {
      final file =
          await LocalBackupService.saveBackupToLocalFolder(widget.repository);
      final sizeBytes = await file.length();
      final mb = (sizeBytes / (1024 * 1024)).toStringAsFixed(1);
      await _refreshLocalBackups();
      if (mounted) {
        setState(() {
          _backupBusy = false;
          _backupStatus =
              'Gesichert im App-Ordner ($mb MB): ${p.basename(file.path)}'
              '${!kIsWeb && Platform.isIOS ? '\n(Dateien-App → Auf meinem iPad → Stagebook → StageBook_Backups)' : ''}';
          _backupStatusOk = true;
        });
      }
    } catch (e) {
      if (mounted) {
        setState(() {
          _backupBusy = false;
          _backupStatus = 'Fehler beim lokalen Backup: $e';
          _backupStatusOk = false;
        });
      }
    }
  }

  Future<void> _exportLocalBackup() async {
    setState(() {
      _backupBusy = true;
      _backupStatus = 'Backup-Archiv wird erstellt...';
      _backupStatusOk = true;
    });
    try {
      final bytes = await LocalBackupService.buildBackupBytes(widget.repository);
      final fileName = LocalBackupService.suggestedFileName();
      final isDarwin = !kIsWeb && (Platform.isIOS || Platform.isMacOS);
      final savedUri = await FilePicker.saveFile(
        dialogTitle: 'StageBook-Backup speichern',
        fileName: fileName,
        type: FileType.custom,
        allowedExtensions: isDarwin ? null : const ['stagebook', 'zip'],
        bytes: bytes,
      );
      if (savedUri == null) {
        if (mounted) {
          setState(() {
            _backupBusy = false;
            _backupStatus = 'Backup-Export abgebrochen.';
            _backupStatusOk = true;
          });
        }
        return;
      }
      final displayPath =
          savedUri.scheme == 'file' ? savedUri.toFilePath() : savedUri.toString();
      // IMPORTANT: On iOS & macOS, `file_picker_darwin` already writes/exports
      // the bytes natively within the security scope. Touching `displayPath`
      // from Dart afterwards throws "Operation not permitted" on iPadOS!
      if (!isDarwin && savedUri.scheme == 'file') {
        final outFile = File(displayPath);
        if (!await outFile.exists() || await outFile.length() == 0) {
          await outFile.writeAsBytes(bytes, flush: true);
        }
      }
      final mb = (bytes.length / (1024 * 1024)).toStringAsFixed(1);
      if (mounted) {
        setState(() {
          _backupBusy = false;
          _backupStatus = 'Backup exportiert ($mb MB): ${p.basename(displayPath)}';
          _backupStatusOk = true;
        });
      }
    } catch (e) {
      if (mounted) {
        setState(() {
          _backupBusy = false;
          _backupStatus =
              'Fehler beim Export: $e\nTipp: Nutze „Im App-Ordner sichern“ (funktioniert immer ohne Ordner-Freigabe).';
          _backupStatusOk = false;
        });
      }
    }
  }

  Future<void> _restoreFromSpecificFile(File file, String displayName) async {
    final confirm = await showDialog<bool>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: const Text('Backup wiederherstellen?'),
        content: Text(
          'Die aktuelle lokale Datenbank wird durch "$displayName" ersetzt.\n'
          'Dokumente aus dem Archiv werden in den lokalen StageBook-Speicher kopiert.',
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.pop(ctx, false),
            child: const Text('Abbrechen'),
          ),
          FilledButton(
            onPressed: () => Navigator.pop(ctx, true),
            style: FilledButton.styleFrom(backgroundColor: StageColors.amber),
            child: const Text('Wiederherstellen'),
          ),
        ],
      ),
    );
    if (confirm != true) return;

    setState(() {
      _backupBusy = true;
      _backupStatus = 'Backup wird wiederhergestellt...';
      _backupStatusOk = true;
    });
    try {
      final report = await LocalBackupService.restoreFromFile(
        file,
        widget.repository,
      );
      if (mounted) {
        setState(() {
          _backupBusy = false;
          _selectedTheme = widget.repository.db.settings.themePreset;
          _emptySheetBackground =
              widget.repository.db.settings.emptySheetBackground;
          _personalNotesFontSizePt = widget
              .repository.db.settings.personalNotesFontSizePt
              .clamp(10.0, 32.0);
          _personalNotesColorScheme =
              widget.repository.db.settings.personalNotesColorScheme;
          _userSwitchPinHash = widget.repository.db.settings.userSwitchPinHash;
          _userSwitchRecoveryHash =
              widget.repository.db.settings.userSwitchRecoveryHash;
          _workingUserAutoSidebarOnPlay = Map<String, bool>.from(
            widget.repository.db.settings.userAutoSidebarOnStagePlayerPlay,
          );
          _workingUserMidiSidebarToggle = {
            for (final entry in widget
                .repository.db.settings.userMidiSidebarToggle.entries)
              entry.key: entry.value.copy(),
          };
          _loadUserMidiAutoIntoControls(_selectedUserId);
          _backupStatus =
              'Wiederhergestellt: ${report.songCount} Songs, ${report.setlistCount} Setlists, '
              '${report.restoredAssetCount} Datei(en), ${report.midiPresetCount} MIDI/OSC-Presets.';
          _backupStatusOk = true;
        });
      }
    } catch (e) {
      if (mounted) {
        setState(() {
          _backupBusy = false;
          _backupStatus = 'Wiederherstellung fehlgeschlagen: $e';
          _backupStatusOk = false;
        });
      }
    }
  }

  Future<void> _restoreLocalBackup() async {
    // On iOS/Android use FileType.any because `.stagebook` is a custom extension
    // without a system UTType; we validate the extension in Dart right after.
    final isMobile = !kIsWeb && (Platform.isIOS || Platform.isAndroid);
    final picked = await FilePicker.pickFiles(
      dialogTitle: 'StageBook-Backup (.stagebook / .zip) wählen',
      type: isMobile ? FileType.any : FileType.custom,
      allowedExtensions: isMobile ? null : const ['stagebook', 'zip'],
    );
    if (picked.isEmpty) return;
    final pf = picked.first;
    final path = pf.path;
    if (path == null || path.isEmpty) return;
    final lowerName = pf.name.toLowerCase();
    if (!lowerName.endsWith('.stagebook') && !lowerName.endsWith('.zip')) {
      if (mounted) {
        setState(() {
          _backupStatus =
              'Bitte eine .stagebook- oder .zip-Backup-Datei auswählen.';
          _backupStatusOk = false;
        });
      }
      return;
    }
    if (!mounted) return;
    await _restoreFromSpecificFile(File(path), pf.name);
  }

  Future<void> _applyCloudConfigToRepo() async {
    final cfg = CloudSyncConfig(
      enabled: _cloudSyncEnabled,
      supabaseUrl: _sbUrlCtrl.text.trim(),
      supabaseAnonKey: _sbAnonKeyCtrl.text.trim(),
      workspaceId: _sbWorkspaceCtrl.text.trim().isEmpty
          ? 'sound-celebration'
          : _sbWorkspaceCtrl.text.trim(),
      userEmail: _sbEmailCtrl.text.trim(),
      autoSyncOnStart: _cloudAutoSyncOnStart,
      lastSyncedAt: widget.repository.db.settings.cloudSync.lastSyncedAt,
    );
    widget.repository.db.settings.cloudSync = cfg;
    await widget.repository.save();
    widget.cloudSyncService?.configureFromSettings();
  }

  String _formatSyncTimestamp(DateTime? dt) {
    if (dt == null) return 'Noch nie';
    final l = dt.toLocal();
    return '${l.day.toString().padLeft(2, '0')}.${l.month.toString().padLeft(2, '0')}.${l.year} '
        '${l.hour.toString().padLeft(2, '0')}:${l.minute.toString().padLeft(2, '0')}';
  }

  Widget _buildCloudSyncCard() {
    final sync = widget.cloudSyncService;
    Widget buildContent() {
      final signedIn = sync?.isSignedIn ?? false;
      final syncing = _cloudBusy || (sync?.isSyncing ?? false);
      final progress = sync?.progress;
      final historyCount = sync?.history.length ?? 0;
      final lastEntry =
          (sync != null && sync.history.isNotEmpty) ? sync.history.first : null;
      final lastSynced = widget.repository.db.settings.cloudSync.lastSyncedAt;

      return Container(
        padding: const EdgeInsets.all(14),
        decoration: BoxDecoration(
          color: StageColors.bgMain,
          borderRadius: BorderRadius.circular(10),
          border: Border.all(
            color: signedIn
                ? StageColors.green.withValues(alpha: 0.55)
                : StageColors.border,
          ),
        ),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Row(
              children: [
                Icon(
                  signedIn
                      ? Icons.cloud_done_outlined
                      : Icons.cloud_sync_outlined,
                  color: signedIn ? StageColors.green : StageColors.cyan,
                ),
                const SizedBox(width: 8),
                const Expanded(
                  child: Text(
                    'Cloud-Sync (Supabase EU Frankfurt)',
                    style:
                        TextStyle(fontWeight: FontWeight.w800, fontSize: 14.5),
                  ),
                ),
                Container(
                  padding:
                      const EdgeInsets.symmetric(horizontal: 7, vertical: 2),
                  decoration: BoxDecoration(
                    color: (syncing
                            ? StageColors.cyan
                            : (signedIn
                                ? StageColors.green
                                : StageColors.textMuted))
                        .withValues(alpha: 0.16),
                    borderRadius: BorderRadius.circular(6),
                  ),
                  child: Text(
                    syncing
                        ? 'SYNCT…'
                        : (signedIn ? 'VERBUNDEN' : 'OFFLINE'),
                    style: TextStyle(
                      fontSize: 10,
                      fontWeight: FontWeight.w800,
                      color: syncing
                          ? StageColors.cyan
                          : (signedIn
                              ? StageColors.green
                              : StageColors.textMuted),
                    ),
                  ),
                ),
              ],
            ),
            const SizedBox(height: 6),
            Text(
              'Offline-first Delta-Sync mit SHA-256-Deduplizierung und automatischen Konfliktkopien. '
              'Letzter Sync: ${_formatSyncTimestamp(lastSynced)}',
              style: TextStyle(fontSize: 12, color: StageColors.textMuted),
            ),
            if (sync != null && sync.isSyncing && progress != null) ...[
              const SizedBox(height: 10),
              Container(
                width: double.infinity,
                padding: const EdgeInsets.all(10),
                decoration: BoxDecoration(
                  color: StageColors.bgSurface,
                  borderRadius: BorderRadius.circular(8),
                  border: Border.all(
                    color: StageColors.cyan.withValues(alpha: 0.6),
                  ),
                ),
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.stretch,
                  children: [
                    Row(
                      children: [
                        SizedBox(
                          width: 14,
                          height: 14,
                          child: CircularProgressIndicator(
                            strokeWidth: 2,
                            color: StageColors.cyan,
                          ),
                        ),
                        const SizedBox(width: 8),
                        Expanded(
                          child: Text(
                            progress.phase,
                            style: TextStyle(
                              fontSize: 12.5,
                              fontWeight: FontWeight.w700,
                              color: StageColors.cyan,
                            ),
                          ),
                        ),
                        if (progress.fraction != null)
                          Text(
                            '${(progress.fraction!.clamp(0.0, 1.0) * 100).round()} %',
                            style: TextStyle(
                              fontSize: 12,
                              fontWeight: FontWeight.w800,
                              color: StageColors.cyan,
                              fontFeatures: const [
                                FontFeature.tabularFigures(),
                              ],
                            ),
                          ),
                      ],
                    ),
                    const SizedBox(height: 7),
                    ClipRRect(
                      borderRadius: BorderRadius.circular(6),
                      child: LinearProgressIndicator(
                        value: progress.fraction,
                        minHeight: 7,
                        backgroundColor: StageColors.bgElevated,
                        valueColor:
                            AlwaysStoppedAnimation<Color>(StageColors.cyan),
                      ),
                    ),
                    if (progress.total > 0 || progress.detail.isNotEmpty) ...[
                      const SizedBox(height: 5),
                      Text(
                        [
                          if (progress.total > 0)
                            '${progress.current}/${progress.total}',
                          if (progress.detail.isNotEmpty) progress.detail,
                        ].join(' • '),
                        maxLines: 1,
                        overflow: TextOverflow.ellipsis,
                        style: TextStyle(
                          fontSize: 11.5,
                          color: StageColors.textMuted,
                        ),
                      ),
                    ],
                  ],
                ),
              ),
            ],
            const SizedBox(height: 8),
            Wrap(
              spacing: 12,
              runSpacing: 4,
              children: [
                Row(
                  mainAxisSize: MainAxisSize.min,
                  children: [
                    Switch(
                      value: _cloudSyncEnabled,
                      onChanged: (v) => setState(() => _cloudSyncEnabled = v),
                    ),
                    const Text(
                      'Cloud-Sync aktiv',
                      style: TextStyle(fontSize: 12.5),
                    ),
                  ],
                ),
                Row(
                  mainAxisSize: MainAxisSize.min,
                  children: [
                    Switch(
                      value: _cloudAutoSyncOnStart,
                      onChanged: (v) =>
                          setState(() => _cloudAutoSyncOnStart = v),
                    ),
                    const Text(
                      'Beim Start syncen',
                      style: TextStyle(fontSize: 12.5),
                    ),
                  ],
                ),
              ],
            ),
            const SizedBox(height: 8),
            TextField(
              controller: _sbUrlCtrl,
              decoration: const InputDecoration(
                labelText: 'Supabase Project URL',
                hintText: 'https://xxxxx.supabase.co',
              ),
            ),
            const SizedBox(height: 8),
            TextField(
              controller: _sbAnonKeyCtrl,
              obscureText: true,
              decoration: const InputDecoration(
                labelText: 'Supabase Anon Key (öffentlich)',
              ),
            ),
            const SizedBox(height: 8),
            TextField(
              controller: _sbWorkspaceCtrl,
              decoration: const InputDecoration(
                labelText: 'Band-Workspace ID',
                hintText: 'sound-celebration',
              ),
            ),
            const SizedBox(height: 8),
            Row(
              children: [
                Expanded(
                  child: TextField(
                    controller: _sbEmailCtrl,
                    keyboardType: TextInputType.emailAddress,
                    decoration:
                        const InputDecoration(labelText: 'Band-Login E-Mail'),
                  ),
                ),
                const SizedBox(width: 8),
                Expanded(
                  child: TextField(
                    controller: _sbPasswordCtrl,
                    obscureText: true,
                    decoration: const InputDecoration(
                      labelText: 'Passwort (nicht gespeichert)',
                    ),
                  ),
                ),
              ],
            ),
            const SizedBox(height: 10),
            Wrap(
              spacing: 8,
              runSpacing: 8,
              children: [
                if (!signedIn)
                  FilledButton.icon(
                    onPressed: syncing || sync == null
                        ? null
                        : () async {
                            setState(() {
                              _cloudBusy = true;
                              _cloudStatus = 'Anmeldung läuft...';
                              _cloudStatusOk = true;
                            });
                            try {
                              await _applyCloudConfigToRepo();
                              await sync.signIn(
                                email: _sbEmailCtrl.text.trim(),
                                password: _sbPasswordCtrl.text,
                              );
                              _sbPasswordCtrl.clear();
                              if (mounted) {
                                setState(() {
                                  _cloudBusy = false;
                                  _cloudStatus = sync.statusMessage;
                                  _cloudStatusOk = true;
                                });
                              }
                            } catch (e) {
                              if (mounted) {
                                setState(() {
                                  _cloudBusy = false;
                                  _cloudStatus = 'Login fehlgeschlagen: $e';
                                  _cloudStatusOk = false;
                                });
                              }
                            }
                          },
                    icon: const Icon(Icons.login, size: 17),
                    label: const Text('Anmelden'),
                  )
                else ...[
                  FilledButton.icon(
                    onPressed: syncing || sync == null
                        ? null
                        : () async {
                            setState(() {
                              _cloudBusy = true;
                              _cloudStatus = 'Synchronisiere...';
                              _cloudStatusOk = true;
                            });
                            await _applyCloudConfigToRepo();
                            final report = await sync.syncNow();
                            if (mounted) {
                              setState(() {
                                _cloudBusy = false;
                                _cloudStatus = report.message;
                                _cloudStatusOk = report.success;
                              });
                            }
                          },
                    icon: syncing
                        ? const SizedBox(
                            width: 15,
                            height: 15,
                            child: CircularProgressIndicator(strokeWidth: 2),
                          )
                        : const Icon(Icons.sync, size: 17),
                    label: const Text('Jetzt synchronisieren'),
                  ),
                  OutlinedButton.icon(
                    onPressed: syncing || sync == null
                        ? null
                        : () async {
                            setState(() {
                              _cloudBusy = true;
                              _cloudStatus = 'Teste Verbindung...';
                              _cloudStatusOk = true;
                            });
                            try {
                              await _applyCloudConfigToRepo();
                              final msg = await sync.testConnection();
                              if (mounted) {
                                setState(() {
                                  _cloudBusy = false;
                                  _cloudStatus = msg;
                                  _cloudStatusOk = true;
                                });
                              }
                            } catch (e) {
                              if (mounted) {
                                setState(() {
                                  _cloudBusy = false;
                                  _cloudStatus = 'Fehler: $e';
                                  _cloudStatusOk = false;
                                });
                              }
                            }
                          },
                    icon: const Icon(Icons.wifi_find, size: 17),
                    label: const Text('Verbindung testen'),
                  ),
                  TextButton.icon(
                    onPressed: syncing || sync == null
                        ? null
                        : () async {
                            await sync.signOut();
                            if (mounted) {
                              setState(() {
                                _cloudStatus = sync.statusMessage;
                                _cloudStatusOk = true;
                              });
                            }
                          },
                    icon: const Icon(Icons.logout, size: 16),
                    label: const Text('Abmelden'),
                  ),
                ],
                if (sync != null)
                  OutlinedButton.icon(
                    onPressed: () {
                      showDialog<void>(
                        context: context,
                        builder: (_) => SyncLogDialog(cloudSyncService: sync),
                      );
                    },
                    icon: const Icon(Icons.history, size: 17),
                    label: Text('Änderungsprotokoll ($historyCount)'),
                  ),
                OutlinedButton.icon(
                  onPressed: () async {
                    final url = _sbUrlCtrl.text.trim();
                    final key = _sbAnonKeyCtrl.text.trim();
                    final ws = _sbWorkspaceCtrl.text.trim().isEmpty
                        ? 'sound-celebration'
                        : _sbWorkspaceCtrl.text.trim();
                    if (url.isEmpty || key.isEmpty) {
                      setState(() {
                        _cloudStatus =
                            'Bitte zuerst Supabase-URL und Anon-Key eintragen.';
                        _cloudStatusOk = false;
                      });
                      return;
                    }
                    final code = encodeSyncInviteCode(
                      supabaseUrl: url,
                      supabaseAnonKey: key,
                      workspaceId: ws,
                    );
                    await Clipboard.setData(ClipboardData(text: code));
                    if (mounted) {
                      setState(() {
                        _cloudStatus =
                            'Band-Einladung kopiert (ohne Passwort)! Einfach per AirDrop/Chat an die anderen iPads senden.';
                        _cloudStatusOk = true;
                      });
                    }
                  },
                  icon: const Icon(Icons.copy, size: 16),
                  label: const Text('Einladung kopieren'),
                ),
                OutlinedButton.icon(
                  onPressed: () async {
                    final clip = await Clipboard.getData(Clipboard.kTextPlain);
                    var payload = decodeSyncInviteCode(clip?.text ?? '');
                    if (payload == null && mounted) {
                      final ctrl = TextEditingController(text: clip?.text ?? '');
                      final pasted = await showDialog<String>(
                        context: context,
                        builder: (ctx) => AlertDialog(
                          title: const Text('Band-Einladung einfügen'),
                          content: SizedBox(
                            width: 420,
                            child: TextField(
                              controller: ctrl,
                              autofocus: true,
                              maxLines: 4,
                              decoration: const InputDecoration(
                                labelText: 'STAGEBOOK-SYNC:v1:...',
                                alignLabelWithHint: true,
                              ),
                            ),
                          ),
                          actions: [
                            TextButton(
                              onPressed: () => Navigator.pop(ctx),
                              child: const Text('Abbrechen'),
                            ),
                            FilledButton(
                              onPressed: () => Navigator.pop(ctx, ctrl.text),
                              child: const Text('Übernehmen'),
                            ),
                          ],
                        ),
                      );
                      ctrl.dispose();
                      if (pasted != null) {
                        payload = decodeSyncInviteCode(pasted);
                      }
                    }
                    if (!mounted) return;
                    if (payload == null) {
                      setState(() {
                        _cloudStatus =
                            'Kein gültiger Einladungscode gefunden (Format: STAGEBOOK-SYNC:v1:...).';
                        _cloudStatusOk = false;
                      });
                      return;
                    }
                    final valid = payload;
                    setState(() {
                      _sbUrlCtrl.text = valid.supabaseUrl;
                      _sbAnonKeyCtrl.text = valid.supabaseAnonKey;
                      _sbWorkspaceCtrl.text = valid.workspaceId;
                      _cloudSyncEnabled = true;
                      _cloudStatus =
                          'Einladung übernommen (Workspace: ${valid.workspaceId}). Jetzt noch eigene E-Mail & Passwort eingeben und anmelden.';
                      _cloudStatusOk = true;
                    });
                  },
                  icon: const Icon(Icons.paste, size: 16),
                  label: const Text('Einladung einfügen'),
                ),
              ],
            ),
            if (_cloudStatus != null && !syncing) ...[
              const SizedBox(height: 8),
              Container(
                width: double.infinity,
                padding: const EdgeInsets.all(8),
                decoration: BoxDecoration(
                  color: (_cloudStatusOk ? StageColors.green : StageColors.red)
                      .withValues(alpha: 0.14),
                  borderRadius: BorderRadius.circular(8),
                  border: Border.all(
                    color: (_cloudStatusOk ? StageColors.green : StageColors.red)
                        .withValues(alpha: 0.5),
                  ),
                ),
                child: Text(
                  _cloudStatus!,
                  style: TextStyle(
                    fontSize: 12,
                    color: _cloudStatusOk ? StageColors.green : StageColors.red,
                  ),
                ),
              ),
            ],
            if (lastEntry != null) ...[
              const SizedBox(height: 6),
              Text(
                'Letzter Protokolleintrag (${_formatSyncTimestamp(lastEntry.timestamp)}): '
                '${lastEntry.summary}',
                maxLines: 1,
                overflow: TextOverflow.ellipsis,
                style: TextStyle(fontSize: 11, color: StageColors.textMuted),
              ),
            ],
            const SizedBox(height: 6),
            Text(
              'Einrichtungsanleitung: StageBook/docs/SUPABASE_SETUP.md & StageBook/supabase/schema.sql',
              style: TextStyle(fontSize: 11, color: StageColors.textMuted),
            ),
          ],
        ),
      );
    }

    if (sync == null) {
      return buildContent();
    }
    return ListenableBuilder(
      listenable: sync,
      builder: (_, __) => buildContent(),
    );
  }

  Widget _buildTrashConflictsCard() {
    final repo = widget.repository;
    final trashCount = repo.deletedSongs.length + repo.deletedSetlists.length;
    final conflictCount = repo.unresolvedConflicts.length;

    return Container(
      padding: const EdgeInsets.all(14),
      decoration: BoxDecoration(
        color: StageColors.bgMain,
        borderRadius: BorderRadius.circular(10),
        border: Border.all(
          color: conflictCount > 0
              ? StageColors.amber.withValues(alpha: 0.6)
              : StageColors.border,
        ),
      ),
      child: Row(
        children: [
          Icon(
            Icons.restore_from_trash,
            color: conflictCount > 0 ? StageColors.amber : StageColors.cyan,
          ),
          const SizedBox(width: 10),
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                const Text(
                  'Papierkorb & Konflikt-Kopien',
                  style: TextStyle(fontWeight: FontWeight.w800, fontSize: 14),
                ),
                Text(
                  '$trashCount gelöschte Einträge • $conflictCount offene Konfliktkopie(n)',
                  style: TextStyle(fontSize: 12, color: StageColors.textMuted),
                ),
              ],
            ),
          ),
          FilledButton.tonalIcon(
            onPressed: () async {
              await showDialog<void>(
                context: context,
                builder: (_) => TrashAndConflictsDialog(
                  repository: repo,
                  initialTab: conflictCount > 0 ? 1 : 0,
                ),
              );
              if (mounted) setState(() {});
            },
            icon: const Icon(Icons.open_in_new, size: 16),
            label: const Text('Öffnen'),
          ),
        ],
      ),
    );
  }

  Widget _buildBackupTab() {
    final repo = widget.repository;
    final songCount = repo.activeSongs.length;
    final setlistCount = repo.activeSetlists.length;
    final docCount = repo.db.documents.length;

    return SingleChildScrollView(
      padding: const EdgeInsets.only(top: 12, right: 4),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          _buildCloudSyncCard(),
          const SizedBox(height: 12),
          _buildTrashConflictsCard(),
          const SizedBox(height: 12),
          Container(
            padding: const EdgeInsets.all(14),
            decoration: BoxDecoration(
              color: StageColors.bgMain,
              borderRadius: BorderRadius.circular(10),
              border: Border.all(color: StageColors.border),
            ),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Row(
                  children: [
                    Icon(Icons.archive_outlined, color: StageColors.cyan),
                    const SizedBox(width: 8),
                    const Expanded(
                      child: Text(
                        'Lokales Komplett-Backup (.stagebook)',
                        style: TextStyle(
                          fontWeight: FontWeight.w800,
                          fontSize: 14.5,
                        ),
                      ),
                    ),
                  ],
                ),
                const SizedBox(height: 6),
                Text(
                  'Enthält die komplette Datenbank ($songCount Songs, $setlistCount Setlists, '
                  '$docCount Dokumente) sowie alle gespeicherten PDFs/Bilder/Texte in einer '
                  'einzigen portablen Archiv-Datei.',
                  style: TextStyle(fontSize: 12.5, color: StageColors.textMuted),
                ),
                const SizedBox(height: 12),
                Wrap(
                  spacing: 10,
                  runSpacing: 8,
                  children: [
                    FilledButton.icon(
                      onPressed: _backupBusy ? null : _saveBackupToAppFolder,
                      icon: _backupBusy
                          ? const SizedBox(
                              width: 16,
                              height: 16,
                              child: CircularProgressIndicator(strokeWidth: 2),
                            )
                          : const Icon(Icons.save, size: 18),
                      label: const Text('Im App-Ordner sichern'),
                    ),
                    FilledButton.tonalIcon(
                      onPressed: _backupBusy ? null : _exportLocalBackup,
                      icon: const Icon(Icons.ios_share, size: 18),
                      label: const Text('Exportieren…'),
                    ),
                    OutlinedButton.icon(
                      onPressed: _backupBusy ? null : _restoreLocalBackup,
                      icon: const Icon(Icons.restore, size: 18),
                      label: const Text('Aus Datei wiederherstellen…'),
                    ),
                  ],
                ),
                if (_localBackups.isNotEmpty) ...[
                  const SizedBox(height: 12),
                  Text(
                    'Gesicherte App-Backups (${_localBackups.length}):',
                    style: const TextStyle(
                      fontSize: 12,
                      fontWeight: FontWeight.w700,
                    ),
                  ),
                  const SizedBox(height: 6),
                  ..._localBackups.take(5).map((f) {
                    final name = p.basename(f.path);
                    final stat = f.statSync();
                    final mb = (stat.size / (1024 * 1024)).toStringAsFixed(1);
                    return Container(
                      margin: const EdgeInsets.only(bottom: 4),
                      padding: const EdgeInsets.symmetric(
                        horizontal: 8,
                        vertical: 4,
                      ),
                      decoration: BoxDecoration(
                        color: StageColors.bgSurface,
                        borderRadius: BorderRadius.circular(8),
                        border: Border.all(color: StageColors.border),
                      ),
                      child: Row(
                        children: [
                          Icon(Icons.inventory_2_outlined,
                              size: 16, color: StageColors.cyan),
                          const SizedBox(width: 8),
                          Expanded(
                            child: Text(
                              '$name ($mb MB)',
                              maxLines: 1,
                              overflow: TextOverflow.ellipsis,
                              style: const TextStyle(fontSize: 12),
                            ),
                          ),
                          TextButton(
                            onPressed: _backupBusy
                                ? null
                                : () => _restoreFromSpecificFile(f, name),
                            child: const Text('Laden'),
                          ),
                          IconButton(
                            tooltip: 'Backup löschen',
                            visualDensity: VisualDensity.compact,
                            icon: Icon(Icons.delete_outline,
                                size: 17, color: StageColors.red),
                            onPressed: _backupBusy
                                ? null
                                : () async {
                                    final ok = await showDialog<bool>(
                                      context: context,
                                      builder: (ctx) => AlertDialog(
                                        title: const Text('Backup löschen?'),
                                        content: Text('"$name" entfernen?'),
                                        actions: [
                                          TextButton(
                                            onPressed: () =>
                                                Navigator.pop(ctx, false),
                                            child: const Text('Abbrechen'),
                                          ),
                                          FilledButton(
                                            onPressed: () =>
                                                Navigator.pop(ctx, true),
                                            style: FilledButton.styleFrom(
                                              backgroundColor: StageColors.red,
                                            ),
                                            child: const Text('Löschen'),
                                          ),
                                        ],
                                      ),
                                    );
                                    if (ok == true) {
                                      await f.delete();
                                      await _refreshLocalBackups();
                                    }
                                  },
                          ),
                        ],
                      ),
                    );
                  }),
                ],
                if (_backupStatus != null) ...[
                  const SizedBox(height: 10),
                  Container(
                    width: double.infinity,
                    padding: const EdgeInsets.all(10),
                    decoration: BoxDecoration(
                      color: (_backupStatusOk
                              ? StageColors.green
                              : StageColors.red)
                          .withValues(alpha: 0.14),
                      borderRadius: BorderRadius.circular(8),
                      border: Border.all(
                        color: (_backupStatusOk
                                ? StageColors.green
                                : StageColors.red)
                            .withValues(alpha: 0.5),
                      ),
                    ),
                    child: Text(
                      _backupStatus!,
                      style: TextStyle(
                        fontSize: 12.5,
                        color: _backupStatusOk
                            ? StageColors.green
                            : StageColors.red,
                      ),
                    ),
                  ),
                ],
              ],
            ),
          ),
          const SizedBox(height: 12),
          Container(
            padding: const EdgeInsets.all(14),
            decoration: BoxDecoration(
              color: StageColors.bgMain,
              borderRadius: BorderRadius.circular(10),
              border: Border.all(color: StageColors.border),
            ),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Row(
                  children: [
                    Icon(Icons.folder_copy_outlined, color: StageColors.amber),
                    const SizedBox(width: 8),
                    const Expanded(
                      child: Text(
                        'BandHelper-Backup importieren',
                        style: TextStyle(
                          fontWeight: FontWeight.w800,
                          fontSize: 14.5,
                        ),
                      ),
                    ),
                  ],
                ),
                const SizedBox(height: 6),
                Text(
                  'Importiert BandHelper-JSON inkl. optionaler TSV-Datei und lokalem Dokumenten-Ordner.',
                  style: TextStyle(fontSize: 12.5, color: StageColors.textMuted),
                ),
                const SizedBox(height: 10),
                OutlinedButton.icon(
                  onPressed: _backupBusy
                      ? null
                      : () {
                          if (widget.onOpenBandHelperImport != null) {
                            Navigator.pop(context);
                            widget.onOpenBandHelperImport!();
                          } else {
                            showDialog(
                              context: context,
                              barrierDismissible: false,
                              builder: (_) => BandHelperImportDialog(
                                repository: widget.repository,
                              ),
                            );
                          }
                        },
                  icon: const Icon(Icons.upload_file, size: 18),
                  label: const Text('BandHelper-Backup importieren…'),
                ),
              ],
            ),
          ),
          const SizedBox(height: 10),
          Text(
            'Lokaler Speicherort: ${repo.rootDir.path}',
            style: TextStyle(fontSize: 11, color: StageColors.textMuted),
          ),
        ],
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    final size = MediaQuery.sizeOf(context);
    final dialogW = (size.width * 0.90).clamp(360.0, 820.0);
    final dialogH = (size.height * 0.78).clamp(420.0, 620.0);

    return AlertDialog(
      title: Row(
        children: [
          Icon(Icons.settings_outlined, color: StageColors.cyan),
          const SizedBox(width: 8),
          const Flexible(
            child: Text(
              'Einstellungen & Parameter',
              overflow: TextOverflow.ellipsis,
            ),
          ),
        ],
      ),
      content: SizedBox(
        width: dialogW,
        height: dialogH,
        child: Column(
          children: [
            TabBar(
              controller: _tabController,
              isScrollable: true,
              tabAlignment: TabAlignment.start,
              tabs: const [
                Tab(icon: Icon(Icons.palette_outlined, size: 18), text: 'Design & Anzeige'),
                Tab(icon: Icon(Icons.tune, size: 18), text: 'Parameter'),
                Tab(icon: Icon(Icons.wifi, size: 18), text: 'StagePlayer & WLAN'),
                Tab(icon: Icon(Icons.piano_outlined, size: 18), text: 'MIDI & Automatik'),
                Tab(icon: Icon(Icons.sync, size: 18), text: 'Sync & Backup'),
              ],
            ),
            Expanded(
              child: TabBarView(
                controller: _tabController,
                children: [
                  _buildDesignTab(),
                  _buildParametersTab(),
                  _buildNetworkTab(),
                  _buildMidiAutoTab(),
                  _buildBackupTab(),
                ],
              ),
            ),
          ],
        ),
      ),
      actions: [
        TextButton(
          onPressed: () => Navigator.pop(context),
          child: const Text('Abbrechen'),
        ),
        FilledButton.icon(
          onPressed: () async {
            final saved = _buildSettings();
            final targetUser = widget.repository.db.users
                .cast<BandUser?>()
                .firstWhere(
                  (u) => u?.id == saved.activeUserId,
                  orElse: () => null,
                );
            if (targetUser != null &&
                targetUser.preferredViewMode != _userPreferredViewMode) {
              targetUser.preferredViewMode = _userPreferredViewMode;
              await widget.repository.upsertUser(targetUser);
            }
            widget.onChangeCurrentSongViewMode?.call(_userPreferredViewMode);
            await widget.onSave(saved);
            if (context.mounted) Navigator.pop(context);
          },
          icon: const Icon(Icons.check, size: 17),
          label: const Text('Speichern'),
        ),
      ],
    );
  }
}
