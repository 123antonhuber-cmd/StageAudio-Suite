import 'package:flutter/material.dart';
import 'package:uuid/uuid.dart';

import '../../data/stagebook_repository.dart';
import '../../models/stagebook_models.dart';
import '../../services/midi_input_service.dart';
import '../../services/midi_output_service.dart';
import '../theme/stage_theme.dart';
import 'midi_osc_editor_dialog.dart';

enum _CatalogKindFilter { all, midi, osc }
enum _MidiCatalogSection { presets, devices }

/// Searchable, filterable global catalog of all MIDI & OSC presets and devices,
/// displaying structured MSB/LSB/PC blocks and full inline MIDI/OSC device management.
class MidiOscCatalogDialog extends StatelessWidget {
  const MidiOscCatalogDialog({
    super.key,
    required this.repository,
    this.midiOutputService,
    this.midiInputService,
  });

  final StageBookRepository repository;
  final MidiOutputService? midiOutputService;
  final MidiInputService? midiInputService;

  @override
  Widget build(BuildContext context) {
    final size = MediaQuery.sizeOf(context);
    final dialogW = (size.width * 0.92).clamp(320.0, 1080.0);
    final dialogH = (size.height * 0.82).clamp(400.0, 700.0);
    return AlertDialog(
      title: Row(
        children: [
          Container(
            padding: const EdgeInsets.all(6),
            decoration: BoxDecoration(
              color: StageColors.purple.withValues(alpha: 0.16),
              borderRadius: BorderRadius.circular(8),
            ),
            child: Icon(Icons.piano, color: StageColors.purple, size: 20),
          ),
          const SizedBox(width: 10),
          const Expanded(
            child: Text('MIDI- / OSC-Katalog', overflow: TextOverflow.ellipsis),
          ),
        ],
      ),
      content: SizedBox(
        width: dialogW,
        height: dialogH,
        child: MidiOscCatalogBody(
          repository: repository,
          midiOutputService: midiOutputService,
          midiInputService: midiInputService,
        ),
      ),
      actions: [
        FilledButton(
          onPressed: () => Navigator.pop(context),
          child: const Text('Schließen'),
        ),
      ],
    );
  }
}

class MidiOscCatalogBody extends StatefulWidget {
  const MidiOscCatalogBody({
    super.key,
    required this.repository,
    this.midiOutputService,
    this.midiInputService,
  });

  final StageBookRepository repository;
  final MidiOutputService? midiOutputService;
  final MidiInputService? midiInputService;

  @override
  State<MidiOscCatalogBody> createState() => _MidiOscCatalogBodyState();
}

class _MidiOscCatalogBodyState extends State<MidiOscCatalogBody> {
  final _uuid = const Uuid();
  _MidiCatalogSection _section = _MidiCatalogSection.presets;
  String _query = '';
  _CatalogKindFilter _kindFilter = _CatalogKindFilter.all;
  String _userFilter = '__ALL__';
  String _deviceFilter = '__ALL__';
  List<String> _availableOutPorts = const <String>[];
  List<String> _availableInPorts = const <String>[];
  String? _bleStatus;

  @override
  void initState() {
    super.initState();
    _refreshPorts();
  }

  Future<void> _refreshPorts() async {
    final outPorts =
        await widget.midiOutputService?.listOutputPorts() ?? const <String>[];
    final inPorts =
        await widget.midiInputService?.refreshInputPorts() ?? const <String>[];
    if (!mounted) return;
    setState(() {
      _availableOutPorts = outPorts;
      _availableInPorts = inPorts;
    });
  }

  Future<void> _openBluetoothMidi() async {
    final output = widget.midiOutputService;
    if (output == null) return;
    final msg = await output.openBluetoothMidiPicker();
    await _refreshPorts();
    if (!mounted) return;
    setState(() => _bleStatus = msg);
  }

