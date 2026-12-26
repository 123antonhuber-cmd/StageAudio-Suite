import 'package:flutter/material.dart';

import '../../data/stagebook_repository.dart';
import '../../models/stagebook_models.dart';
import '../theme/stage_theme.dart';

/// Full searchable, filterable catalog of all songs in StageBook.
class SongCatalogDialog extends StatefulWidget {
  const SongCatalogDialog({
    super.key,
    required this.repository,
    required this.onOpenSong,
    required this.onCreateSong,
    required this.onEditSong,
    required this.onAssignDocuments,
    required this.onEditMidiOsc,
  });

  final StageBookRepository repository;
  final ValueChanged<Song> onOpenSong;
  final Future<void> Function() onCreateSong;
  final Future<void> Function(Song) onEditSong;
  final Future<void> Function(Song) onAssignDocuments;
  final Future<void> Function(Song) onEditMidiOsc;

  @override
  State<SongCatalogDialog> createState() => _SongCatalogDialogState();
}

class _SongCatalogDialogState extends State<SongCatalogDialog> {
  static const _singerFilters = [
    'Alle',
    'Frau',
    'Toni',
    'Jörg',
    'Wolfi',
    'Frank',
    'Instrumental',
  ];

  String _query = '';
  String _singerFilter = 'Alle';
  bool _onlyActive = true;
  bool _onlyWithOsc = false;
  bool _onlyWithMyDoc = false;

