import 'package:flutter/material.dart';
import 'package:uuid/uuid.dart';

import '../../data/stagebook_repository.dart';
import '../../models/stagebook_models.dart';
import '../../network/stageplayer_client.dart';
import '../../services/midi_output_service.dart';
import '../theme/stage_theme.dart';

/// Opens the reusable unified preset editor with inline editable MIDI blocks
/// (Device + Channel + MSB / LSB / PC in standard order, CC, Delay) and OSC device targeting.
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

/// Compact visual block widget rendering a single [MidiCommandStep] with Device,
/// Channel, and ordered MSB -> LSB -> PC (or CC / Delay) cells.
class MidiStepBlockPill extends StatelessWidget {
  const MidiStepBlockPill({
    super.key,
    required this.step,
    this.compact = false,
  });

  final MidiCommandStep step;
  final bool compact;

  Widget _cell(String label, String value, Color accent) {
    return Container(
      padding: EdgeInsets.symmetric(
        horizontal: compact ? 5 : 7,
        vertical: compact ? 2 : 3,
      ),
      decoration: BoxDecoration(
        color: accent.withValues(alpha: 0.14),
        borderRadius: BorderRadius.circular(5),
        border: Border.all(color: accent.withValues(alpha: 0.45)),
      ),
      child: Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          Text(
            '$label ',
            style: TextStyle(
              fontSize: compact ? 9.5 : 10.5,
              color: StageColors.textMuted,
              fontWeight: FontWeight.w600,
            ),
          ),
          Text(
            value,
            style: TextStyle(
              fontSize: compact ? 10.5 : 11.5,
              fontWeight: FontWeight.w800,
              color: accent,
              fontFeatures: const [FontFeature.tabularFigures()],
            ),
          ),
        ],
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    if (step.type == MidiStepType.delayMs) {
      return Container(
        padding: EdgeInsets.symmetric(
          horizontal: compact ? 6 : 8,
          vertical: compact ? 3 : 4,
        ),
        decoration: BoxDecoration(
          color: StageColors.bgElevated,
          borderRadius: BorderRadius.circular(6),
          border: Border.all(color: StageColors.border),
        ),
        child: Row(
          mainAxisSize: MainAxisSize.min,
          children: [
            Icon(Icons.hourglass_bottom, size: 12, color: StageColors.amber),
            const SizedBox(width: 4),
            Text(
              '${step.delayMs} ms',
              style: TextStyle(
                fontSize: compact ? 10.5 : 11.5,
                fontWeight: FontWeight.w700,
                color: StageColors.amber,
              ),
            ),
          ],
        ),
      );
    }

    final devLabel = step.deviceName.isNotEmpty
        ? step.deviceName
        : (step.deviceId.isNotEmpty ? step.deviceId : 'Kein Gerät');

    final isPc = step.type == MidiStepType.programChange ||
        step.type == MidiStepType.bankMsb ||
        step.type == MidiStepType.bankLsb;

    return Container(
      padding: EdgeInsets.symmetric(
        horizontal: compact ? 6 : 8,
        vertical: compact ? 3 : 5,
      ),
      decoration: BoxDecoration(
        color: StageColors.bgElevated,
        borderRadius: BorderRadius.circular(7),
        border: Border.all(color: StageColors.border),
      ),
      child: Wrap(
        spacing: 4,
        runSpacing: 4,
        crossAxisAlignment: WrapCrossAlignment.center,
        children: [
          Container(
            padding: const EdgeInsets.symmetric(horizontal: 5, vertical: 2),
            decoration: BoxDecoration(
              color: StageColors.purple.withValues(alpha: 0.18),
              borderRadius: BorderRadius.circular(4),
            ),
            child: Row(
              mainAxisSize: MainAxisSize.min,
              children: [
                Icon(Icons.cable, size: 11, color: StageColors.purple),
                const SizedBox(width: 3),
                Text(
                  '$devLabel • Ch${step.channel}',
                  style: TextStyle(
                    fontSize: compact ? 10 : 11,
                    fontWeight: FontWeight.w700,
                    color: StageColors.textPrimary,
                  ),
                ),
              ],
            ),
          ),
          if (isPc) ...[
            if (step.type == MidiStepType.bankMsb)
              _cell('MSB', '${step.value}', StageColors.amber)
            else if (step.type == MidiStepType.bankLsb)
              _cell('LSB', '${step.value}', StageColors.cyan)
            else ...[
              _cell('MSB', step.bankMsb != null ? '${step.bankMsb}' : '–',
                  StageColors.amber),
              _cell('LSB', step.bankLsb != null ? '${step.bankLsb}' : '–',
                  StageColors.cyan),
              _cell('PC', '${step.number}', StageColors.green),
            ],
          ] else ...[
            _cell('CC', '#${step.number}', StageColors.cyan),
            _cell('Wert', '${step.value}', StageColors.pink),
          ],
        ],
      ),
    );
  }
}

/// Compact badge showing an OSC command with its target device.
class OscCommandBlockPill extends StatelessWidget {
  const OscCommandBlockPill({
    super.key,
    required this.deviceName,
    required this.address,
    required this.arg,
  });