  Future<void> _createPreset({required bool isOsc}) async {
    final repo = widget.repository;
    final defaultMidiDev = repo.db.midiDevices.values
        .cast<MidiDevice?>()
        .firstWhere((d) => d != null && !d.isOsc, orElse: () => null);
    final defaultOscDev = repo.db.midiDevices.values
        .cast<MidiDevice?>()
        .firstWhere((d) => d != null && d.isOsc, orElse: () => null);

    final draft = MidiPreset(
      id: 'preset_${_uuid.v4()}',
      name: isOsc ? 'Neuer OSC-Befehl' : 'Neues MIDI-Preset',
      users: [repo.activeUser.id],
      deviceId: isOsc ? (defaultOscDev?.id ?? '') : '',
      deviceName: isOsc ? (defaultOscDev?.name ?? 'StagePlayer Pro') : '',
      oscAddress: isOsc ? '/stageplayer/song' : '',
      steps: isOsc
          ? const []
          : [
              MidiCommandStep(
                type: MidiStepType.programChange,
                deviceId: defaultMidiDev?.id ?? '',
                deviceName: defaultMidiDev?.name ?? '',
                channel: defaultMidiDev?.channel ?? 1,
                bankMsb: 0,
                bankLsb: 0,
                number: 0,
              ),
            ],
    );
    final saved = await showMidiPresetEditDialog(
      context,
      repository: repo,
      preset: draft,
      allowOscEdit: isOsc,
    );
    if (saved != null) {
      await repo.upsertMidiPreset(saved);
      if (mounted) setState(() {});
    }
  }

  Future<void> _editPreset(MidiPreset preset) async {
    final copy = MidiPreset.fromJson(preset.toJson());
    final saved = await showMidiPresetEditDialog(
      context,
      repository: widget.repository,
      preset: copy,
      allowOscEdit: true,
    );
    if (saved != null) {
      await widget.repository.upsertMidiPreset(saved);
      if (mounted) setState(() {});
    }
  }

  Future<void> _duplicatePreset(MidiPreset preset) async {
    final copy = MidiPreset.fromJson(preset.toJson());
    final dup = MidiPreset(
      id: 'preset_${_uuid.v4()}',
      name: '${copy.name} (Kopie)',
      users: copy.users,
      steps: copy.steps,
      deviceId: copy.deviceId,
      deviceName: copy.deviceName,
      oscAddress: copy.oscAddress,
      oscArg: copy.oscArg,
      notes: copy.notes,
      active: true,
    );
    await widget.repository.upsertMidiPreset(dup);
    if (mounted) setState(() {});
  }

