import 'package:flutter/material.dart';
import 'package:uuid/uuid.dart';

import '../../data/stagebook_repository.dart';
import '../../models/stagebook_models.dart';
import '../../network/stageplayer_client.dart';
import '../theme/stage_theme.dart';

/// Opens the reusable unified preset editor (MSB/LSB/PC in one command + CC + Delay,
/// or OSC address/argument editing when [allowOscEdit] is true).
Future<MidiPreset?> showMidiPresetEditDialog(
  BuildContext context, {
  required StageBookRepository repository,
  required MidiPreset preset,
  bool allowOscEdit = false,
}) {
  return showDialog<MidiPreset>(
    context: context,
    builder: (ctx) => _MidiPresetEditDialog(
      repository: repository,
      preset: preset,
      allowOscEdit: allowOscEdit,
    ),
  );
}

/// Full editor for StagePlayer Pro OSC settings and per-user MIDI presets/steps
/// attached to a single song.
class MidiOscEditorDialog extends StatefulWidget {
  const MidiOscEditorDialog({
    super.key,
    required this.repository,
    required this.song,
    required this.stagePlayerClient,
  });

  final StageBookRepository repository;
  final Song song;
  final StagePlayerClient stagePlayerClient;

  @override
  State<MidiOscEditorDialog> createState() => _MidiOscEditorDialogState();
}

class _MidiOscEditorDialogState extends State<MidiOscEditorDialog> {
  final _uuid = const Uuid();
  late final TextEditingController _oscNameCtrl;
  late final TextEditingController _oscIdCtrl;
  bool _showAllBandPresets = false;
  String? _oscFeedback;

  @override
  void initState() {
    super.initState();
    _oscNameCtrl = TextEditingController(text: widget.song.stagePlayerSongName);
    _oscIdCtrl = TextEditingController(
      text: widget.song.stagePlayerSongId?.toString() ?? '',
    );
  }

  @override
  void dispose() {
    _oscNameCtrl.dispose();
    _oscIdCtrl.dispose();
    super.dispose();
  }

  Future<void> _saveOscFields() async {
    widget.song.stagePlayerSongName = _oscNameCtrl.text.trim();
    final parsedId = int.tryParse(_oscIdCtrl.text.trim());
    widget.song.stagePlayerSongId =
        (parsedId != null && parsedId > 0) ? parsedId : null;
    await widget.repository.upsertSong(widget.song);
    if (!mounted) return;
    setState(() => _oscFeedback = 'OSC-Verknüpfung gespeichert.');
  }

  Future<void> _testOscSend() async {
    final name = _oscNameCtrl.text.trim();
    final id = int.tryParse(_oscIdCtrl.text.trim());
    var ok = false;
    if (name.isNotEmpty) {
      ok = await widget.stagePlayerClient.sendSelectSongByName(name);
    } else if (id != null && id > 0) {
      ok = await widget.stagePlayerClient.sendSelectSongById(id);
    }
    if (!mounted) return;
    setState(() {
      _oscFeedback = ok
          ? 'OSC-Befehl an StagePlayer Pro gesendet.'
          : 'Bitte Songname oder Song-ID eintragen (oder Verbindung prüfen).';
    });
  }