  final String deviceName;
  final String address;
  final String arg;

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 8, vertical: 5),
      decoration: BoxDecoration(
        color: StageColors.bgElevated,
        borderRadius: BorderRadius.circular(7),
        border: Border.all(color: StageColors.green.withValues(alpha: 0.45)),
      ),
      child: Wrap(
        spacing: 6,
        runSpacing: 4,
        crossAxisAlignment: WrapCrossAlignment.center,
        children: [
          Container(
            padding: const EdgeInsets.symmetric(horizontal: 6, vertical: 2),
            decoration: BoxDecoration(
              color: StageColors.green.withValues(alpha: 0.18),
              borderRadius: BorderRadius.circular(4),
            ),
            child: Row(
              mainAxisSize: MainAxisSize.min,
              children: [
                Icon(Icons.wifi_tethering, size: 11, color: StageColors.green),
                const SizedBox(width: 4),
                Text(
                  deviceName.isNotEmpty ? deviceName : 'StagePlayer Pro',
                  style: TextStyle(
                    fontSize: 10.5,
                    fontWeight: FontWeight.w800,
                    color: StageColors.green,
                  ),
                ),
              ],
            ),
          ),
          Text(
            address,
            style: TextStyle(
              fontSize: 11.5,
              fontWeight: FontWeight.w700,
              color: StageColors.cyan,
            ),
          ),
          if (arg.isNotEmpty)
            Text(
              '"$arg"',
              style: TextStyle(
                fontSize: 11.5,
                fontWeight: FontWeight.w600,
                color: StageColors.textPrimary,
              ),
            ),
        ],
      ),
    );
  }
}

/// Reusable embedded panel for editing a song's StagePlayer OSC link & MIDI presets
/// (used directly inside SongEditorDialog AND standalone in MidiOscEditorDialog).
class SongMidiOscPanel extends StatefulWidget {
  const SongMidiOscPanel({
    super.key,
    required this.repository,
    required this.song,
    required this.stagePlayerClient,
    this.midiOutputService,
    this.onSongChanged,
  });

  final StageBookRepository repository;
  final Song song;
  final StagePlayerClient stagePlayerClient;
  final MidiOutputService? midiOutputService;
  final VoidCallback? onSongChanged;

  @override
  State<SongMidiOscPanel> createState() => _SongMidiOscPanelState();
}