  Future<void> _editDeviceModal({MidiDevice? existing}) async {
    final repo = widget.repository;
    final nameCtrl = TextEditingController(text: existing?.name ?? '');
    var protocol = existing?.protocol ?? DeviceProtocol.midi;
    final chCtrl =
        TextEditingController(text: (existing?.channel ?? 1).toString());
    var numbering = existing?.numbering ?? '1-128';
    final portHintCtrl = TextEditingController(text: existing?.portHint ?? '');
    final hostCtrl = TextEditingController(
      text: existing?.host.isNotEmpty == true
          ? existing!.host
          : repo.db.settings.stagePlayerHost,
    );
    final oscPortCtrl =
        TextEditingController(text: (existing?.port ?? 9000).toString());
    final selectedUsers = List<String>.from(
      existing?.users ?? [repo.activeUser.id],
    );
    var isActive = existing?.active ?? true;

    final ok = await showDialog<bool>(
      context: context,
      builder: (ctx) => StatefulBuilder(
        builder: (ctx, setDlg) => AlertDialog(
          title: Text(
            existing == null
                ? 'Neues MIDI-/OSC-Gerät'
                : 'MIDI-/OSC-Gerät bearbeiten',
          ),
          content: SizedBox(
            width: 480,
            child: SingleChildScrollView(
              child: Column(
                mainAxisSize: MainAxisSize.min,
                crossAxisAlignment: CrossAxisAlignment.stretch,
                children: [
                  SegmentedButton<DeviceProtocol>(
                    showSelectedIcon: false,
                    segments: const [
                      ButtonSegment(
                        value: DeviceProtocol.midi,
                        icon: Icon(Icons.piano, size: 16),
                        label: Text('MIDI-Gerät'),
                      ),
                      ButtonSegment(
                        value: DeviceProtocol.osc,
                        icon: Icon(Icons.wifi_tethering, size: 16),
                        label: Text('OSC-Gerät'),
                      ),
                    ],
                    selected: {protocol},
                    onSelectionChanged: (s) =>
                        setDlg(() => protocol = s.first),
                  ),
                  const SizedBox(height: 12),
                  TextField(
                    controller: nameCtrl,
                    autofocus: true,
                    decoration: InputDecoration(
                      labelText: protocol == DeviceProtocol.midi
                          ? 'Gerätename (z.B. FM9, Nord Stage, TD-12) *'
                          : 'Gerätename (z.B. StagePlayer Pro, WING) *',
                    ),
                  ),
                  const SizedBox(height: 10),
                  if (protocol == DeviceProtocol.midi) ...[
                    Row(
                      children: [
                        Expanded(
                          child: TextField(
                            controller: chCtrl,
                            keyboardType: TextInputType.number,
                            decoration: const InputDecoration(
                              labelText: 'Standard-Kanal (1–16)',
                            ),
                          ),
                        ),
                        const SizedBox(width: 8),
                        Expanded(
                          child: DropdownButtonFormField<String>(
                            initialValue: numbering,
                            decoration: const InputDecoration(
                              labelText: 'Nummerierung',
                            ),
                            items: const [
                              DropdownMenuItem(
                                value: '1-128',
                                child: Text('1–128'),
                              ),
                              DropdownMenuItem(
                                value: '0-127',
                                child: Text('0–127'),
                              ),
                            ],
                            onChanged: (v) {
                              if (v != null) setDlg(() => numbering = v);
                            },
                          ),
                        ),
                      ],
                    ),
                    const SizedBox(height: 10),
                    TextField(
                      controller: portHintCtrl,
                      decoration: const InputDecoration(
                        labelText: 'MIDI-Ausgangsport / Filter (leer = alle)',
                        hintText: 'z.B. WIDI Master, USB MIDI',
                      ),
                    ),
                    if (_availableOutPorts.isNotEmpty) ...[
                      const SizedBox(height: 6),
                      Wrap(
                        spacing: 6,
                        runSpacing: 4,
                        children: [
                          ActionChip(
                            visualDensity: VisualDensity.compact,
                            label: const Text('Alle Ports'),
                            onPressed: () =>
                                setDlg(() => portHintCtrl.text = ''),
                          ),
                          ..._availableOutPorts.map((pName) => ActionChip(
                                visualDensity: VisualDensity.compact,
                                avatar: const Icon(Icons.usb, size: 14),
                                label: Text(pName),
                                onPressed: () =>
                                    setDlg(() => portHintCtrl.text = pName),
                              )),
                        ],
                      ),
                    ],
                  ] else ...[
                    Row(
                      children: [
                        Expanded(
                          flex: 2,
                          child: TextField(
                            controller: hostCtrl,
                            decoration: const InputDecoration(
                              labelText: 'Host / IP-Adresse',
                              hintText: '192.168.1.10',
                            ),
                          ),
                        ),
                        const SizedBox(width: 8),
                        Expanded(
                          child: TextField(
                            controller: oscPortCtrl,
                            keyboardType: TextInputType.number,
                            decoration: const InputDecoration(
                              labelText: 'UDP-Port',
                              hintText: '9000',
                            ),
                          ),
                        ),
                      ],
                    ),
                  ],
                  const SizedBox(height: 12),
                  SwitchListTile(
                    contentPadding: EdgeInsets.zero,
                    title: const Text('Gerät aktiv'),
                    subtitle: Text(
                      isActive
                          ? 'MIDI-Befehle werden an dieses Gerät gesendet.'
                          : 'Passiv — MIDI-Befehle an dieses Gerät werden übersprungen.',
                      style: TextStyle(
                        fontSize: 11.5,
                        color: StageColors.textMuted,
                      ),
                    ),
                    value: isActive,
                    onChanged: (v) => setDlg(() => isActive = v),
                  ),
                  Text(
                    'Zugewiesene Benutzer:',
                    style:
                        TextStyle(fontSize: 12, color: StageColors.textMuted),
                  ),
                  const SizedBox(height: 6),
                  Wrap(
                    spacing: 6,
                    runSpacing: 4,
                    children: repo.db.users.map((u) {
                      final isSel = selectedUsers
                          .any((x) => x.toLowerCase() == u.id.toLowerCase());
                      return FilterChip(
                        label: Text(u.displayName),
                        selected: isSel,
                        onSelected: (v) => setDlg(() {
                          selectedUsers.removeWhere(
                              (x) => x.toLowerCase() == u.id.toLowerCase());
                          if (v) selectedUsers.add(u.id);
                        }),
                      );
                    }).toList(),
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
      await repo.upsertMidiDevice(MidiDevice(
        id: existing?.id ?? 'dev_${_uuid.v4().substring(0, 8)}',
        name: nameCtrl.text.trim(),
        protocol: protocol,
        channel: (int.tryParse(chCtrl.text.trim()) ?? 1).clamp(1, 16),
        numbering: numbering,
        portHint: portHintCtrl.text.trim(),
        host: protocol == DeviceProtocol.osc ? hostCtrl.text.trim() : '',
        port: (int.tryParse(oscPortCtrl.text.trim()) ?? 9000).clamp(1, 65535),
        users: selectedUsers,
        active: isActive,
      ));
      if (mounted) setState(() {});
    }
  }

  Widget _buildDevicesView(List<MidiDevice> devices) {
    final repo = widget.repository;
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        Container(
          padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 8),
          decoration: BoxDecoration(
            color: StageColors.bgMain,
            borderRadius: BorderRadius.circular(10),
            border: Border.all(color: StageColors.border),
          ),
          child: Row(
            crossAxisAlignment: CrossAxisAlignment.center,
            children: [
              Expanded(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    Text(
                      'Verfügbare MIDI-Ports (Out: ${_availableOutPorts.length} • In: ${_availableInPorts.length})',
                      style: TextStyle(
                        fontSize: 11.5,
                        fontWeight: FontWeight.w700,
                        color: StageColors.cyan,
                      ),
                    ),
                    const SizedBox(height: 4),
                    if (_availableOutPorts.isEmpty && _availableInPorts.isEmpty)
                      Text(
                        'Aktuell keine MIDI-Ports verbunden.',
                        style: TextStyle(
                          fontSize: 11,
                          color: StageColors.textMuted,
                        ),
                      )
                    else
                      Wrap(
                        spacing: 5,
                        runSpacing: 4,
                        children: [
                          ..._availableOutPorts.map((p) => Chip(
                                visualDensity: VisualDensity.compact,
                                avatar: Icon(
                                  Icons.output,
                                  size: 13,
                                  color: StageColors.green,
                                ),
                                label: Text(
                                  p,
                                  style: const TextStyle(fontSize: 10.5),
                                ),
                              )),
                          ..._availableInPorts.map((p) => Chip(
                                visualDensity: VisualDensity.compact,
                                avatar: Icon(
                                  Icons.input,
                                  size: 13,
                                  color: StageColors.amber,
                                ),
                                label: Text(
                                  p,
                                  style: const TextStyle(fontSize: 10.5),
                                ),
                              )),
                        ],
                      ),
                    if (_bleStatus != null)
                      Padding(
                        padding: const EdgeInsets.only(top: 5),
                        child: Text(
                          _bleStatus!,
                          style: TextStyle(
                            fontSize: 11,
                            color: StageColors.cyan,
                          ),
                        ),
                      ),
                  ],
                ),
              ),
              IconButton(
                tooltip: 'Ports neu scannen',
                icon: const Icon(Icons.refresh, size: 19),
                onPressed: _refreshPorts,
              ),
            ],
          ),
        ),
        const SizedBox(height: 10),
        Expanded(
          child: devices.isEmpty
              ? Center(
                  child: Text(
                    'Noch keine MIDI-/OSC-Geräte angelegt.',
                    style: TextStyle(color: StageColors.textMuted),
                  ),
                )
              : ListView.separated(
                  itemCount: devices.length,
                  separatorBuilder: (_, _) => const Divider(height: 1),
                  itemBuilder: (_, i) {
                    final d = devices[i];
                    final portMatched = d.isOsc ||
                        (_availableOutPorts.isNotEmpty &&
                            (d.portHint.trim().isEmpty ||
                                _availableOutPorts.any((p) => p
                                    .toLowerCase()
                                    .contains(
                                        d.portHint.trim().toLowerCase()))));
                    return ListTile(
                      dense: true,
                      leading: Icon(
                        d.isOsc ? Icons.wifi_tethering : Icons.cable,
                        color: d.active
                            ? (d.isOsc
                                ? StageColors.green
                                : StageColors.purple)
                            : StageColors.textMuted,
                      ),
                      title: Row(
                        children: [
                          Flexible(
                            child: Text(
                              d.name,
                              overflow: TextOverflow.ellipsis,
                              style: TextStyle(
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
                              horizontal: 6,
                              vertical: 1,
                            ),
                            decoration: BoxDecoration(
                              color: (d.isOsc
                                      ? StageColors.green
                                      : StageColors.purple)
                                  .withValues(alpha: 0.18),
                              borderRadius: BorderRadius.circular(8),
                            ),
                            child: Text(
                              d.isOsc ? 'OSC' : 'MIDI',
                              style: TextStyle(
                                fontSize: 10,
                                fontWeight: FontWeight.w800,
                                color: d.isOsc
                                    ? StageColors.green
                                    : StageColors.purple,
                              ),
                            ),
                          ),
                          const SizedBox(width: 5),
                          Container(
                            padding: const EdgeInsets.symmetric(
                              horizontal: 6,
                              vertical: 1,
                            ),
                            decoration: BoxDecoration(
                              color: (d.active
                                      ? StageColors.green
                                      : StageColors.textMuted)
                                  .withValues(alpha: 0.16),
                              borderRadius: BorderRadius.circular(8),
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
                      subtitle: Text(
                        '${d.subtitleSummary}'
                        '${!d.isOsc ? (portMatched ? ' • Port bereit' : ' • Kein Port') : ''}'
                        '${d.users.isNotEmpty ? ' • User: ${d.users.join(', ')}' : ''}',
                        style: const TextStyle(fontSize: 11.5),
                      ),
                      trailing: Row(
                        mainAxisSize: MainAxisSize.min,
                        children: [
                          Tooltip(
                            message: d.active
                                ? 'Aktiv (tippen um auf Passiv zu stellen)'
                                : 'Passiv (tippen um zu aktivieren)',
                            child: Switch(
                              value: d.active,
                              onChanged: (val) async {
                                d.active = val;
                                await repo.upsertMidiDevice(d);
                                if (mounted) setState(() {});
                              },
                            ),
                          ),
                          IconButton(
                            tooltip: 'Bearbeiten',
                            icon: const Icon(Icons.edit_outlined, size: 18),
                            onPressed: () => _editDeviceModal(existing: d),
                          ),
                          IconButton(
                            tooltip: 'Löschen',
                            icon: Icon(
                              Icons.delete_outline,
                              size: 18,
                              color: StageColors.red,
                            ),
                            onPressed: () async {
                              final ok = await showDialog<bool>(
                                context: context,
                                builder: (c2) => AlertDialog(
                                  title: const Text('Gerät löschen?'),
                                  content: Text(
                                    '"${d.name}" wird aus der Geräteliste entfernt.',
                                  ),
                                  actions: [
                                    TextButton(
                                      onPressed: () =>
                                          Navigator.pop(c2, false),
                                      child: const Text('Abbrechen'),
                                    ),
                                    FilledButton(
                                      onPressed: () =>
                                          Navigator.pop(c2, true),
                                      style: FilledButton.styleFrom(
                                        backgroundColor: StageColors.red,
                                      ),
                                      child: const Text('Löschen'),
                                    ),
                                  ],
                                ),
                              );
                              if (ok == true) {
                                await repo.deleteMidiDevice(d.id);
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

  @override
  Widget build(BuildContext context) {
    final repo = widget.repository;
    final allDevices = repo.db.midiDevices.values.toList()
      ..sort((a, b) => a.name.toLowerCase().compareTo(b.name.toLowerCase()));

    final q = _query.trim().toLowerCase();
    final filtered = repo.db.midiPresets.values.where((p) {
      if (!p.active) return false;
      if (_kindFilter == _CatalogKindFilter.midi && p.isOscPreset) return false;
      if (_kindFilter == _CatalogKindFilter.osc && !p.isOscPreset) return false;
      if (_userFilter != '__ALL__' && !p.appliesToUser(_userFilter)) return false;
      if (_deviceFilter != '__ALL__') {
        final matchesStep = p.steps.any((s) => s.deviceId == _deviceFilter);
        final matchesOsc = p.deviceId == _deviceFilter;
        if (!matchesStep && !matchesOsc) return false;
      }
      if (q.isNotEmpty) {
        final match = p.name.toLowerCase().contains(q) ||
            p.oscArg.toLowerCase().contains(q) ||
            p.referencedDeviceNames
                .any((d) => d.toLowerCase().contains(q)) ||
            p.toSummaryString().toLowerCase().contains(q);
        if (!match) return false;
      }
      return true;
    }).toList()
      ..sort((a, b) => a.name.toLowerCase().compareTo(b.name.toLowerCase()));

    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        Wrap(
          spacing: 8,
          runSpacing: 6,
          crossAxisAlignment: WrapCrossAlignment.center,
          alignment: WrapAlignment.spaceBetween,
          children: [
            SegmentedButton<_MidiCatalogSection>(
              showSelectedIcon: false,
              segments: [
                ButtonSegment(
                  value: _MidiCatalogSection.presets,
                  icon: const Icon(Icons.piano, size: 16),
                  label: Text('Presets (${filtered.length})'),
                ),
                ButtonSegment(
                  value: _MidiCatalogSection.devices,
                  icon: const Icon(Icons.cable, size: 16),
                  label: Text('Geräte (${allDevices.length})'),
                ),
              ],
              selected: {_section},
              onSelectionChanged: (s) {
                setState(() => _section = s.first);
                if (s.first == _MidiCatalogSection.devices) {
                  _refreshPorts();
                }
              },
            ),
            if (_section == _MidiCatalogSection.presets)
              Wrap(
                spacing: 6,
                runSpacing: 6,
                children: [
                  FilledButton.icon(
                    onPressed: () => _createPreset(isOsc: false),
                    icon: const Icon(Icons.add, size: 16),
                    label: const Text('Neues MIDI'),
                  ),
                  FilledButton.tonalIcon(
                    onPressed: () => _createPreset(isOsc: true),
                    icon: const Icon(Icons.wifi_tethering, size: 16),
                    label: const Text('Neues OSC'),
                  ),
                ],
              )
            else
              Wrap(
                spacing: 6,
                runSpacing: 6,
                children: [
                  if (widget.midiOutputService != null)
                    OutlinedButton.icon(
                      onPressed: _openBluetoothMidi,
                      icon: const Icon(Icons.bluetooth_audio, size: 16),
                      label: const Text('Bluetooth-MIDI'),
                    ),
                  FilledButton.icon(
                    onPressed: () => _editDeviceModal(),
                    icon: const Icon(Icons.add, size: 16),
                    label: const Text('Gerät hinzufügen'),
                  ),
                ],
              ),
          ],
        ),
        const SizedBox(height: 8),
        if (_section == _MidiCatalogSection.devices)
          Expanded(child: _buildDevicesView(allDevices))
        else ...[
          // Structured Filter Toolbar
          Container(
            padding: const EdgeInsets.all(10),
            decoration: BoxDecoration(
              color: StageColors.bgMain,
              borderRadius: BorderRadius.circular(10),
              border: Border.all(color: StageColors.border),
            ),
            child: Wrap(
              spacing: 8,
              runSpacing: 8,
              crossAxisAlignment: WrapCrossAlignment.center,
              children: [
                SizedBox(
                  width: 240,
                  child: TextField(
                      onChanged: (v) => setState(() => _query = v),
                      decoration: const InputDecoration(
                        hintText: 'Suche Preset, Gerät, MSB/LSB/PC, OSC...',
                        prefixIcon: Icon(Icons.search, size: 18),
                      ),
                    ),
                  ),
                  SegmentedButton<_CatalogKindFilter>(
                    showSelectedIcon: false,
                    segments: const [
                      ButtonSegment(
                          value: _CatalogKindFilter.all, label: Text('Alle')),
                      ButtonSegment(
                          value: _CatalogKindFilter.midi, label: Text('MIDI')),
                      ButtonSegment(
                          value: _CatalogKindFilter.osc, label: Text('OSC')),
                    ],
                    selected: {_kindFilter},
                    onSelectionChanged: (s) =>
                        setState(() => _kindFilter = s.first),
                  ),
                  SizedBox(
                    width: 145,
                    child: DropdownButtonFormField<String>(
                      initialValue: _userFilter,
                      isExpanded: true,
                      decoration: const InputDecoration(labelText: 'User'),
                      items: [
                        const DropdownMenuItem(
                            value: '__ALL__', child: Text('Alle')),
                        ...repo.db.users.map((u) => DropdownMenuItem(
                              value: u.id,
                              child: Text(u.displayName),
                            )),
                      ],
                      onChanged: (v) =>
                          setState(() => _userFilter = v ?? '__ALL__'),
                    ),
                  ),
                  SizedBox(
                    width: 180,
                    child: DropdownButtonFormField<String>(
                      initialValue: allDevices.any((d) => d.id == _deviceFilter)
                          ? _deviceFilter
                          : '__ALL__',
                      isExpanded: true,
                      decoration: const InputDecoration(labelText: 'Gerät'),
                      items: [
                        const DropdownMenuItem(
                            value: '__ALL__', child: Text('Alle Geräte')),
                        ...allDevices.map((d) => DropdownMenuItem(
                              value: d.id,
                              child: Text(
                                '${d.isOsc ? '[OSC] ' : ''}${d.name}',
                                overflow: TextOverflow.ellipsis,
                              ),
                            )),
                      ],
                      onChanged: (v) =>
                          setState(() => _deviceFilter = v ?? '__ALL__'),
                    ),
                  ),
                ],
              ),
            ),
            const SizedBox(height: 10),

            // Structured Card List
            Expanded(
              child: filtered.isEmpty
                  ? Center(
                      child: Text(
                        'Keine Presets für diesen Filter gefunden.',
                        style: TextStyle(color: StageColors.textMuted),
                      ),
                    )
                  : ListView.separated(
                      itemCount: filtered.length,
                      separatorBuilder: (_, _) => const SizedBox(height: 8),
                      itemBuilder: (_, i) {
                        final p = filtered[i];
                        final usedCount =
                            repo.songsUsingMidiPreset(p.id).length;
                        final devices = p.referencedDeviceNames;

                        return Container(
                          padding: const EdgeInsets.all(11),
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
                                  Icon(
                                    p.isOscPreset
                                        ? Icons.wifi_tethering
                                        : Icons.piano,
                                    size: 18,
                                    color: p.isOscPreset
                                        ? StageColors.green
                                        : StageColors.purple,
                                  ),
                                  const SizedBox(width: 8),
                                  Expanded(
                                    child: Text(
                                      p.name,
                                      style: const TextStyle(
                                        fontWeight: FontWeight.w700,
                                        fontSize: 13.5,
                                      ),
                                      overflow: TextOverflow.ellipsis,
                                    ),
                                  ),
                                  // Prominent Device Badge(s)
                                  ...devices.map((dev) => Container(
                                        margin: const EdgeInsets.only(left: 6),
                                        padding: const EdgeInsets.symmetric(
                                          horizontal: 7,
                                          vertical: 2,
                                        ),
                                        decoration: BoxDecoration(
                                          color: (p.isOscPreset
                                                  ? StageColors.green
                                                  : StageColors.cyan)
                                              .withValues(alpha: 0.14),
                                          borderRadius:
                                              BorderRadius.circular(10),
                                          border: Border.all(
                                            color: (p.isOscPreset
                                                    ? StageColors.green
                                                    : StageColors.cyan)
                                                .withValues(alpha: 0.45),
                                          ),
                                        ),
                                        child: Text(
                                          dev,
                                          style: TextStyle(
                                            fontSize: 10.5,
                                            fontWeight: FontWeight.w700,
                                            color: p.isOscPreset
                                                ? StageColors.green
                                                : StageColors.cyan,
                                          ),
                                        ),
                                      )),
                                  if (p.users.isNotEmpty)
                                    Container(
                                      margin: const EdgeInsets.only(left: 6),
                                      padding: const EdgeInsets.symmetric(
                                        horizontal: 7,
                                        vertical: 2,
                                      ),
                                      decoration: BoxDecoration(
                                        color: StageColors.bgElevated,
                                        borderRadius: BorderRadius.circular(10),
                                      ),
                                      child: Text(
                                        p.users.join(', '),
                                        style: TextStyle(
                                          fontSize: 10.5,
                                          color: StageColors.textMuted,
                                        ),
                                      ),
                                    ),
                                  if (usedCount > 0)
                                    Container(
                                      margin: const EdgeInsets.only(left: 6),
                                      padding: const EdgeInsets.symmetric(
                                        horizontal: 7,
                                        vertical: 2,
                                      ),
                                      decoration: BoxDecoration(
                                        color: StageColors.bgElevated,
                                        borderRadius: BorderRadius.circular(10),
                                      ),
                                      child: Text(
                                        '$usedCount Song(s)',
                                        style: TextStyle(
                                          fontSize: 10.5,
                                          color: StageColors.textMuted,
                                        ),
                                      ),
                                    ),
                                  const SizedBox(width: 4),
                                  if (!p.isOscPreset &&
                                      widget.midiOutputService != null)
                                    IconButton(
                                      tooltip: 'MIDI-Befehle jetzt senden (Test)',
                                      visualDensity: VisualDensity.compact,
                                      icon: Icon(
                                        Icons.send_rounded,
                                        size: 17,
                                        color: StageColors.green,
                                      ),
                                      onPressed: () async {
                                        final report = await widget
                                            .midiOutputService!
                                            .sendPreset(p, repo.db.midiDevices);
                                        if (context.mounted) {
                                          ScaffoldMessenger.of(context)
                                              .showSnackBar(
                                            SnackBar(
                                              content: Text(
                                                '${p.name}: ${report.toUserMessage()}',
                                              ),
                                              duration:
                                                  const Duration(seconds: 3),
                                            ),
                                          );
                                        }
                                      },
                                    ),
                                  IconButton(
                                    tooltip: 'Bearbeiten',
                                    visualDensity: VisualDensity.compact,
                                    icon: const Icon(Icons.edit_outlined,
                                        size: 18),
                                    onPressed: () => _editPreset(p),
                                  ),
                                  IconButton(
                                    tooltip: 'Duplizieren',
                                    visualDensity: VisualDensity.compact,
                                    icon: const Icon(Icons.copy_outlined,
                                        size: 17),
                                    onPressed: () => _duplicatePreset(p),
                                  ),
                                  IconButton(
                                    tooltip: 'Global löschen',
                                    visualDensity: VisualDensity.compact,
                                    icon: Icon(
                                      Icons.delete_outline,
                                      size: 18,
                                      color: StageColors.red,
                                    ),
                                    onPressed: () async {
                                      final ok = await showDialog<bool>(
                                        context: context,
                                        builder: (ctx) => AlertDialog(
                                          title: const Text('Preset löschen?'),
                                          content: Text(
                                            '"${p.name}" wird aus dem Katalog und aus $usedCount Song(s) entfernt.',
                                          ),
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
                                                backgroundColor:
                                                    StageColors.red,
                                              ),
                                              child: const Text('Löschen'),
                                            ),
                                          ],
                                        ),
                                      );
                                      if (ok == true) {
                                        await repo
                                            .deleteMidiPresetGlobally(p.id);
                                        if (mounted) setState(() {});
                                      }
                                    },
                                  ),
                                ],
                              ),
                              const SizedBox(height: 8),
                              Wrap(
                                spacing: 6,
                                runSpacing: 6,
                                children: [
                                  if (p.isOscPreset)
                                    OscCommandBlockPill(
                                      deviceName: p.deviceName,
                                      address: p.oscAddress,
                                      arg: p.oscArg,
                                    ),
                                  ...p.steps.map(
                                    (s) => MidiStepBlockPill(
                                      step: s,
                                      compact: true,
                                    ),
                                  ),
                                  if (!p.isOscPreset && p.steps.isEmpty)
                                    Text(
                                      'Noch keine Befehlsblöcke definiert.',
                                      style: TextStyle(
                                        fontSize: 11.5,
                                        color: StageColors.textMuted,
                                      ),
                                    ),
                                ],
                              ),
                            ],
                          ),
                        );
                      },
                    ),
            ),
        ],
      ],
    );
  }
}
