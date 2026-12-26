import 'package:flutter/material.dart';
import 'package:uuid/uuid.dart';

import '../../models/stagebook_models.dart';
import '../../utils/rich_lyrics_parser.dart';
import '../theme/stage_theme.dart';

class SongEditorDialog extends StatefulWidget {
  const SongEditorDialog({
    super.key,
    this.existingSong,
    required this.activeUser,
    required this.userSongSettings,
    required this.onSave,
    this.onDelete,
    this.onOpenDocuments,
    this.onOpenMidiOsc,
  });

  final Song? existingSong;
  final BandUser activeUser;
  final UserSongSettings? userSongSettings;
  final Future<void> Function(
    Song song,
    String personalLyrics,
    String personalNotes,
  ) onSave;
  final Future<void> Function()? onDelete;
  final VoidCallback? onOpenDocuments;
  final VoidCallback? onOpenMidiOsc;

  @override
  State<SongEditorDialog> createState() => _SongEditorDialogState();
}

class _SongEditorDialogState extends State<SongEditorDialog> {
  static const _quickSingers = [
    'Frau',
    'Toni',
    'Jörg',
    'Wolfi',
    'Frank',
    'Instrumental',
  ];

  late final TextEditingController _titleCtrl;
  late final TextEditingController _artistCtrl;
  late final TextEditingController _singerCtrl;
  late final TextEditingController _singer2Ctrl;
  late final TextEditingController _guitarCtrl;
  late final TextEditingController _keysCtrl;
  late final TextEditingController _keyCtrl;
  late final TextEditingController _tempoCtrl;
  late final TextEditingController _durCtrl;
  late final TextEditingController _spNameCtrl;
  late final StyledLyricsController _personalLyricsCtrl;
  late final TextEditingController _personalNotesCtrl;
  late bool _isActive;

  @override
  void initState() {
    super.initState();
    final s = widget.existingSong;
    _titleCtrl = TextEditingController(text: s?.title ?? '');
    _artistCtrl = TextEditingController(text: s?.artist ?? '');
    _singerCtrl = TextEditingController(text: s?.customFields['Sänger'] ?? '');
    _singer2Ctrl = TextEditingController(text: s?.customFields['Sänger 2'] ?? '');
    _guitarCtrl = TextEditingController(text: s?.customFields['Gitarre'] ?? '');
    _keysCtrl = TextEditingController(text: s?.customFields['Keys'] ?? '');
    _keyCtrl = TextEditingController(text: s?.musicalKey ?? '');
    _tempoCtrl = TextEditingController(text: s?.tempo ?? '');
    _durCtrl = TextEditingController(
      text: s != null && s.durationSec > 0 ? s.formattedDuration : '',
    );
    _spNameCtrl = TextEditingController(text: s?.stagePlayerSongName ?? '');
    _personalLyricsCtrl = StyledLyricsController.fromHtml(
      widget.userSongSettings?.reflowLyricsText ?? '',
    );
    _personalNotesCtrl = TextEditingController(
      text: widget.userSongSettings?.personalNotes ?? '',
    );
    _isActive = s?.active ?? true;
  }

  @override
  void dispose() {
    _titleCtrl.dispose();
    _artistCtrl.dispose();
    _singerCtrl.dispose();
    _singer2Ctrl.dispose();
    _guitarCtrl.dispose();
    _keysCtrl.dispose();
    _keyCtrl.dispose();
    _tempoCtrl.dispose();
    _durCtrl.dispose();
    _spNameCtrl.dispose();
    _personalLyricsCtrl.dispose();
    _personalNotesCtrl.dispose();
    super.dispose();
  }

  int _parseDurationSec(String raw) {
    final t = raw.trim();
    if (t.isEmpty) return 0;
    if (t.contains(':')) {
      final parts = t.split(':');
      final m = int.tryParse(parts[0]) ?? 0;
      final s = parts.length > 1 ? (int.tryParse(parts[1]) ?? 0) : 0;
      return m * 60 + s;
    }
    return int.tryParse(t) ?? 0;
  }