class _SongMidiOscPanelState extends State<SongMidiOscPanel> {
  final _uuid = const Uuid();
  late final TextEditingController _oscNameCtrl;
  late final TextEditingController _oscIdCtrl;
  bool _showAllBandPresets = false;
  String? _oscFeedback;
  String? _midiFeedback;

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
    widget.onSongChanged?.call();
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
        .where((p) =>
            p.active && !widget.song.midiPresetIds.contains(p.id))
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
            title: const Text('MIDI-/OSC-Preset aus Katalog zuweisen'),
            content: SizedBox(
              width: 580,
              height: 440,
              child: Column(
                children: [
                  TextField(
                    controller: filterCtrl,
                    autofocus: true,
                    onChanged: (_) => setDlgState(() {}),
                    decoration: const InputDecoration(
                      hintText: 'Suche Preset-Name, Gerät, MSB/LSB/PC oder OSC...',
                      prefixIcon: Icon(Icons.search, size: 18),
                    ),
                  ),
                  const SizedBox(height: 8),
                  Expanded(
                    child: ListView.separated(
                      itemCount: filtered.length,
                      separatorBuilder: (_, _) => const Divider(height: 1),
                      itemBuilder: (_, i) {
                        final p = filtered[i];
                        return ListTile(
                          dense: true,
                          leading: Icon(
                            p.isOscPreset ? Icons.wifi_tethering : Icons.piano,
                            size: 18,
                            color: p.isOscPreset
                                ? StageColors.green
                                : StageColors.purple,
                          ),
                          title: Text(
                            p.name,
                            style: const TextStyle(fontWeight: FontWeight.w600),
                          ),
                          subtitle: Text(
                            p.toSummaryString(),
                            maxLines: 1,
                            overflow: TextOverflow.ellipsis,
                          ),
                          trailing: Text(
                            p.users.join(', '),
                            style: TextStyle(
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
      widget.onSongChanged?.call();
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
            (d) =>
                d != null &&
                !d.isOsc &&
                d.name.toLowerCase().contains('fm9'),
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
            bankMsb: 0,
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
      final defaultDev = repo.db.midiDevices.values.cast<MidiDevice?>().firstWhere(
            (d) => d != null && !d.isOsc,
            orElse: () => null,
          );
      draft = MidiPreset(
        id: 'preset_${_uuid.v4()}',
        name: '${widget.song.title} (${activeUser.displayName})',
        users: [activeUser.id],
        steps: [
          MidiCommandStep(
            type: MidiStepType.programChange,
            deviceId: defaultDev?.id ?? '',
            deviceName: defaultDev?.name ?? '',
            channel: defaultDev?.channel ?? 1,
            bankMsb: 0,
            bankLsb: 0,
            number: 0,
          ),
        ],
      );
    }

    final saved = await showMidiPresetEditDialog(
      context,
      repository: repo,
      preset: draft,
      allowOscEdit: existing?.isOscPreset ?? false,
    );
    if (saved != null) {
      await repo.upsertMidiPresetForSong(widget.song, saved);
      widget.onSongChanged?.call();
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
        .where((p) => p.active)
        .toList();

    final visiblePresets = _showAllBandPresets
        ? allSongPresets
        : allSongPresets.where((p) => p.appliesToUser(activeUser.id)).toList();

    final oscHostLabel =
        '${repo.db.settings.stagePlayerHost}:${repo.db.settings.stagePlayerOscPort}';

    return SingleChildScrollView(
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
                Row(
                  children: [
                    Icon(Icons.wifi_tethering,
                        size: 16, color: StageColors.green),
                    const SizedBox(width: 6),
                    const Text(
                      'StagePlayer Pro OSC (/stageplayer/song)',
                      style: TextStyle(fontWeight: FontWeight.w700),
                    ),
                    const Spacer(),
                    Container(
                      padding: const EdgeInsets.symmetric(
                        horizontal: 7,
                        vertical: 2,
                      ),
                      decoration: BoxDecoration(
                        color: StageColors.green.withValues(alpha: 0.14),
                        borderRadius: BorderRadius.circular(10),
                      ),
                      child: Text(
                        'Gerät: StagePlayer Pro ($oscHostLabel)',
                        style: TextStyle(
                          fontSize: 10.5,
                          fontWeight: FontWeight.w700,
                          color: StageColors.green,
                        ),
                      ),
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
                      style: TextStyle(fontSize: 12, color: StageColors.cyan),
                    ),
                  ),
              ],
            ),
          ),
          const SizedBox(height: 14),

          // === SECTION 2: MIDI & OSC PRESETS ===
          Row(
            children: [
              const Text(
                'MIDI- / OSC-Presets für diesen Song',
                style: TextStyle(fontSize: 14.5, fontWeight: FontWeight.w700),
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
                label: const Text('FM9 PC+Scene Vorlage'),
              ),
              OutlinedButton.icon(
                onPressed: _attachFromCatalog,
                icon: const Icon(Icons.playlist_add, size: 16),
                label: const Text('Aus Katalog zuweisen'),
              ),
            ],
          ),
          const SizedBox(height: 10),
          if (_midiFeedback != null)
            Padding(
              padding: const EdgeInsets.only(bottom: 8),
              child: Text(
                _midiFeedback!,
                style: TextStyle(fontSize: 12, color: StageColors.cyan),
              ),
            ),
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
                    ? 'Noch keine MIDI-/OSC-Presets an diesem Song.'
                    : 'Keine Presets für "${activeUser.displayName}".\nLege oben ein neues Preset an oder weise eines aus dem Katalog zu.',
                textAlign: TextAlign.center,
                style: TextStyle(color: StageColors.textMuted),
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
                        Icon(
                          preset.isOscPreset
                              ? Icons.wifi_tethering
                              : Icons.piano,
                          size: 16,
                          color: preset.isOscPreset
                              ? StageColors.green
                              : StageColors.purple,
                        ),
                        const SizedBox(width: 6),
                        Expanded(
                          child: Text(
                            preset.name,
                            style: TextStyle(
                              fontWeight: FontWeight.w700,
                              color: StageColors.cyan,
                            ),
                          ),
                        ),
                        if (preset.users.isNotEmpty)
                          Text(
                            preset.users.join(', '),
                            style: TextStyle(
                              fontSize: 11,
                              color: StageColors.textMuted,
                            ),
                          ),
                        if (!preset.isOscPreset &&
                            widget.midiOutputService != null)
                          IconButton(
                            tooltip: 'MIDI-Befehle jetzt senden (Test)',
                            icon: Icon(
                              Icons.send_rounded,
                              size: 17,
                              color: StageColors.green,
                            ),
                            onPressed: () async {
                              final report = await widget.midiOutputService!
                                  .sendPreset(preset, repo.db.midiDevices);
                              if (mounted) {
                                setState(
                                  () => _midiFeedback =
                                      '${preset.name}: ${report.toUserMessage()}',
                                );
                              }
                            },
                          ),
                        IconButton(
                          tooltip: 'Preset bearbeiten',
                          icon: const Icon(Icons.edit_outlined, size: 18),
                          onPressed: () =>
                              _openPresetEditor(existing: preset),
                        ),
                        IconButton(
                          tooltip: 'Preset vom Song entfernen',
                          icon: Icon(
                            Icons.delete_outline,
                            size: 18,
                            color: StageColors.red,
                          ),
                          onPressed: () async {
                            final ok = await showDialog<bool>(
                              context: context,
                              builder: (ctx) => AlertDialog(
                                title: const Text('Preset vom Song entfernen?'),
                                content: Text(
                                  '"${preset.name}" wird von "${widget.song.title}" gelöst (bleibt im Katalog erhalten).',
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
                                    child: const Text('Entfernen'),
                                  ),
                                ],
                              ),
                            );
                            if (ok == true) {
                              await repo.removeMidiPresetFromSong(
                                widget.song,
                                preset.id,
                              );
                              widget.onSongChanged?.call();
                              if (mounted) setState(() {});
                            }
                          },
                        ),
                      ],
                    ),
                    const SizedBox(height: 6),
                    if (preset.isOscPreset)
                      OscCommandBlockPill(
                        deviceName: preset.deviceName,
                        address: preset.oscAddress,
                        arg: preset.oscArg,
                      )
                    else if (preset.steps.isEmpty)
                      Text(
                        'Keine MIDI-Befehle definiert.',
                        style: TextStyle(
                          fontSize: 12,
                          color: StageColors.textMuted,
                        ),
                      )
                    else
                      Wrap(
                        spacing: 6,
                        runSpacing: 6,
                        children: preset.steps
                            .map((s) => MidiStepBlockPill(step: s))
                            .toList(),
                      ),
                  ],
                ),
              );
            }),
        ],
      ),
    );
  }
}

