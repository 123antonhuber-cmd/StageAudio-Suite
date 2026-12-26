import 'package:flutter/material.dart';

import '../../models/stagebook_models.dart';
import '../../network/stageplayer_client.dart';
import '../../services/midi_input_service.dart';
import '../theme/stage_theme.dart';

class SettingsDialog extends StatefulWidget {
  const SettingsDialog({
    super.key,
    required this.initialSettings,
    required this.users,
    required this.activeUserId,
    required this.stagePlayerClient,
    required this.midiInputService,
    required this.onSave,
  });

  final AppSettings initialSettings;
  final List<BandUser> users;
  final String activeUserId;
  final StagePlayerClient stagePlayerClient;
  final MidiInputService midiInputService;
  final Future<void> Function(AppSettings updated) onSave;

  @override
  State<SettingsDialog> createState() => _SettingsDialogState();
}

class _SettingsDialogState extends State<SettingsDialog> {
  late final TextEditingController _defaultDurCtrl;
  late final TextEditingController _hostCtrl;
  late final TextEditingController _oscPortCtrl;
  late final TextEditingController _webPortCtrl;
  late final TextEditingController _lanPortCtrl;
  late final TextEditingController _deviceCtrl;
  late final TextEditingController _midiNumCtrl;
  late final TextEditingController _midiMinValCtrl;

  late String _selectedUserId;
  late Map<String, List<String>> _workingUserFields;
  late bool _sendOscWhenMaster;
  late bool _autoSidebarOnPlay;
  late MidiSidebarTriggerConfig _midiCfg;

  List<String> _availablePorts = <String>[];
  bool _learning = false;
  String? _lastMidiText;
  String? _testResult;
  bool _testOk = false;
  bool _testing = false;

  void Function(MidiIncomingMessage msg)? _prevOnMessage;