  Future<void> _pickFromStagePlayerLibrary() async {
    final lib = widget.stagePlayerClient.status.librarySongNames;
    if (lib.isEmpty) {
      setState(() => _oscFeedback =
          'StagePlayer-Bibliothek noch nicht geladen (StagePlayer Pro verbinden).');
      return;
    }
    final filterCtrl = TextEditingController();
    final picked = await showDialog<String>(
      context: context,
      builder: (ctx) => StatefulBuilder(
        builder: (ctx, setDlgState) {
          final q = filterCtrl.text.trim().toLowerCase();
          final filtered = q.isEmpty
              ? lib
              : lib.where((s) => s.toLowerCase().contains(q)).toList();
          return AlertDialog(
            title: const Text('Song aus StagePlayer-Bibliothek'),
            content: SizedBox(
              width: 440,
              height: 420,
              child: Column(
                children: [
                  TextField(
                    controller: filterCtrl,
                    autofocus: true,
                    onChanged: (_) => setDlgState(() {}),
                    decoration: const InputDecoration(
                      hintText: 'Filtern...',
                      prefixIcon: Icon(Icons.search, size: 18),
                    ),
                  ),
                  const SizedBox(height: 8),
                  Expanded(
                    child: ListView.builder(
                      itemCount: filtered.length,
                      itemBuilder: (_, i) => ListTile(
                        dense: true,
                        title: Text(filtered[i]),
                        onTap: () => Navigator.pop(ctx, filtered[i]),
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
            ],
          );
        },
      ),
    );
    if (picked != null && picked.isNotEmpty) {
      setState(() => _oscNameCtrl.text = picked);
      await _saveOscFields();
    }
  }

  Future<void> _attachFromCatalog() async {
    final repo = widget.repository;
    final presets = repo.db.midiPresets.values
        .where((p) => p.active && !p.isOscPreset && !widget.song.midiPresetIds.contains(p.id))
        .toList()
      ..sort((a, b) => a.name.toLowerCase().compareTo(b.name.toLowerCase()));

    final filterCtrl = TextEditingController();
    final picked = await showDialog<MidiPreset>(
      context: context,
      builder: (ctx) => StatefulBuilder(
        builder: (ctx, setDlgState) {
          final q = filterCtrl.text.trim().toLowerCase();
          final filtered = q.isEmpty
              ? presets
              : presets
                  .where((p) =>
                      p.name.toLowerCase().contains(q) ||
                      p.toSummaryString().toLowerCase().contains(q))
                  .toList();
          return AlertDialog(
            title: const Text('MIDI-Preset aus Katalog zuweisen'),
            content: SizedBox(
              width: 540,
              height: 440,
              child: Column(
                children: [
                  TextField(
                    controller: filterCtrl,
                    autofocus: true,
                    onChanged: (_) => setDlgState(() {}),
                    decoration: const InputDecoration(
                      hintText: 'Suche Preset-Name oder PC/CC...',
                      prefixIcon: Icon(Icons.search, size: 18),
                    ),
                  ),
                  const SizedBox(height: 8),
                  Expanded(
                    child: ListView.builder(
                      itemCount: filtered.length,
                      itemBuilder: (_, i) {
                        final p = filtered[i];
                        return ListTile(
                          dense: true,
                          title: Text(p.name),
                          subtitle: Text(
                            p.toSummaryString(),
                            maxLines: 1,
                            overflow: TextOverflow.ellipsis,
                          ),
                          trailing: Text(
                            p.users.join(', '),
                            style: const TextStyle(
                              fontSize: 11,
                              color: StageColors.textMuted,
                            ),
                          ),
                          onTap: () => Navigator.pop(ctx, p),
                        );
                      },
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
            ],
          );
        },
      ),
    );
    if (picked != null) {
      await repo.attachExistingMidiPresetToSong(widget.song, picked.id);
      if (mounted) setState(() {});
    }
  }

  Future<void> _openPresetEditor({
    MidiPreset? existing,
    bool fm9Template = false,
  }) async {
    final repo = widget.repository;
    final activeUser = repo.activeUser;

    MidiPreset draft;
    if (existing != null) {
      draft = MidiPreset.fromJson(existing.toJson());
    } else if (fm9Template) {
      final fm9Dev = repo.db.midiDevices.values.cast<MidiDevice?>().firstWhere(
            (d) => (d?.name.toLowerCase().contains('fm9') ?? false),
            orElse: () => null,
          );
      final devId = fm9Dev?.id ?? 'FM9';
      final devName = fm9Dev?.name ?? 'FM9';
      final ch = fm9Dev?.channel ?? 7;
      draft = MidiPreset(
        id: 'preset_${_uuid.v4()}',
        name: '${widget.song.title} FM9',
        users: [activeUser.id],
        steps: [
          MidiCommandStep(
            type: MidiStepType.programChange,
            deviceId: devId,
            deviceName: devName,
            channel: ch,
            bankLsb: 0,
            number: 0,
          ),
          MidiCommandStep(
            type: MidiStepType.delayMs,
            deviceId: devId,
            deviceName: devName,
            delayMs: 40,
          ),
          MidiCommandStep(
            type: MidiStepType.controlChange,
            deviceId: devId,
            deviceName: devName,
            channel: ch,
            number: 20,
            value: 0,
          ),
        ],
      );
    } else {
      draft = MidiPreset(
        id: 'preset_${_uuid.v4()}',
        name: '${widget.song.title} (${activeUser.displayName})',
        users: [activeUser.id],
      );
    }

    final saved = await showMidiPresetEditDialog(
      context,
      repository: repo,
      preset: draft,
    );
    if (saved != null) {
      await repo.upsertMidiPresetForSong(widget.song, saved);
      if (mounted) setState(() {});
    }
  }

  @override
  Widget build(BuildContext context) {
    final repo = widget.repository;
    final activeUser = repo.activeUser;
    final allSongPresets = widget.song.midiPresetIds
        .map((id) => repo.db.midiPresets[id])
        .whereType<MidiPreset>()
        .where((p) => p.active && !p.isOscPreset)
        .toList();

    final visiblePresets = _showAllBandPresets
        ? allSongPresets
        : allSongPresets.where((p) => p.appliesToUser(activeUser.id)).toList();

    return AlertDialog(
      title: Row(
        children: [
          const Icon(Icons.piano, color: StageColors.purple),
          const SizedBox(width: 8),
          Expanded(
            child: Text(
              'MIDI & OSC bearbeiten: "${widget.song.title}"',
              overflow: TextOverflow.ellipsis,
            ),
          ),
        ],
      ),
      content: SizedBox(
        width: 720,
        height: 540,
        child: SingleChildScrollView(
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              // === SECTION 1: STAGEPLAYER PRO OSC ===
              Container(
                padding: const EdgeInsets.all(12),
                decoration: BoxDecoration(
                  color: StageColors.bgMain,
                  borderRadius: BorderRadius.circular(8),
                  border: Border.all(color: StageColors.border),
                ),
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    const Row(
                      children: [
                        Icon(Icons.link, size: 16, color: StageColors.green),
                        SizedBox(width: 6),
                        Text(
                          'StagePlayer Pro OSC (/stageplayer/song)',
                          style: TextStyle(fontWeight: FontWeight.w700),
                        ),
                      ],
                    ),
                    const SizedBox(height: 10),
                    Row(
                      children: [
                        Expanded(
                          flex: 3,
                          child: TextField(
                            controller: _oscNameCtrl,
                            decoration: const InputDecoration(
                              labelText: 'Songname / Ordnername',
                              hintText: 'z.B. 99 Luftballons',
                            ),
                          ),
                        ),
                        const SizedBox(width: 8),
                        Expanded(
                          child: TextField(
                            controller: _oscIdCtrl,
                            keyboardType: TextInputType.number,
                            decoration: const InputDecoration(
                              labelText: 'Song-ID (opt.)',
                            ),
                          ),
                        ),
                      ],
                    ),
                    const SizedBox(height: 8),
                    Wrap(
                      spacing: 8,
                      runSpacing: 6,
                      children: [
                        FilledButton.icon(
                          onPressed: _saveOscFields,
                          icon: const Icon(Icons.save, size: 16),
                          label: const Text('OSC speichern'),
                        ),
                        OutlinedButton.icon(
                          onPressed: _pickFromStagePlayerLibrary,
                          icon: const Icon(Icons.library_music, size: 16),
                          label: const Text('Aus Bibliothek wählen'),
                        ),
                        OutlinedButton.icon(
                          onPressed: _testOscSend,
                          icon: const Icon(Icons.send, size: 16),
                          label: const Text('OSC testen'),
                        ),
                      ],
                    ),
                    if (_oscFeedback != null)
                      Padding(
                        padding: const EdgeInsets.only(top: 6),
                        child: Text(
                          _oscFeedback!,
                          style: const TextStyle(
                            fontSize: 12,
                            color: StageColors.cyan,
                          ),
                        ),
                      ),
                  ],
                ),
              ),
              const SizedBox(height: 16),

              // === SECTION 2: MIDI PRESETS ===
              Row(
                children: [
                  const Text(
                    'MIDI-Presets für diesen Song',
                    style: TextStyle(fontSize: 15, fontWeight: FontWeight.w700),
                  ),
                  const Spacer(),
                  FilterChip(
                    label: Text(
                      _showAllBandPresets
                          ? 'Alle Band-Presets (${allSongPresets.length})'
                          : 'Nur ${activeUser.displayName}',
                    ),
                    selected: _showAllBandPresets,
                    onSelected: (v) => setState(() => _showAllBandPresets = v),
                  ),
                ],
              ),
              const SizedBox(height: 8),
              Wrap(
                spacing: 8,
                runSpacing: 6,
                children: [
                  FilledButton.tonalIcon(
                    onPressed: () => _openPresetEditor(),
                    icon: const Icon(Icons.add, size: 16),
                    label: const Text('Neues MIDI-Preset'),
                  ),
                  OutlinedButton.icon(
                    onPressed: () => _openPresetEditor(fm9Template: true),
                    icon: const Icon(Icons.bolt, size: 16),
                    label: const Text('FM9 Preset + Scene Vorlage'),
                  ),
                  OutlinedButton.icon(
                    onPressed: _attachFromCatalog,
                    icon: const Icon(Icons.playlist_add, size: 16),
                    label: const Text('Aus Katalog zuweisen'),
                  ),
                ],
              ),
              const SizedBox(height: 10),
              if (visiblePresets.isEmpty)
                Container(
                  padding: const EdgeInsets.all(20),
                  decoration: BoxDecoration(
                    color: StageColors.bgMain,
                    borderRadius: BorderRadius.circular(8),
                    border: Border.all(color: StageColors.border),
                  ),
                  child: Text(
                    _showAllBandPresets
                        ? 'Noch keine MIDI-Presets an diesem Song.'
                        : 'Keine MIDI-Presets für "${activeUser.displayName}".\nLege oben ein neues Preset an oder weise eines aus dem Katalog zu.',
                    textAlign: TextAlign.center,
                    style: const TextStyle(color: StageColors.textMuted),
                  ),
                )
              else
                ...visiblePresets.map((preset) {
                  return Container(
                    margin: const EdgeInsets.only(bottom: 8),
                    padding: const EdgeInsets.all(10),
                    decoration: BoxDecoration(
                      color: StageColors.bgMain,
                      borderRadius: BorderRadius.circular(8),
                      border: Border.all(color: StageColors.border),
                    ),
                    child: Column(
                      crossAxisAlignment: CrossAxisAlignment.start,
                      children: [
                        Row(
                          children: [
                            Expanded(
                              child: Text(
                                preset.name,
                                style: const TextStyle(
                                  fontWeight: FontWeight.w700,
                                  color: StageColors.cyan,
                                ),
                              ),
                            ),
                            if (preset.users.isNotEmpty)
                              Text(
                                preset.users.join(', '),
                                style: const TextStyle(
                                  fontSize: 11,
                                  color: StageColors.textMuted,
                                ),
                              ),
                            IconButton(
                              tooltip: 'Preset bearbeiten',
                              icon: const Icon(Icons.edit_outlined, size: 18),
                              onPressed: () =>
                                  _openPresetEditor(existing: preset),
                            ),
                            IconButton(
                              tooltip: 'Preset vom Song entfernen',
                              icon: const Icon(
                                Icons.delete_outline,
                                size: 18,
                                color: StageColors.red,
                              ),
                              onPressed: () async {
                                await repo.removeMidiPresetFromSong(
                                  widget.song,
                                  preset.id,
                                );
                                if (mounted) setState(() {});
                              },
                            ),
                          ],
                        ),
                        if (preset.steps.isEmpty)
                          const Text(
                            'Keine MIDI-Befehle definiert.',
                            style: TextStyle(
                              fontSize: 12,
                              color: StageColors.textMuted,
                            ),
                          )
                        else
                          Wrap(
                            spacing: 6,
                            runSpacing: 4,
                            children: preset.steps
                                .map((s) => Chip(
                                      visualDensity: VisualDensity.compact,
                                      label: Text(
                                        s.toReadableString(),
                                        style: const TextStyle(fontSize: 11),
                                      ),
                                    ))
                                .toList(),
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
        FilledButton(
          onPressed: () => Navigator.pop(context),
          child: const Text('Fertig'),
        ),
      ],
    );
  }
}

class _MidiPresetEditDialog extends StatefulWidget {
  const _MidiPresetEditDialog({
    required this.repository,
    required this.preset,
    this.allowOscEdit = false,
  });

  final StageBookRepository repository;
  final MidiPreset preset;
  final bool allowOscEdit;

  @override
  State<_MidiPresetEditDialog> createState() => _MidiPresetEditDialogState();
}

class _MidiPresetEditDialogState extends State<_MidiPresetEditDialog> {
  final _uuid = const Uuid();
  late final TextEditingController _nameCtrl;
  late final TextEditingController _oscAddrCtrl;
  late final TextEditingController _oscArgCtrl;
  late List<String> _users;
  late List<MidiCommandStep> _steps;

  @override
  void initState() {
    super.initState();
    _nameCtrl = TextEditingController(text: widget.preset.name);
    _oscAddrCtrl = TextEditingController(text: widget.preset.oscAddress);
    _oscArgCtrl = TextEditingController(text: widget.preset.oscArg);
    _users = List<String>.from(widget.preset.users);
    _steps = List<MidiCommandStep>.from(widget.preset.steps);
  }

  @override
  void dispose() {
    _nameCtrl.dispose();
    _oscAddrCtrl.dispose();
    _oscArgCtrl.dispose();
    super.dispose();
  }

  Future<void> _addNewDevice() async {
    final nameCtrl = TextEditingController();
    final chCtrl = TextEditingController(text: '1');
    final created = await showDialog<MidiDevice>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: const Text('Neues MIDI-Gerät'),
        content: Column(
          mainAxisSize: MainAxisSize.min,
          children: [
            TextField(
              controller: nameCtrl,
              autofocus: true,
              decoration: const InputDecoration(
                labelText: 'Gerätename (z.B. FM9, Nord, TD-12)',
              ),
            ),
            const SizedBox(height: 10),
            TextField(
              controller: chCtrl,
              keyboardType: TextInputType.number,
              decoration: const InputDecoration(
                labelText: 'Standard MIDI-Kanal (1–16)',
              ),
            ),
          ],
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.pop(ctx),
            child: const Text('Abbrechen'),
          ),
          FilledButton(
            onPressed: () {
              final n = nameCtrl.text.trim();
              if (n.isEmpty) return;
              final ch = (int.tryParse(chCtrl.text.trim()) ?? 1).clamp(1, 16);
              Navigator.pop(
                ctx,
                MidiDevice(
                  id: 'dev_${_uuid.v4().substring(0, 8)}',
                  name: n,
                  channel: ch,
                  users: [widget.repository.activeUser.id],
                ),
              );
            },
            child: const Text('Anlegen'),
          ),
        ],
      ),
    );
    if (created != null) {
      await widget.repository.upsertMidiDevice(created);
      if (mounted) setState(() {});
    }
  }

  Future<void> _editStep({MidiCommandStep? existing, int? index}) async {
    final devices = widget.repository.db.midiDevices.values.toList()
      ..sort((a, b) => a.name.toLowerCase().compareTo(b.name.toLowerCase()));

    var stepType = existing?.type == MidiStepType.bankMsb ||
            existing?.type == MidiStepType.bankLsb
        ? MidiStepType.programChange
        : (existing?.type ?? MidiStepType.programChange);
    var selectedDevId = existing?.deviceId.isNotEmpty == true
        ? existing!.deviceId
        : (devices.isNotEmpty ? devices.first.id : '');
    final chCtrl = TextEditingController(
      text: (existing?.channel ??
              (devices.isNotEmpty ? devices.first.channel : 1))
          .toString(),
    );
    final msbCtrl = TextEditingController(
      text: existing?.bankMsb?.toString() ??
          (existing?.type == MidiStepType.bankMsb
              ? existing!.value.toString()
              : ''),
    );
    final lsbCtrl = TextEditingController(
      text: existing?.bankLsb?.toString() ??
          (existing?.type == MidiStepType.bankLsb
              ? existing!.value.toString()
              : ''),
    );
    final numCtrl = TextEditingController(
      text: (existing?.number ?? 0).toString(),
    );
    final valCtrl = TextEditingController(
      text: (existing?.value ?? 0).toString(),
    );
    final delayCtrl = TextEditingController(
      text: (existing?.delayMs ?? 40).toString(),
    );

    final result = await showDialog<MidiCommandStep>(
      context: context,
      builder: (ctx) => StatefulBuilder(
        builder: (ctx, setDlgState) {
          final isDelay = stepType == MidiStepType.delayMs;
          final isPc = stepType == MidiStepType.programChange;
          return AlertDialog(
            title: Text(
              existing == null
                  ? 'MIDI-Befehl hinzufügen'
                  : 'MIDI-Befehl bearbeiten',
            ),
            content: SizedBox(
              width: 460,
              child: Column(
                mainAxisSize: MainAxisSize.min,
                children: [
                  DropdownButtonFormField<MidiStepType>(
                    initialValue: stepType,
                    decoration: const InputDecoration(labelText: 'Befehlstyp'),
                    items: const [
                      DropdownMenuItem(
                        value: MidiStepType.programChange,
                        child: Text('Program Change (MSB / LSB / PC)'),
                      ),
                      DropdownMenuItem(
                        value: MidiStepType.controlChange,
                        child: Text('Control Change (CC / Scene)'),
                      ),
                      DropdownMenuItem(
                        value: MidiStepType.delayMs,
                        child: Text('Pause / Delay (ms)'),
                      ),
                    ],
                    onChanged: (v) {
                      if (v != null) setDlgState(() => stepType = v);
                    },
                  ),
                  const SizedBox(height: 10),
                  if (isDelay)
                    TextField(
                      controller: delayCtrl,
                      keyboardType: TextInputType.number,
                      decoration: const InputDecoration(
                        labelText: 'Wartezeit in Millisekunden (z.B. 40)',
                      ),
                    )
                  else ...[
                    Row(
                      children: [
                        Expanded(
                          child: DropdownButtonFormField<String>(
                            initialValue:
                                devices.any((d) => d.id == selectedDevId)
                                    ? selectedDevId
                                    : null,
                            isExpanded: true,
                            decoration:
                                const InputDecoration(labelText: 'Gerät'),
                            items: devices
                                .map((d) => DropdownMenuItem(
                                      value: d.id,
                                      child:
                                          Text('${d.name} (Ch ${d.channel})'),
                                    ))
                                .toList(),
                            onChanged: (v) {
                              if (v == null) return;
                              final dev =
                                  devices.firstWhere((d) => d.id == v);
                              setDlgState(() {
                                selectedDevId = v;
                                chCtrl.text = dev.channel.toString();
                              });
                            },
                          ),
                        ),
                        const SizedBox(width: 6),
                        IconButton(
                          tooltip: 'Neues MIDI-Gerät anlegen',
                          icon: const Icon(Icons.add_circle_outline),
                          onPressed: () async {
                            await _addNewDevice();
                            if (ctx.mounted) Navigator.pop(ctx);
                          },
                        ),
                      ],
                    ),
                    const SizedBox(height: 10),
                    if (isPc) ...[
                      Row(
                        children: [
                          Expanded(
                            child: TextField(
                              controller: chCtrl,
                              keyboardType: TextInputType.number,
                              decoration: const InputDecoration(
                                labelText: 'Kanal (1–16)',
                              ),
                            ),
                          ),
                          const SizedBox(width: 8),
                          Expanded(
                            child: TextField(
                              controller: msbCtrl,
                              keyboardType: TextInputType.number,
                              decoration: const InputDecoration(
                                labelText: 'MSB (opt.)',
                              ),
                            ),
                          ),
                          const SizedBox(width: 8),
                          Expanded(
                            child: TextField(
                              controller: lsbCtrl,
                              keyboardType: TextInputType.number,
                              decoration: const InputDecoration(
                                labelText: 'LSB (opt.)',
                              ),
                            ),
                          ),
                          const SizedBox(width: 8),
                          Expanded(
                            child: TextField(
                              controller: numCtrl,
                              keyboardType: TextInputType.number,
                              decoration: const InputDecoration(
                                labelText: 'PC (0–127)',
                              ),
                            ),
                          ),
                        ],
                      ),
                    ] else ...[
                      Row(
                        children: [
                          Expanded(
                            child: TextField(
                              controller: chCtrl,
                              keyboardType: TextInputType.number,
                              decoration: const InputDecoration(
                                labelText: 'Kanal (1–16)',
                              ),
                            ),
                          ),
                          const SizedBox(width: 8),
                          Expanded(
                            child: TextField(
                              controller: numCtrl,
                              keyboardType: TextInputType.number,
                              decoration: const InputDecoration(
                                labelText: 'CC-Nr.',
                              ),
                            ),
                          ),
                          const SizedBox(width: 8),
                          Expanded(
                            child: TextField(
                              controller: valCtrl,
                              keyboardType: TextInputType.number,
                              decoration: const InputDecoration(
                                labelText: 'Wert (0–127)',
                              ),
                            ),
                          ),
                        ],
                      ),
                    ],
                  ],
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
                  final dev = devices.cast<MidiDevice?>().firstWhere(
                        (d) => d?.id == selectedDevId,
                        orElse: () => null,
                      );
                  int? parseOptBank(String raw) {
                    final t = raw.trim();
                    if (t.isEmpty) return null;
                    return (int.tryParse(t) ?? 0).clamp(0, 127);
                  }

                  Navigator.pop(
                    ctx,
                    MidiCommandStep(
                      type: stepType,
                      deviceId: dev?.id ?? selectedDevId,
                      deviceName: dev?.name ?? selectedDevId,
                      channel:
                          (int.tryParse(chCtrl.text.trim()) ?? 1).clamp(1, 16),
                      bankMsb: isPc ? parseOptBank(msbCtrl.text) : null,
                      bankLsb: isPc ? parseOptBank(lsbCtrl.text) : null,
                      number:
                          (int.tryParse(numCtrl.text.trim()) ?? 0).clamp(0, 127),
                      value:
                          (int.tryParse(valCtrl.text.trim()) ?? 0).clamp(0, 127),
                      delayMs: (int.tryParse(delayCtrl.text.trim()) ?? 40)
                          .clamp(0, 2000),
                    ),
                  );
                },
                child: const Text('Übernehmen'),
              ),
            ],
          );
        },
      ),
    );

    if (result != null) {
      setState(() {
        if (index != null) {
          _steps[index] = result;
        } else {
          _steps.add(result);
        }
      });
    }
  }

  @override
  Widget build(BuildContext context) {
    final allUsers = widget.repository.db.users;
    final showOscSection =
        widget.allowOscEdit || widget.preset.oscAddress.isNotEmpty;

    return AlertDialog(
      title: Text(
        showOscSection ? 'MIDI-/OSC-Preset bearbeiten' : 'MIDI-Preset bearbeiten',
      ),
      content: SizedBox(
        width: 600,
        height: 500,
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            TextField(
              controller: _nameCtrl,
              decoration: const InputDecoration(labelText: 'Preset-Name'),
            ),
            const SizedBox(height: 10),
            const Text(
              'Sichtbar / aktiv für:',
              style: TextStyle(fontSize: 12, color: StageColors.textMuted),
            ),
            const SizedBox(height: 4),
            Wrap(
              spacing: 6,
              children: allUsers.map((u) {
                final sel =
                    _users.any((x) => x.toLowerCase() == u.id.toLowerCase());
                return FilterChip(
                  label: Text(u.displayName),
                  selected: sel,
                  onSelected: (checked) => setState(() {
                    _users
                        .removeWhere((x) => x.toLowerCase() == u.id.toLowerCase());
                    if (checked) _users.add(u.id);
                  }),
                );
              }).toList(),
            ),
            if (showOscSection) ...[
              const SizedBox(height: 10),
              Row(
                children: [
                  Expanded(
                    child: TextField(
                      controller: _oscAddrCtrl,
                      decoration: const InputDecoration(
                        labelText: 'OSC-Adresse (opt.)',
                        hintText: '/stageplayer/song',
                      ),
                    ),
                  ),
                  const SizedBox(width: 8),
                  Expanded(
                    child: TextField(
                      controller: _oscArgCtrl,
                      decoration: const InputDecoration(
                        labelText: 'OSC-Argument',
                        hintText: 'Songname',
                      ),
                    ),
                  ),
                ],
              ),
            ],
            const SizedBox(height: 12),
            Row(
              children: [
                Text(
                  'Befehlssequenz (${_steps.length})',
                  style: const TextStyle(fontWeight: FontWeight.w700),
                ),
                const Spacer(),
                TextButton.icon(
                  onPressed: () => _editStep(),
                  icon: const Icon(Icons.add, size: 16),
                  label: const Text('Befehl hinzufügen'),
                ),
              ],
            ),
            const Divider(height: 1),
            Expanded(
              child: _steps.isEmpty
                  ? const Center(
                      child: Text(
                        'Noch keine Befehle. Tippe auf „Befehl hinzufügen“.',
                        style: TextStyle(color: StageColors.textMuted),
                      ),
                    )
                  : ListView.builder(
                      itemCount: _steps.length,
                      itemBuilder: (_, i) {
                        final s = _steps[i];
                        return ListTile(
                          dense: true,
                          title: Text('${i + 1}. ${s.toReadableString()}'),
                          trailing: Row(
                            mainAxisSize: MainAxisSize.min,
                            children: [
                              IconButton(
                                icon: const Icon(Icons.arrow_upward, size: 16),
                                onPressed: i > 0
                                    ? () => setState(() {
                                          final item = _steps.removeAt(i);
                                          _steps.insert(i - 1, item);
                                        })
                                    : null,
                              ),
                              IconButton(
                                icon:
                                    const Icon(Icons.arrow_downward, size: 16),
                                onPressed: i < _steps.length - 1
                                    ? () => setState(() {
                                          final item = _steps.removeAt(i);
                                          _steps.insert(i + 1, item);
                                        })
                                    : null,
                              ),
                              IconButton(
                                icon: const Icon(Icons.edit_outlined, size: 16),
                                onPressed: () =>
                                    _editStep(existing: s, index: i),
                              ),
                              IconButton(
                                icon: const Icon(
                                  Icons.delete_outline,
                                  size: 16,
                                  color: StageColors.red,
                                ),
                                onPressed: () =>
                                    setState(() => _steps.removeAt(i)),
                              ),
                            ],
                          ),
                        );
                      },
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
        FilledButton(
          onPressed: () {
            final name = _nameCtrl.text.trim();
            if (name.isEmpty) return;
            Navigator.pop(
              context,
              MidiPreset(
                id: widget.preset.id,
                name: name,
                users: _users,
                steps: _steps,
                oscAddress: _oscAddrCtrl.text.trim(),
                oscArg: _oscArgCtrl.text.trim(),
                notes: widget.preset.notes,
                active: true,
              ),
            );
          },
          child: const Text('Speichern'),
        ),
      ],
    );
  }
}