/// Standalone dialog wrapper around [SongMidiOscPanel].
class MidiOscEditorDialog extends StatelessWidget {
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
  Widget build(BuildContext context) {
    return AlertDialog(
      title: Row(
        children: [
          Icon(Icons.piano, color: StageColors.purple),
          const SizedBox(width: 8),
          Expanded(
            child: Text(
              'MIDI & OSC bearbeiten: "${song.title}"',
              overflow: TextOverflow.ellipsis,
            ),
          ),
        ],
      ),
      content: SizedBox(
        width: 740,
        height: 540,
        child: SongMidiOscPanel(
          repository: repository,
          song: song,
          stagePlayerClient: stagePlayerClient,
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

/// Mutable inline-editable model for one MIDI command block inside [_MidiPresetEditDialog].
class _EditableStepBlock {
  _EditableStepBlock({
    required this.keyId,
    required this.type,
    required this.deviceId,
    required this.deviceName,
    required int channel,
    int? bankMsb,
    int? bankLsb,
    required int number,
    required int value,
    required int delayMs,
  })  : chCtrl = TextEditingController(text: channel.toString()),
        msbCtrl = TextEditingController(text: bankMsb?.toString() ?? ''),
        lsbCtrl = TextEditingController(text: bankLsb?.toString() ?? ''),
        numCtrl = TextEditingController(text: number.toString()),
        valCtrl = TextEditingController(text: value.toString()),
        delayCtrl = TextEditingController(text: delayMs.toString());

  factory _EditableStepBlock.fromStep(String keyId, MidiCommandStep s) {
    final normalizedType = (s.type == MidiStepType.bankMsb ||
            s.type == MidiStepType.bankLsb)
        ? MidiStepType.programChange
        : s.type;
    return _EditableStepBlock(
      keyId: keyId,
      type: normalizedType,
      deviceId: s.deviceId,
      deviceName: s.deviceName,
      channel: s.channel,
      bankMsb: s.type == MidiStepType.bankMsb ? s.value : s.bankMsb,
      bankLsb: s.type == MidiStepType.bankLsb ? s.value : s.bankLsb,
      number: s.number,
      value: s.value,
      delayMs: s.delayMs > 0 ? s.delayMs : 40,
    );
  }

  final String keyId;
  MidiStepType type;
  String deviceId;
  String deviceName;
  final TextEditingController chCtrl;
  final TextEditingController msbCtrl;
  final TextEditingController lsbCtrl;
  final TextEditingController numCtrl;
  final TextEditingController valCtrl;
  final TextEditingController delayCtrl;

  MidiCommandStep toStep(Map<String, MidiDevice> devicesById) {
    final dev = devicesById[deviceId];
    final resolvedName = dev?.name ?? deviceName;
    int? parseOpt(String raw) {
      final t = raw.trim();
      if (t.isEmpty) return null;
      return (int.tryParse(t) ?? 0).clamp(0, 127);
    }

    return MidiCommandStep(
      type: type,
      deviceId: deviceId,
      deviceName: resolvedName,
      channel: (int.tryParse(chCtrl.text.trim()) ?? 1).clamp(1, 16),
      bankMsb: type == MidiStepType.programChange ? parseOpt(msbCtrl.text) : null,
      bankLsb: type == MidiStepType.programChange ? parseOpt(lsbCtrl.text) : null,
      number: (int.tryParse(numCtrl.text.trim()) ?? 0).clamp(0, 127),
      value: (int.tryParse(valCtrl.text.trim()) ?? 0).clamp(0, 127),
      delayMs: (int.tryParse(delayCtrl.text.trim()) ?? 40).clamp(0, 5000),
    );
  }

  void dispose() {
    chCtrl.dispose();
    msbCtrl.dispose();
    lsbCtrl.dispose();
    numCtrl.dispose();
    valCtrl.dispose();
    delayCtrl.dispose();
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
  late String _oscDeviceId;
  late String _oscDeviceName;
  late List<String> _users;
  late List<_EditableStepBlock> _blocks;

  @override
  void initState() {
    super.initState();
    _nameCtrl = TextEditingController(text: widget.preset.name);
    _oscAddrCtrl = TextEditingController(text: widget.preset.oscAddress);
    _oscArgCtrl = TextEditingController(text: widget.preset.oscArg);
    _users = List<String>.from(widget.preset.users);

    final oscDevices = widget.repository.db.midiDevices.values
        .where((d) => d.isOsc)
        .toList();
    if (widget.preset.deviceId.isNotEmpty) {
      _oscDeviceId = widget.preset.deviceId;
      _oscDeviceName = widget.preset.deviceName;
    } else if (oscDevices.isNotEmpty) {
      _oscDeviceId = oscDevices.first.id;
      _oscDeviceName = oscDevices.first.name;
    } else {
      _oscDeviceId = '';
      _oscDeviceName = 'StagePlayer Pro';
    }

    _blocks = widget.preset.steps
        .map((s) => _EditableStepBlock.fromStep(_uuid.v4(), s))
        .toList();
  }

  @override
  void dispose() {
    _nameCtrl.dispose();
    _oscAddrCtrl.dispose();
    _oscArgCtrl.dispose();
    for (final b in _blocks) {
      b.dispose();
    }
    super.dispose();
  }

  Future<MidiDevice?> _quickCreateDevice({required DeviceProtocol protocol}) async {
    final nameCtrl = TextEditingController();
    final chCtrl = TextEditingController(text: '1');
    final hostCtrl =
        TextEditingController(text: widget.repository.db.settings.stagePlayerHost);
    final portCtrl = TextEditingController(text: '9000');

    final created = await showDialog<MidiDevice>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: Text(
          protocol == DeviceProtocol.osc
              ? 'Neues OSC-Gerät'
              : 'Neues MIDI-Gerät',
        ),
        content: Column(
          mainAxisSize: MainAxisSize.min,
          children: [
            TextField(
              controller: nameCtrl,
              autofocus: true,
              decoration: InputDecoration(
                labelText: protocol == DeviceProtocol.osc
                    ? 'Gerätename (z.B. StagePlayer Pro, WING)'
                    : 'Gerätename (z.B. FM9, Nord, TD-12)',
              ),
            ),
            const SizedBox(height: 10),
            if (protocol == DeviceProtocol.midi)
              TextField(
                controller: chCtrl,
                keyboardType: TextInputType.number,
                decoration: const InputDecoration(
                  labelText: 'Standard MIDI-Kanal (1–16)',
                ),
              )
            else
              Row(
                children: [
                  Expanded(
                    flex: 2,
                    child: TextField(
                      controller: hostCtrl,
                      decoration: const InputDecoration(labelText: 'Host / IP'),
                    ),
                  ),
                  const SizedBox(width: 8),
                  Expanded(
                    child: TextField(
                      controller: portCtrl,
                      keyboardType: TextInputType.number,
                      decoration: const InputDecoration(labelText: 'UDP-Port'),
                    ),
                  ),
                ],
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
              Navigator.pop(
                ctx,
                MidiDevice(
                  id: 'dev_${_uuid.v4().substring(0, 8)}',
                  name: n,
                  protocol: protocol,
                  channel: (int.tryParse(chCtrl.text.trim()) ?? 1).clamp(1, 16),
                  host: protocol == DeviceProtocol.osc ? hostCtrl.text.trim() : '',
                  port: (int.tryParse(portCtrl.text.trim()) ?? 9000)
                      .clamp(1, 65535),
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
    return created;
  }

  void _addBlock(MidiStepType type) {
    final midiDevs = widget.repository.db.midiDevices.values
        .where((d) => !d.isOsc)
        .toList()
      ..sort((a, b) => a.name.toLowerCase().compareTo(b.name.toLowerCase()));
    // Inherit last step's device/channel for fast consecutive block entry
    final prevNonDelay = _blocks.reversed
        .cast<_EditableStepBlock?>()
        .firstWhere((b) => b != null && b.type != MidiStepType.delayMs,
            orElse: () => null);
    final devId = prevNonDelay?.deviceId.isNotEmpty == true
        ? prevNonDelay!.deviceId
        : (midiDevs.isNotEmpty ? midiDevs.first.id : '');
    final devName = prevNonDelay?.deviceName.isNotEmpty == true
        ? prevNonDelay!.deviceName
        : (midiDevs.isNotEmpty ? midiDevs.first.name : '');
    final ch = prevNonDelay != null
        ? (int.tryParse(prevNonDelay.chCtrl.text) ?? 1)
        : (midiDevs.isNotEmpty ? midiDevs.first.channel : 1);

    setState(() {
      _blocks.add(_EditableStepBlock(
        keyId: _uuid.v4(),
        type: type,
        deviceId: devId,
        deviceName: devName,
        channel: ch,
        bankMsb: type == MidiStepType.programChange ? 0 : null,
        bankLsb: type == MidiStepType.programChange ? 0 : null,
        number: type == MidiStepType.controlChange ? 20 : 0,
        value: 0,
        delayMs: 40,
      ));
    });
  }

  Widget _buildBlockCard(
    int index,
    _EditableStepBlock block,
    List<MidiDevice> midiDevices,
  ) {
    final isDelay = block.type == MidiStepType.delayMs;
    final isPc = block.type == MidiStepType.programChange;

    // Ensure current device appears in dropdown even if imported as custom ID
    final dropdownItems = <DropdownMenuItem<String>>[
      ...midiDevices.map((d) => DropdownMenuItem(
            value: d.id,
            child: Text(
              '${d.name} (Ch ${d.channel})',
              overflow: TextOverflow.ellipsis,
            ),
          )),
    ];
    final hasMatchingDev = midiDevices.any((d) => d.id == block.deviceId);
    if (!hasMatchingDev && block.deviceId.isNotEmpty) {
      dropdownItems.insert(
        0,
        DropdownMenuItem(
          value: block.deviceId,
          child: Text(
            block.deviceName.isNotEmpty ? block.deviceName : block.deviceId,
            overflow: TextOverflow.ellipsis,
          ),
        ),
      );
    }

    final badgeColor = isDelay
        ? StageColors.amber
        : (isPc ? StageColors.green : StageColors.cyan);
    final badgeLabel = isDelay
        ? 'PAUSE'
        : (isPc ? 'PC-BLOCK (MSB → LSB → PC)' : 'CONTROL CHANGE (CC)');

    return Container(
      key: ValueKey(block.keyId),
      margin: const EdgeInsets.only(bottom: 10),
      padding: const EdgeInsets.all(10),
      decoration: BoxDecoration(
        color: StageColors.bgMain,
        borderRadius: BorderRadius.circular(9),
        border: Border.all(color: badgeColor.withValues(alpha: 0.5)),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          // Block header: ordinal + type badge + move/delete
          Row(
            children: [
              Container(
                padding: const EdgeInsets.symmetric(horizontal: 7, vertical: 2),
                decoration: BoxDecoration(
                  color: badgeColor.withValues(alpha: 0.18),
                  borderRadius: BorderRadius.circular(6),
                ),
                child: Text(
                  '${index + 1}. $badgeLabel',
                  style: TextStyle(
                    fontSize: 11,
                    fontWeight: FontWeight.w800,
                    color: badgeColor,
                  ),
                ),
              ),
              const Spacer(),
              SizedBox(
                width: 155,
                child: DropdownButtonHideUnderline(
                  child: DropdownButton<MidiStepType>(
                    value: block.type,
                    isDense: true,
                    isExpanded: true,
                    dropdownColor: StageColors.bgElevated,
                    style: TextStyle(
                      fontSize: 11.5,
                      color: StageColors.textPrimary,
                    ),
                    items: const [
                      DropdownMenuItem(
                        value: MidiStepType.programChange,
                        child: Text('PC (MSB/LSB/PC)'),
                      ),
                      DropdownMenuItem(
                        value: MidiStepType.controlChange,
                        child: Text('CC (Control Change)'),
                      ),
                      DropdownMenuItem(
                        value: MidiStepType.delayMs,
                        child: Text('Pause (ms)'),
                      ),
                    ],
                    onChanged: (v) {
                      if (v != null) setState(() => block.type = v);
                    },
                  ),
                ),
              ),
              IconButton(
                tooltip: 'Nach oben',
                visualDensity: VisualDensity.compact,
                icon: const Icon(Icons.arrow_upward, size: 16),
                onPressed: index > 0
                    ? () => setState(() {
                          final item = _blocks.removeAt(index);
                          _blocks.insert(index - 1, item);
                        })
                    : null,
              ),
              IconButton(
                tooltip: 'Nach unten',
                visualDensity: VisualDensity.compact,
                icon: const Icon(Icons.arrow_downward, size: 16),
                onPressed: index < _blocks.length - 1
                    ? () => setState(() {
                          final item = _blocks.removeAt(index);
                          _blocks.insert(index + 1, item);
                        })
                    : null,
              ),
              IconButton(
                tooltip: 'Block entfernen',
                visualDensity: VisualDensity.compact,
                icon: Icon(Icons.delete_outline,
                    size: 17, color: StageColors.red),
                onPressed: () {
                  setState(() {
                    final removed = _blocks.removeAt(index);
                    removed.dispose();
                  });
                },
              ),
            ],
          ),
          const SizedBox(height: 8),

          if (isDelay)
            Row(
              children: [
                SizedBox(
                  width: 180,
                  child: TextField(
                    controller: block.delayCtrl,
                    keyboardType: TextInputType.number,
                    decoration: const InputDecoration(
                      labelText: 'Wartezeit (ms)',
                      hintText: '40',
                    ),
                  ),
                ),
                const SizedBox(width: 10),
                Expanded(
                  child: Text(
                    'Kurze Pause vor nachfolgenden CC-/Scene-Befehlen (empfohlen: 40 ms).',
                    style:
                        TextStyle(fontSize: 11.5, color: StageColors.textMuted),
                  ),
                ),
              ],
            )
          else ...[
            // Row 1: Device (editable!) + Channel
            Row(
              children: [
                Expanded(
                  flex: 3,
                  child: DropdownButtonFormField<String>(
                    initialValue: block.deviceId.isNotEmpty ? block.deviceId : null,
                    isExpanded: true,
                    decoration: const InputDecoration(
                      labelText: 'Zielgerät (MIDI)',
                      prefixIcon: Icon(Icons.cable, size: 16),
                    ),
                    items: dropdownItems,
                    onChanged: (v) {
                      if (v == null) return;
                      final dev = midiDevices.cast<MidiDevice?>().firstWhere(
                            (d) => d?.id == v,
                            orElse: () => null,
                          );
                      setState(() {
                        block.deviceId = v;
                        if (dev != null) {
                          block.deviceName = dev.name;
                          block.chCtrl.text = dev.channel.toString();
                        }
                      });
                    },
                  ),
                ),
                const SizedBox(width: 4),
                IconButton(
                  tooltip: 'Neues MIDI-Gerät anlegen',
                  icon: const Icon(Icons.add_circle_outline, size: 20),
                  onPressed: () async {
                    final dev =
                        await _quickCreateDevice(protocol: DeviceProtocol.midi);
                    if (dev != null && mounted) {
                      setState(() {
                        block.deviceId = dev.id;
                        block.deviceName = dev.name;
                        block.chCtrl.text = dev.channel.toString();
                      });
                    }
                  },
                ),
                const SizedBox(width: 6),
                SizedBox(
                  width: 96,
                  child: TextField(
                    controller: block.chCtrl,
                    keyboardType: TextInputType.number,
                    decoration: const InputDecoration(labelText: 'Kanal (1–16)'),
                  ),
                ),
              ],
            ),
            const SizedBox(height: 10),

            // Row 2: Structured command block values in typical order!
            if (isPc)
              Container(
                padding: const EdgeInsets.all(8),
                decoration: BoxDecoration(
                  color: StageColors.bgElevated,
                  borderRadius: BorderRadius.circular(7),
                  border: Border.all(color: StageColors.border),
                ),
                child: Row(
                  children: [
                    Expanded(
                      child: TextField(
                        controller: block.msbCtrl,
                        keyboardType: TextInputType.number,
                        decoration: const InputDecoration(
                          labelText: '1. MSB (CC 0)',
                          hintText: 'opt.',
                        ),
                      ),
                    ),
                    Padding(
                      padding: const EdgeInsets.symmetric(horizontal: 6),
                      child: Icon(Icons.arrow_forward,
                          size: 16, color: StageColors.textMuted),
                    ),
                    Expanded(
                      child: TextField(
                        controller: block.lsbCtrl,
                        keyboardType: TextInputType.number,
                        decoration: const InputDecoration(
                          labelText: '2. LSB (CC 32)',
                          hintText: 'opt.',
                        ),
                      ),
                    ),
                    Padding(
                      padding: const EdgeInsets.symmetric(horizontal: 6),
                      child: Icon(Icons.arrow_forward,
                          size: 16, color: StageColors.textMuted),
                    ),
                    Expanded(
                      child: TextField(
                        controller: block.numCtrl,
                        keyboardType: TextInputType.number,
                        decoration: const InputDecoration(
                          labelText: '3. PC (0–127)',
                        ),
                      ),
                    ),
                  ],
                ),
              )
            else
              Container(
                padding: const EdgeInsets.all(8),
                decoration: BoxDecoration(
                  color: StageColors.bgElevated,
                  borderRadius: BorderRadius.circular(7),
                  border: Border.all(color: StageColors.border),
                ),
                child: Row(
                  children: [
                    Expanded(
                      child: TextField(
                        controller: block.numCtrl,
                        keyboardType: TextInputType.number,
                        decoration: const InputDecoration(
                          labelText: 'CC-Nummer (0–127)',
                        ),
                      ),
                    ),
                    const SizedBox(width: 10),
                    Expanded(
                      child: TextField(
                        controller: block.valCtrl,
                        keyboardType: TextInputType.number,
                        decoration: const InputDecoration(
                          labelText: 'CC-Wert (0–127)',
                        ),
                      ),
                    ),
                  ],
                ),
              ),
          ],
        ],
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    final repo = widget.repository;
    final allUsers = repo.db.users;
    final midiDevices = repo.db.midiDevices.values
        .where((d) => !d.isOsc)
        .toList()
      ..sort((a, b) => a.name.toLowerCase().compareTo(b.name.toLowerCase()));
    final oscDevices = repo.db.midiDevices.values
        .where((d) => d.isOsc)
        .toList()
      ..sort((a, b) => a.name.toLowerCase().compareTo(b.name.toLowerCase()));

    final showOscSection =
        widget.allowOscEdit || widget.preset.oscAddress.isNotEmpty;

    final oscDropdownItems = <DropdownMenuItem<String>>[
      ...oscDevices.map((d) => DropdownMenuItem(
            value: d.id,
            child: Text(
              '${d.name} (${d.host.isNotEmpty ? '${d.host}:${d.port}' : ':${d.port}'})',
              overflow: TextOverflow.ellipsis,
            ),
          )),
    ];
    if (_oscDeviceId.isNotEmpty &&
        !oscDevices.any((d) => d.id == _oscDeviceId)) {
      oscDropdownItems.insert(
        0,
        DropdownMenuItem(
          value: _oscDeviceId,
          child: Text(_oscDeviceName.isNotEmpty ? _oscDeviceName : _oscDeviceId),
        ),
      );
    }

    final size = MediaQuery.sizeOf(context);
    return AlertDialog(
      title: Row(
        children: [
          Icon(
            showOscSection ? Icons.wifi_tethering : Icons.piano,
            color: showOscSection ? StageColors.green : StageColors.purple,
          ),
          const SizedBox(width: 8),
          Text(
            showOscSection
                ? 'MIDI- / OSC-Preset bearbeiten'
                : 'MIDI-Preset bearbeiten',
          ),
        ],
      ),
      content: SizedBox(
        width: (size.width * 0.88).clamp(360.0, 740.0),
        height: (size.height * 0.78).clamp(420.0, 620.0),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            TextField(
              controller: _nameCtrl,
              decoration: const InputDecoration(labelText: 'Preset-Name *'),
            ),
            const SizedBox(height: 10),
            Row(
              children: [
                Text(
                  'Aktiv für:',
                  style: TextStyle(fontSize: 12, color: StageColors.textMuted),
                ),
                const SizedBox(width: 8),
                Expanded(
                  child: Wrap(
                    spacing: 6,
                    runSpacing: 4,
                    children: allUsers.map((u) {
                      final sel = _users
                          .any((x) => x.toLowerCase() == u.id.toLowerCase());
                      return FilterChip(
                        visualDensity: VisualDensity.compact,
                        label: Text(u.displayName),
                        selected: sel,
                        onSelected: (checked) => setState(() {
                          _users.removeWhere(
                              (x) => x.toLowerCase() == u.id.toLowerCase());
                          if (checked) _users.add(u.id);
                        }),
                      );
                    }).toList(),
                  ),
                ),
              ],
            ),
            if (showOscSection) ...[
              const SizedBox(height: 12),
              Container(
                padding: const EdgeInsets.all(10),
                decoration: BoxDecoration(
                  color: StageColors.bgMain,
                  borderRadius: BorderRadius.circular(8),
                  border: Border.all(
                      color: StageColors.green.withValues(alpha: 0.5)),
                ),
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.stretch,
                  children: [
                    Row(
                      children: [
                        Icon(Icons.wifi_tethering,
                            size: 15, color: StageColors.green),
                        const SizedBox(width: 6),
                        Text(
                          'OSC-Befehl & Zielgerät',
                          style: TextStyle(
                            fontSize: 12,
                            fontWeight: FontWeight.w800,
                            color: StageColors.green,
                          ),
                        ),
                      ],
                    ),
                    const SizedBox(height: 8),
                    Row(
                      children: [
                        Expanded(
                          child: DropdownButtonFormField<String>(
                            initialValue: _oscDeviceId.isNotEmpty
                                ? _oscDeviceId
                                : null,
                            isExpanded: true,
                            decoration: const InputDecoration(
                              labelText: 'OSC-Zielgerät',
                              prefixIcon: Icon(Icons.router_outlined, size: 16),
                            ),
                            items: oscDropdownItems,
                            onChanged: (v) {
                              if (v == null) return;
                              final dev = oscDevices
                                  .cast<MidiDevice?>()
                                  .firstWhere((d) => d?.id == v,
                                      orElse: () => null);
                              setState(() {
                                _oscDeviceId = v;
                                _oscDeviceName = dev?.name ?? v;
                              });
                            },
                          ),
                        ),
                        const SizedBox(width: 4),
                        IconButton(
                          tooltip: 'Neues OSC-Gerät anlegen',
                          icon: const Icon(Icons.add_circle_outline, size: 20),
                          onPressed: () async {
                            final dev = await _quickCreateDevice(
                              protocol: DeviceProtocol.osc,
                            );
                            if (dev != null && mounted) {
                              setState(() {
                                _oscDeviceId = dev.id;
                                _oscDeviceName = dev.name;
                              });
                            }
                          },
                        ),
                      ],
                    ),
                    const SizedBox(height: 8),
                    Row(
                      children: [
                        Expanded(
                          child: TextField(
                            controller: _oscAddrCtrl,
                            decoration: const InputDecoration(
                              labelText: 'OSC-Adresse',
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
                ),
              ),
            ],
            const SizedBox(height: 12),
            Wrap(
              spacing: 6,
              runSpacing: 6,
              crossAxisAlignment: WrapCrossAlignment.center,
              children: [
                Text(
                  'MIDI-Befehlsblöcke (${_blocks.length})',
                  style: const TextStyle(fontWeight: FontWeight.w700),
                ),
                const SizedBox(width: 6),
                FilledButton.tonalIcon(
                  onPressed: () => _addBlock(MidiStepType.programChange),
                  icon: const Icon(Icons.add, size: 15),
                  label: const Text('+ PC-Block (MSB/LSB/PC)'),
                ),
                OutlinedButton.icon(
                  onPressed: () => _addBlock(MidiStepType.controlChange),
                  icon: const Icon(Icons.tune, size: 15),
                  label: const Text('+ CC'),
                ),
                OutlinedButton.icon(
                  onPressed: () => _addBlock(MidiStepType.delayMs),
                  icon: const Icon(Icons.hourglass_bottom, size: 15),
                  label: const Text('+ Pause'),
                ),
              ],
            ),
            const SizedBox(height: 8),
            const Divider(height: 1),
            const SizedBox(height: 8),
            Expanded(
              child: _blocks.isEmpty
                  ? Center(
                      child: Text(
                        showOscSection
                            ? 'Optional: MIDI-Befehlsblöcke über die Buttons oben hinzufügen.'
                            : 'Noch keine MIDI-Blöcke. Tippe oben auf „+ PC-Block (MSB/LSB/PC)“.',
                        style: TextStyle(color: StageColors.textMuted),
                      ),
                    )
                  : ListView.builder(
                      itemCount: _blocks.length,
                      itemBuilder: (_, i) =>
                          _buildBlockCard(i, _blocks[i], midiDevices),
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
          onPressed: () {
            final name = _nameCtrl.text.trim();
            if (name.isEmpty) return;
            final steps =
                _blocks.map((b) => b.toStep(repo.db.midiDevices)).toList();
            final isOsc = _oscAddrCtrl.text.trim().isNotEmpty;
            Navigator.pop(
              context,
              MidiPreset(
                id: widget.preset.id,
                name: name,
                users: _users,
                steps: steps,
                deviceId: isOsc ? _oscDeviceId : '',
                deviceName: isOsc ? _oscDeviceName : '',
                oscAddress: _oscAddrCtrl.text.trim(),
                oscArg: _oscArgCtrl.text.trim(),
                notes: widget.preset.notes,
                active: true,
              ),
            );
          },
          icon: const Icon(Icons.check, size: 17),
          label: const Text('Speichern'),
        ),
      ],
    );
  }
}