  @override
  void initState() {
    super.initState();
    final s = widget.initialSettings;
    _selectedUserId = widget.users.any((u) => u.id == widget.activeUserId)
        ? widget.activeUserId
        : (widget.users.isNotEmpty ? widget.users.first.id : s.activeUserId);
    _workingUserFields = {
      for (final entry in s.userSetlistFields.entries)
        entry.key: List<String>.from(entry.value),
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
    _autoSidebarOnPlay = s.autoSidebarOnStagePlayerPlay;
    _midiCfg = s.midiSidebarToggle.copy();
    _midiNumCtrl = TextEditingController(text: _midiCfg.number.toString());
    _midiMinValCtrl = TextEditingController(text: _midiCfg.minValue.toString());

    _availablePorts = widget.midiInputService.listInputPorts();
    _lastMidiText = widget.midiInputService.lastMessage?.toDisplayString();
    _prevOnMessage = widget.midiInputService.onMessage;
    widget.midiInputService.onMessage = _handleMidiIncoming;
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
    for (final u in widget.users) {
      if (u.id == userId) return u.displayName;
    }
    return userId;
  }

  void _handleMidiIncoming(MidiIncomingMessage msg) {
    if (!mounted) return;
    setState(() {
      _lastMidiText = msg.toDisplayString();
      if (_learning) {
        _midiCfg.triggerType = msg.type;
        _midiCfg.channel = msg.channel;
        _midiCfg.number = msg.number;
        _midiNumCtrl.text = msg.number.toString();
        _midiCfg.minValue = msg.type == MidiInTriggerType.controlChange
            ? (msg.value > 0 ? msg.value.clamp(1, 64) : 1)
            : 1;
        _midiMinValCtrl.text = _midiCfg.minValue.toString();
        _learning = false;
      }
    });
  }

  void _toggleMidiLearn() {
    if (!_learning) {
      if (!widget.midiInputService.isListening) {
        widget.midiInputService.startListening(portFilter: _midiCfg.portName);
      }
      setState(() => _learning = true);
    } else {
      setState(() => _learning = false);
    }
  }

  void _refreshPorts() {
    setState(() {
      _availablePorts = widget.midiInputService.listInputPorts();
    });
  }

  @override
  void dispose() {
    widget.midiInputService.onMessage = _prevOnMessage;
    _defaultDurCtrl.dispose();
    _hostCtrl.dispose();
    _oscPortCtrl.dispose();
    _webPortCtrl.dispose();
    _lanPortCtrl.dispose();
    _deviceCtrl.dispose();
    _midiNumCtrl.dispose();
    _midiMinValCtrl.dispose();
    super.dispose();
  }

  AppSettings _buildSettings() {
    final s = widget.initialSettings;
    _midiCfg.number = (int.tryParse(_midiNumCtrl.text.trim()) ?? 64).clamp(0, 127);
    _midiCfg.minValue =
        (int.tryParse(_midiMinValCtrl.text.trim()) ?? 64).clamp(0, 127);

    final defaultDur = _parseDurationSec(
      _defaultDurCtrl.text,
      s.defaultSongDurationSec,
    );

    return AppSettings(
      activeUserId: _selectedUserId,
      activeSetlistId: s.activeSetlistId,
      stagePlayerHost:
          _hostCtrl.text.trim().isEmpty ? '127.0.0.1' : _hostCtrl.text.trim(),
      stagePlayerOscPort: int.tryParse(_oscPortCtrl.text.trim()) ?? 9000,
      stagePlayerWebPort: int.tryParse(_webPortCtrl.text.trim()) ?? 8080,
      lanBroadcastPort: int.tryParse(_lanPortCtrl.text.trim()) ?? 45460,
      deviceName:
          _deviceCtrl.text.trim().isEmpty ? 'StageBook' : _deviceCtrl.text.trim(),
      sendOscWhenMaster: _sendOscWhenMaster,
      startAsMaster: s.startAsMaster,
      sidebarWidth: s.sidebarWidth,
      autoSidebarOnStagePlayerPlay: _autoSidebarOnPlay,
      defaultSongDurationSec: defaultDur,
      targetSetDurationMin: s.targetSetDurationMin,
      userSetlistFields: {
        for (final entry in _workingUserFields.entries)
          entry.key: List<String>.from(entry.value),
      },
      midiSidebarToggle: _midiCfg.copy(),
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

  @override
  Widget build(BuildContext context) {
    final maxW = (MediaQuery.sizeOf(context).width * 0.88).clamp(320.0, 560.0);
    final portItems = <String>['*ALL*', ..._availablePorts];
    if (!portItems.contains(_midiCfg.portName)) {
      portItems.add(_midiCfg.portName);
    }

    return AlertDialog(
      title: const Row(
        children: [
          Icon(Icons.settings_outlined, color: StageColors.cyan),
          SizedBox(width: 8),
          Flexible(
            child: Text(
              'Einstellungen (StagePlayer, WLAN & MIDI)',
              overflow: TextOverflow.ellipsis,
            ),
          ),
        ],
      ),
      content: SizedBox(
        width: maxW,
        child: SingleChildScrollView(
          child: Column(
            mainAxisSize: MainAxisSize.min,
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              // === SECTION 0: BENUTZER & DARSTELLUNG ===
              const Text(
                'Benutzer & Darstellung',
                style: TextStyle(
                  fontSize: 14,
                  fontWeight: FontWeight.w700,
                  color: StageColors.cyan,
                ),
              ),
              const SizedBox(height: 8),
              Row(
                children: [
                  Expanded(
                    flex: 3,
                    child: DropdownButtonFormField<String>(
                      initialValue: widget.users
                              .any((u) => u.id == _selectedUserId)
                          ? _selectedUserId
                          : null,
                      isExpanded: true,
                      decoration: const InputDecoration(
                        labelText: 'Aktiver Benutzer',
                      ),
                      items: widget.users.map((u) {
                        return DropdownMenuItem(
                          value: u.id,
                          child: Text(
                            u.displayName,
                            overflow: TextOverflow.ellipsis,
                          ),
                        );
                      }).toList(),
                      onChanged: (v) {
                        if (v != null) {
                          setState(() => _selectedUserId = v);
                        }
                      },
                    ),
                  ),
                  const SizedBox(width: 8),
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
              const SizedBox(height: 4),
              const Text(
                'Wird für Set- & Setlist-Dauer genutzt, wenn ein Song keine Dauer hat (mm:ss oder Sekunden).',
                style: TextStyle(fontSize: 11, color: StageColors.textMuted),
              ),
              const SizedBox(height: 10),
              Text(
                'Sichtbare Felder in der Setlist (${_userDisplayName(_selectedUserId)}):',
                style: const TextStyle(
                  fontSize: 12.5,
                  fontWeight: FontWeight.w600,
                ),
              ),
              const SizedBox(height: 6),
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

              const Divider(height: 24),

              // === SECTION 1: NETWORK & STAGEPLAYER PRO ===
              const Text(
                'StagePlayer Pro & WLAN',
                style: TextStyle(
                  fontSize: 14,
                  fontWeight: FontWeight.w700,
                  color: StageColors.cyan,
                ),
              ),
              const SizedBox(height: 8),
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
              const SizedBox(height: 6),
              SwitchListTile(
                contentPadding: EdgeInsets.zero,
                title: const Text('OSC an StagePlayer Pro senden (nur als Master)'),
                value: _sendOscWhenMaster,
                onChanged: (v) => setState(() => _sendOscWhenMaster = v),
              ),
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
                const SizedBox(height: 8),
                Container(
                  padding: const EdgeInsets.all(8),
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

              const Divider(height: 24),

              // === SECTION 2: SETLIST-SPALTE (AUTOMATIK & MIDI-TOGGLE) ===
              const Text(
                'Setlist-Spalte (Automatik & MIDI-Toggle)',
                style: TextStyle(
                  fontSize: 14,
                  fontWeight: FontWeight.w700,
                  color: StageColors.cyan,
                ),
              ),
              SwitchListTile(
                contentPadding: EdgeInsets.zero,
                title: const Text(
                  'Bei StagePlayer-Play automatisch ein-/ausklappen',
                ),
                subtitle: const Text(
                  'Play → Setlist ausblenden • Stop → Setlist wieder einblenden',
                  style: TextStyle(fontSize: 11.5, color: StageColors.textMuted),
                ),
                value: _autoSidebarOnPlay,
                onChanged: (v) => setState(() => _autoSidebarOnPlay = v),
              ),
              SwitchListTile(
                contentPadding: EdgeInsets.zero,
                title: const Text('Setlist ein-/ausklappen per MIDI'),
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
                        if (v != null) {
                          setState(() => _midiCfg.portName = v);
                        }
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
                const Padding(
                  padding: EdgeInsets.only(top: 4),
                  child: Text(
                    'Kein Windows-MIDI-Eingangsgerät gefunden (auf iPad/Android folgt CoreMIDI/BLE-MIDI in Etappe 2).',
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
                  if (_midiCfg.triggerType !=
                      MidiInTriggerType.programChange) ...[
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
              const SizedBox(height: 8),
              Wrap(
                spacing: 8,
                runSpacing: 6,
                crossAxisAlignment: WrapCrossAlignment.center,
                children: [
                  FilledButton.tonalIcon(
                    onPressed: _toggleMidiLearn,
                    icon: Icon(
                      _learning ? Icons.hearing : Icons.fiber_manual_record,
                      size: 16,
                      color: _learning ? StageColors.amber : StageColors.red,
                    ),
                    label: Text(
                      _learning
                          ? 'Warte auf MIDI...'
                          : 'MIDI Learn',
                    ),
                  ),
                  OutlinedButton.icon(
                    onPressed: () =>
                        widget.midiInputService.triggerTestToggle(),
                    icon: const Icon(Icons.swap_horiz, size: 16),
                    label: const Text('Toggle testen'),
                  ),
                ],
              ),
              if (_lastMidiText != null)
                Padding(
                  padding: const EdgeInsets.only(top: 6),
                  child: Text(
                    'Zuletzt empfangen: $_lastMidiText',
                    style: const TextStyle(
                      fontSize: 11.5,
                      color: StageColors.textMuted,
                    ),
                  ),
                ),
            ],
          ),
        ),
      ),
      actions: [
        TextButton(
          onPressed: () => Navigator.pop(context),
          child: const Text('Abbrechen'),
        ),
        FilledButton(
          onPressed: () async {
            await widget.onSave(_buildSettings());
            if (context.mounted) Navigator.pop(context);
          },
          child: const Text('Speichern'),
        ),
      ],
    );
  }
}