  bool _matchesSingerFilter(Song s) {
    if (_singerFilter == 'Alle') return true;
    final p = s.primarySinger.toLowerCase();
    switch (_singerFilter) {
      case 'Frau':
        return p.contains('frau') || p.contains('sängerin') || p.contains('bianca') || p.contains('kessy');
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

  @override
  Widget build(BuildContext context) {
    final repo = widget.repository;
    final activeUser = repo.activeUser;
    final q = _query.trim().toLowerCase();

    final filtered = repo.activeSongs.where((s) {
      if (_onlyActive && !s.active) return false;
      if (!_matchesSingerFilter(s)) return false;
      if (_onlyWithOsc && s.stagePlayerSongName.isEmpty) return false;
      if (_onlyWithMyDoc &&
          repo.documentsForSongAndUser(s, activeUser.id).isEmpty) {
        return false;
      }
      if (q.isNotEmpty) {
        final match = s.title.toLowerCase().contains(q) ||
            s.artist.toLowerCase().contains(q) ||
            s.musicalKey.toLowerCase().contains(q) ||
            s.stagePlayerSongName.toLowerCase().contains(q) ||
            s.tags.any((t) => t.toLowerCase().contains(q));
        if (!match) return false;
      }
      return true;
    }).toList();

    return AlertDialog(
      title: Row(
        children: [
          const Icon(Icons.library_music, color: StageColors.cyan),
          const SizedBox(width: 8),
          Text('Song-Katalog (${filtered.length} / ${repo.activeSongs.length})'),
          const Spacer(),
          FilledButton.icon(
            onPressed: () async {
              await widget.onCreateSong();
              if (mounted) setState(() {});
            },
            icon: const Icon(Icons.add, size: 16),
            label: const Text('Neuer Song'),
          ),
        ],
      ),
      content: SizedBox(
        width: (MediaQuery.sizeOf(context).width * 0.88).clamp(320.0, 960.0),
        height: (MediaQuery.sizeOf(context).height * 0.72).clamp(360.0, 580.0),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            TextField(
              autofocus: true,
              onChanged: (v) => setState(() => _query = v),
              decoration: const InputDecoration(
                hintText: 'Suche Titel, Interpret, Tonart, Tag, StagePlayer-Name...',
                prefixIcon: Icon(Icons.search, size: 18),
              ),
            ),
            const SizedBox(height: 8),
            Wrap(
              spacing: 6,
              runSpacing: 6,
              children: [
                ..._singerFilters.map((label) {
                  final c = label == 'Alle' ? null : singerColorFor(label);
                  return ChoiceChip(
                    label: Text(label),
                    selected: _singerFilter == label,
                    selectedColor: c?.withValues(alpha: 0.35),
                    onSelected: (_) => setState(() => _singerFilter = label),
                  );
                }),
                FilterChip(
                  label: const Text('Nur aktive'),
                  selected: _onlyActive,
                  onSelected: (v) => setState(() => _onlyActive = v),
                ),
                FilterChip(
                  label: const Text('Mit OSC'),
                  selected: _onlyWithOsc,
                  onSelected: (v) => setState(() => _onlyWithOsc = v),
                ),
                FilterChip(
                  label: Text('Mit Dokument (${activeUser.displayName})'),
                  selected: _onlyWithMyDoc,
                  onSelected: (v) => setState(() => _onlyWithMyDoc = v),
                ),
              ],
            ),
            const SizedBox(height: 10),
            const Divider(height: 1),
            Expanded(
              child: filtered.isEmpty
                  ? const Center(
                      child: Text(
                        'Keine Songs für diesen Filter gefunden.',
                        style: TextStyle(color: StageColors.textMuted),
                      ),
                    )
                  : ListView.separated(
                      itemCount: filtered.length,
                      separatorBuilder: (_, _) => const Divider(height: 1),
                      itemBuilder: (_, i) {
                        final s = filtered[i];
                        final c = singerColorFor(s.primarySinger);
                        final myDocs =
                            repo.documentsForSongAndUser(s, activeUser.id).length;
                        final allDocs = repo
                            .documentsForSongAndUser(
                              s,
                              activeUser.id,
                              includeAllBandUsers: true,
                            )
                            .length;
                        final midiCount = s.midiPresetIds
                            .map((id) => repo.db.midiPresets[id])
                            .whereType<MidiPreset>()
                            .where((p) => p.active && !p.isOscPreset)
                            .length;

                        return ListTile(
                          dense: true,
                          onTap: () {
                            Navigator.pop(context);
                            widget.onOpenSong(s);
                          },
                          leading: Container(
                            width: 6,
                            height: 36,
                            decoration: BoxDecoration(
                              color: c ?? StageColors.border,
                              borderRadius: BorderRadius.circular(3),
                            ),
                          ),
                          title: Row(
                            children: [
                              Expanded(
                                child: Text(
                                  s.title,
                                  style: const TextStyle(fontWeight: FontWeight.w700),
                                  overflow: TextOverflow.ellipsis,
                                ),
                              ),
                              if (!s.active)
                                Container(
                                  margin: const EdgeInsets.only(left: 6),
                                  padding: const EdgeInsets.symmetric(
                                    horizontal: 6,
                                    vertical: 1,
                                  ),
                                  decoration: BoxDecoration(
                                    color: StageColors.textMuted
                                        .withValues(alpha: 0.2),
                                    borderRadius: BorderRadius.circular(8),
                                  ),
                                  child: const Text(
                                    'Archiv',
                                    style: TextStyle(
                                      fontSize: 10,
                                      fontWeight: FontWeight.w600,
                                      color: StageColors.textMuted,
                                    ),
                                  ),
                                ),
                              if (s.primarySinger.isNotEmpty)
                                Container(
                                  margin: const EdgeInsets.only(left: 6),
                                  padding: const EdgeInsets.symmetric(
                                    horizontal: 6,
                                    vertical: 1,
                                  ),
                                  decoration: BoxDecoration(
                                    color: (c ?? StageColors.textMuted)
                                        .withValues(alpha: 0.2),
                                    borderRadius: BorderRadius.circular(8),
                                  ),
                                  child: Text(
                                    s.primarySinger,
                                    style: TextStyle(
                                      fontSize: 10,
                                      fontWeight: FontWeight.w700,
                                      color: c ?? StageColors.textPrimary,
                                    ),
                                  ),
                                ),
                              if (s.stagePlayerSongName.isNotEmpty)
                                const Padding(
                                  padding: EdgeInsets.only(left: 6),
                                  child: Icon(
                                    Icons.link,
                                    size: 14,
                                    color: StageColors.green,
                                  ),
                                ),
                            ],
                          ),
                          subtitle: Text(
                            [
                              if (s.artist.isNotEmpty) s.artist,
                              if (s.musicalKey.isNotEmpty) s.musicalKey,
                              if (s.tempo.isNotEmpty) '${s.tempo} BPM',
                              if (s.formattedDuration.isNotEmpty) s.formattedDuration,
                              'Docs: $myDocs/$allDocs',
                              'MIDI: $midiCount',
                            ].join(' • '),
                            maxLines: 1,
                            overflow: TextOverflow.ellipsis,
                            style: const TextStyle(fontSize: 11),
                          ),
                          trailing: Row(
                            mainAxisSize: MainAxisSize.min,
                            children: [
                              IconButton(
                                tooltip: 'Dokumente zuweisen',
                                icon: const Icon(
                                  Icons.assignment_ind_outlined,
                                  size: 18,
                                ),
                                onPressed: () async {
                                  await widget.onAssignDocuments(s);
                                  if (mounted) setState(() {});
                                },
                              ),
                              IconButton(
                                tooltip: 'MIDI & OSC bearbeiten',
                                icon: const Icon(
                                  Icons.piano,
                                  size: 18,
                                  color: StageColors.purple,
                                ),
                                onPressed: () async {
                                  await widget.onEditMidiOsc(s);
                                  if (mounted) setState(() {});
                                },
                              ),
                              IconButton(
                                tooltip: 'Song bearbeiten',
                                icon: const Icon(Icons.edit_outlined, size: 18),
                                onPressed: () async {
                                  await widget.onEditSong(s);
                                  if (mounted) setState(() {});
                                },
                              ),
                              IconButton(
                                tooltip: 'In Papierkorb',
                                icon: const Icon(
                                  Icons.delete_outline,
                                  size: 18,
                                  color: StageColors.red,
                                ),
                                onPressed: () async {
                                  final ok = await showDialog<bool>(
                                    context: context,
                                    builder: (ctx) => AlertDialog(
                                      title: const Text('Song löschen?'),
                                      content: Text(
                                        '"${s.title}" wird in den Papierkorb verschoben.',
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
                                            backgroundColor: StageColors.red,
                                          ),
                                          child: const Text('Löschen'),
                                        ),
                                      ],
                                    ),
                                  );
                                  if (ok == true) {
                                    await repo.softDeleteSong(s.id);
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
        FilledButton(
          onPressed: () => Navigator.pop(context),
          child: const Text('Schließen'),
        ),
      ],
    );
  }
}
