import 'package:flutter/material.dart';
import 'package:uuid/uuid.dart';

import '../../data/stagebook_repository.dart';
import '../../models/stagebook_models.dart';
import '../theme/stage_theme.dart';
import 'midi_osc_editor_dialog.dart';

enum _CatalogKindFilter { all, midi, osc }

/// Searchable, filterable global catalog of all MIDI & OSC presets and MIDI devices.
class MidiOscCatalogDialog extends StatefulWidget {
  const MidiOscCatalogDialog({super.key, required this.repository});

  final StageBookRepository repository;

  @override
  State<MidiOscCatalogDialog> createState() => _MidiOscCatalogDialogState();
}

class _MidiOscCatalogDialogState extends State<MidiOscCatalogDialog> {
  final _uuid = const Uuid();
  String _query = '';
  _CatalogKindFilter _kindFilter = _CatalogKindFilter.all;
  String _userFilter = '__ALL__';
  String _deviceFilter = '__ALL__';

  Future<void> _createPreset({required bool isOsc}) async {
    final repo = widget.repository;
    final draft = MidiPreset(
      id: 'preset_${_uuid.v4()}',
      name: isOsc ? 'Neuer OSC-Befehl' : 'Neues MIDI-Preset',
      users: [repo.activeUser.id],
      oscAddress: isOsc ? '/stageplayer/song' : '',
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
      oscAddress: copy.oscAddress,
      oscArg: copy.oscArg,
      notes: copy.notes,
      active: true,
    );
    await widget.repository.upsertMidiPreset(dup);
    if (mounted) setState(() {});
  }

  Future<void> _manageDevices() async {
    final repo = widget.repository;
    await showDialog<void>(
      context: context,
      builder: (ctx) => StatefulBuilder(
        builder: (ctx, setDlgState) {
          final devices = repo.db.midiDevices.values.toList()
            ..sort((a, b) => a.name.toLowerCase().compareTo(b.name.toLowerCase()));
          return AlertDialog(
            title: const Text('MIDI-Geräte verwalten'),
            content: SizedBox(
              width: 480,
              height: 360,
              child: ListView.builder(
                itemCount: devices.length,
                itemBuilder: (_, i) {
                  final d = devices[i];
                  return ListTile(
                    dense: true,
                    leading: const Icon(Icons.cable, color: StageColors.cyan),
                    title: Text(d.name),
                    subtitle: Text(
                      'Kanal ${d.channel} • ${d.numbering}'
                      '${d.portHint.isNotEmpty ? ' • ${d.portHint}' : ''}',
                    ),
                    trailing: Text(
                      d.users.join(', '),
                      style: const TextStyle(
                        fontSize: 11,
                        color: StageColors.textMuted,
                      ),
                    ),
                  );
                },
              ),
            ),
            actions: [
              TextButton.icon(
                onPressed: () async {
                  final nameCtrl = TextEditingController();
                  final chCtrl = TextEditingController(text: '1');
                  final ok = await showDialog<bool>(
                    context: ctx,
                    builder: (c2) => AlertDialog(
                      title: const Text('Neues Gerät'),
                      content: Column(
                        mainAxisSize: MainAxisSize.min,
                        children: [
                          TextField(
                            controller: nameCtrl,
                            autofocus: true,
                            decoration: const InputDecoration(labelText: 'Name'),
                          ),
                          const SizedBox(height: 8),
                          TextField(
                            controller: chCtrl,
                            keyboardType: TextInputType.number,
                            decoration:
                                const InputDecoration(labelText: 'Kanal (1–16)'),
                          ),
                        ],
                      ),
                      actions: [
                        TextButton(
                          onPressed: () => Navigator.pop(c2, false),
                          child: const Text('Abbrechen'),
                        ),
                        FilledButton(
                          onPressed: () => Navigator.pop(c2, true),
                          child: const Text('Anlegen'),
                        ),
                      ],
                    ),
                  );
                  if (ok == true && nameCtrl.text.trim().isNotEmpty) {
                    await repo.upsertMidiDevice(MidiDevice(
                      id: 'dev_${_uuid.v4().substring(0, 8)}',
                      name: nameCtrl.text.trim(),
                      channel: (int.tryParse(chCtrl.text.trim()) ?? 1).clamp(1, 16),
                      users: [repo.activeUser.id],
                    ));
                    setDlgState(() {});
                    if (mounted) setState(() {});
                  }
                },
                icon: const Icon(Icons.add),
                label: const Text('Gerät hinzufügen'),
              ),
              FilledButton(
                onPressed: () => Navigator.pop(ctx),
                child: const Text('Fertig'),
              ),
            ],
          );
        },
      ),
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
      if (_deviceFilter != '__ALL__' &&
          !p.steps.any((s) => s.deviceId == _deviceFilter)) {
        return false;
      }
      if (q.isNotEmpty) {
        final match = p.name.toLowerCase().contains(q) ||
            p.oscArg.toLowerCase().contains(q) ||
            p.toSummaryString().toLowerCase().contains(q);
        if (!match) return false;
      }
      return true;
    }).toList()
      ..sort((a, b) => a.name.toLowerCase().compareTo(b.name.toLowerCase()));