  @override
  Widget build(BuildContext context) {
    final isNew = widget.existingSong == null;
    final userName = widget.activeUser.displayName;

    return AlertDialog(
      title: Text(isNew ? 'Neuer Song' : 'Song bearbeiten'),
      content: SizedBox(
        width: 600,
        child: SingleChildScrollView(
          child: Column(
            mainAxisSize: MainAxisSize.min,
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              TextField(
                controller: _titleCtrl,
                decoration: const InputDecoration(labelText: 'Songtitel *'),
              ),
              const SizedBox(height: 10),
              TextField(
                controller: _artistCtrl,
                decoration: const InputDecoration(labelText: 'Interpret'),
              ),
              const SizedBox(height: 10),
              Row(
                children: [
                  Expanded(
                    child: TextField(
                      controller: _singerCtrl,
                      decoration: const InputDecoration(
                        labelText: 'Sänger (bestimmt Song-Farbe)',
                      ),
                    ),
                  ),
                  const SizedBox(width: 8),
                  Expanded(
                    child: TextField(
                      controller: _singer2Ctrl,
                      decoration: const InputDecoration(
                        labelText: 'Sänger 2 (optional)',
                      ),
                    ),
                  ),
                ],
              ),
              const SizedBox(height: 6),
              Wrap(
                spacing: 6,
                runSpacing: 4,
                children: _quickSingers.map((name) {
                  final c = singerColorFor(name);
                  final selected =
                      _singerCtrl.text.trim().toLowerCase() == name.toLowerCase();
                  return ChoiceChip(
                    label: Text(name),
                    selected: selected,
                    selectedColor: c?.withValues(alpha: 0.35),
                    onSelected: (_) => setState(() => _singerCtrl.text = name),
                  );
                }).toList(),
              ),
              const SizedBox(height: 10),
              Row(
                children: [
                  Expanded(
                    child: TextField(
                      controller: _keyCtrl,
                      decoration: const InputDecoration(labelText: 'Tonart'),
                    ),
                  ),
                  const SizedBox(width: 8),
                  Expanded(
                    child: TextField(
                      controller: _tempoCtrl,
                      decoration: const InputDecoration(labelText: 'Tempo (BPM)'),
                    ),
                  ),
                  const SizedBox(width: 8),
                  Expanded(
                    child: TextField(
                      controller: _durCtrl,
                      decoration: const InputDecoration(labelText: 'Dauer (mm:ss)'),
                    ),
                  ),
                ],
              ),
              const SizedBox(height: 10),
              Row(
                children: [
                  Expanded(
                    child: TextField(
                      controller: _guitarCtrl,
                      decoration: const InputDecoration(labelText: 'Gitarre'),
                    ),
                  ),
                  const SizedBox(width: 8),
                  Expanded(
                    child: TextField(
                      controller: _keysCtrl,
                      decoration: const InputDecoration(labelText: 'Keys'),
                    ),
                  ),
                ],
              ),
              const SizedBox(height: 10),
              TextField(
                controller: _spNameCtrl,
                decoration: const InputDecoration(
                  labelText: 'StagePlayer Pro Songname (OSC /stageplayer/song)',
                ),
              ),
              SwitchListTile(
                contentPadding: EdgeInsets.zero,
                title: const Text('Song aktiv (deaktivierte Songs gelten als Archiv)'),
                value: _isActive,
                onChanged: (v) => setState(() => _isActive = v),
              ),
              if (!isNew &&
                  (widget.onOpenDocuments != null ||
                      widget.onOpenMidiOsc != null)) ...[
                const SizedBox(height: 10),
                Wrap(
                  spacing: 8,
                  children: [
                    if (widget.onOpenDocuments != null)
                      OutlinedButton.icon(
                        onPressed: () {
                          Navigator.pop(context);
                          widget.onOpenDocuments!();
                        },
                        icon: const Icon(Icons.assignment_ind_outlined, size: 16),
                        label: const Text('Dokumente zuweisen'),
                      ),
                    if (widget.onOpenMidiOsc != null)
                      OutlinedButton.icon(
                        onPressed: () {
                          Navigator.pop(context);
                          widget.onOpenMidiOsc!();
                        },
                        icon: const Icon(Icons.piano, size: 16),
                        label: const Text('MIDI / OSC bearbeiten'),
                      ),
                  ],
                ),
              ],
              const Divider(height: 22),
              Text(
                'Persönliche Inhalte — nur für "$userName"',
                style: const TextStyle(
                  fontSize: 12,
                  fontWeight: FontWeight.w700,
                  color: StageColors.amber,
                ),
              ),
              const SizedBox(height: 8),
              TextField(
                controller: _personalNotesCtrl,
                maxLines: 3,
                decoration: InputDecoration(
                  labelText: 'Persönliche Notizen ($userName)',
                  alignLabelWithHint: true,
                ),
              ),
              const SizedBox(height: 10),
              Wrap(
                spacing: 6,
                runSpacing: 4,
                children: [
                  ActionChip(
                    label: const Text('Fett'),
                    onPressed: _personalLyricsCtrl.toggleBold,
                  ),
                  ActionChip(
                    label: const Text('Unterstr.'),
                    onPressed: _personalLyricsCtrl.toggleUnderline,
                  ),
                  ActionChip(
                    label: const Text('Grün', style: TextStyle(color: Color(0xFF51D43E))),
                    onPressed: () =>
                        _personalLyricsCtrl.setColor(const Color(0xFF51D43E)),
                  ),
                  ActionChip(
                    label: const Text('Gelb', style: TextStyle(color: Color(0xFFF0BE03))),
                    onPressed: () =>
                        _personalLyricsCtrl.setColor(const Color(0xFFF0BE03)),
                  ),
                  ActionChip(
                    label: const Text('Cyan', style: TextStyle(color: Color(0xFF32C1F1))),
                    onPressed: () =>
                        _personalLyricsCtrl.setColor(const Color(0xFF32C1F1)),
                  ),
                  ActionChip(
                    label: const Text('Orange', style: TextStyle(color: Color(0xFFF68B27))),
                    onPressed: () =>
                        _personalLyricsCtrl.setColor(const Color(0xFFF68B27)),
                  ),
                  ActionChip(
                    label: const Text('Standard'),
                    onPressed: () => _personalLyricsCtrl.setColor(null),
                  ),
                ],
              ),
              const SizedBox(height: 6),
              TextField(
                controller: _personalLyricsCtrl,
                maxLines: 6,
                style: const TextStyle(fontSize: 15, height: 1.35),
                decoration: InputDecoration(
                  labelText: 'Persönlicher Songtext ($userName)',
                  alignLabelWithHint: true,
                ),
              ),
            ],
          ),
        ),
      ),
      actions: [
        if (!isNew && widget.onDelete != null)
          TextButton(
            onPressed: () async {
              final ok = await showDialog<bool>(
                context: context,
                builder: (ctx) => AlertDialog(
                  title: const Text('Song löschen?'),
                  content: Text(
                    '"${widget.existingSong!.title}" wird in den Papierkorb verschoben.',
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
            style: TextButton.styleFrom(foregroundColor: StageColors.red),
            child: const Text('In Papierkorb'),
          ),
        TextButton(
          onPressed: () => Navigator.pop(context),
          child: const Text('Abbrechen'),
        ),
        FilledButton(
          onPressed: () async {
            final title = _titleCtrl.text.trim();
            if (title.isEmpty) return;
            final song = widget.existingSong ??
                Song(id: const Uuid().v4(), title: title);
            song
              ..title = title
              ..artist = _artistCtrl.text.trim()
              ..musicalKey = _keyCtrl.text.trim()
              ..tempo = _tempoCtrl.text.trim()
              ..durationSec = _parseDurationSec(_durCtrl.text)
              ..stagePlayerSongName = _spNameCtrl.text.trim()
              ..active = _isActive;

            void setOrRemove(String key, String val) {
              final t = val.trim();
              if (t.isEmpty) {
                song.customFields.remove(key);
              } else {
                song.customFields[key] = t;
              }
            }

            setOrRemove('Sänger', _singerCtrl.text);
            setOrRemove('Sänger 2', _singer2Ctrl.text);
            setOrRemove('Gitarre', _guitarCtrl.text);
            setOrRemove('Keys', _keysCtrl.text);

            await widget.onSave(
              song,
              _personalLyricsCtrl.toHtml(),
              _personalNotesCtrl.text.trim(),
            );
            if (context.mounted) Navigator.pop(context);
          },
          child: const Text('Speichern'),
        ),
      ],
    );
  }
}