    return AlertDialog(
      title: Row(
        children: [
          const Icon(Icons.piano, color: StageColors.purple),
          const SizedBox(width: 8),
          Text('MIDI-/OSC-Katalog (${filtered.length})'),
          const Spacer(),
          OutlinedButton.icon(
            onPressed: _manageDevices,
            icon: const Icon(Icons.cable, size: 16),
            label: Text('Geräte (${allDevices.length})'),
          ),
        ],
      ),
      content: SizedBox(
        width: (MediaQuery.sizeOf(context).width * 0.88).clamp(320.0, 920.0),
        height: (MediaQuery.sizeOf(context).height * 0.72).clamp(360.0, 580.0),
        child: Column(
          children: [
            // Search & filters
            Row(
              children: [
                Expanded(
                  flex: 2,
                  child: TextField(
                    onChanged: (v) => setState(() => _query = v),
                    decoration: const InputDecoration(
                      hintText: 'Suche Preset-Name, PC/CC, OSC-Song...',
                      prefixIcon: Icon(Icons.search, size: 18),
                    ),
                  ),
                ),
                const SizedBox(width: 8),
                SegmentedButton<_CatalogKindFilter>(
                  showSelectedIcon: false,
                  segments: const [
                    ButtonSegment(value: _CatalogKindFilter.all, label: Text('Alle')),
                    ButtonSegment(value: _CatalogKindFilter.midi, label: Text('MIDI')),
                    ButtonSegment(value: _CatalogKindFilter.osc, label: Text('OSC')),
                  ],
                  selected: {_kindFilter},
                  onSelectionChanged: (s) => setState(() => _kindFilter = s.first),
                ),
                const SizedBox(width: 8),
                SizedBox(
                  width: 140,
                  child: DropdownButtonFormField<String>(
                    initialValue: _userFilter,
                    isExpanded: true,
                    decoration: const InputDecoration(labelText: 'User'),
                    items: [
                      const DropdownMenuItem(value: '__ALL__', child: Text('Alle')),
                      ...repo.db.users.map((u) => DropdownMenuItem(
                            value: u.id,
                            child: Text(u.displayName),
                          )),
                    ],
                    onChanged: (v) => setState(() => _userFilter = v ?? '__ALL__'),
                  ),
                ),
                const SizedBox(width: 8),
                SizedBox(
                  width: 160,
                  child: DropdownButtonFormField<String>(
                    initialValue: _deviceFilter,
                    isExpanded: true,
                    decoration: const InputDecoration(labelText: 'Gerät'),
                    items: [
                      const DropdownMenuItem(value: '__ALL__', child: Text('Alle')),
                      ...allDevices.map((d) => DropdownMenuItem(
                            value: d.id,
                            child: Text(d.name, overflow: TextOverflow.ellipsis),
                          )),
                    ],
                    onChanged: (v) => setState(() => _deviceFilter = v ?? '__ALL__'),
                  ),
                ),
              ],
            ),
            const SizedBox(height: 10),
            const Divider(height: 1),
            Expanded(
              child: filtered.isEmpty
                  ? const Center(
                      child: Text(
                        'Keine Presets für diesen Filter gefunden.',
                        style: TextStyle(color: StageColors.textMuted),
                      ),
                    )
                  : ListView.separated(
                      itemCount: filtered.length,
                      separatorBuilder: (_, _) => const Divider(height: 1),
                      itemBuilder: (_, i) {
                        final p = filtered[i];
                        final usedCount = repo.songsUsingMidiPreset(p.id).length;
                        return ListTile(
                          dense: true,
                          leading: Icon(
                            p.isOscPreset ? Icons.link : Icons.piano,
                            size: 18,
                            color: p.isOscPreset
                                ? StageColors.green
                                : StageColors.purple,
                          ),
                          title: Row(
                            children: [
                              Expanded(
                                child: Text(
                                  p.name,
                                  style: const TextStyle(fontWeight: FontWeight.w600),
                                  overflow: TextOverflow.ellipsis,
                                ),
                              ),
                              if (usedCount > 0)
                                Container(
                                  padding: const EdgeInsets.symmetric(
                                    horizontal: 6,
                                    vertical: 1,
                                  ),
                                  decoration: BoxDecoration(
                                    color: StageColors.bgElevated,
                                    borderRadius: BorderRadius.circular(10),
                                  ),
                                  child: Text(
                                    'in $usedCount Song(s)',
                                    style: const TextStyle(
                                      fontSize: 10,
                                      color: StageColors.textMuted,
                                    ),
                                  ),
                                ),
                            ],
                          ),
                          subtitle: Text(
                            '${p.toSummaryString()}'
                            '${p.users.isNotEmpty ? '  •  ${p.users.join(', ')}' : ''}',
                            maxLines: 1,
                            overflow: TextOverflow.ellipsis,
                            style: const TextStyle(fontSize: 12),
                          ),
                          trailing: Row(
                            mainAxisSize: MainAxisSize.min,
                            children: [
                              IconButton(
                                tooltip: 'Bearbeiten',
                                icon: const Icon(Icons.edit_outlined, size: 18),
                                onPressed: () => _editPreset(p),
                              ),
                              IconButton(
                                tooltip: 'Duplizieren',
                                icon: const Icon(Icons.copy_outlined, size: 17),
                                onPressed: () => _duplicatePreset(p),
                              ),
                              IconButton(
                                tooltip: 'Global löschen',
                                icon: const Icon(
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
                                    await repo.deleteMidiPresetGlobally(p.id);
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
        ),
      ),
      actions: [
        OutlinedButton.icon(
          onPressed: () => _createPreset(isOsc: false),
          icon: const Icon(Icons.add, size: 16),
          label: const Text('Neues MIDI-Preset'),
        ),
        OutlinedButton.icon(
          onPressed: () => _createPreset(isOsc: true),
          icon: const Icon(Icons.link, size: 16),
          label: const Text('Neues OSC-Preset'),
        ),
        FilledButton(
          onPressed: () => Navigator.pop(context),
          child: const Text('Schließen'),
        ),
      ],
    );
  }
}
