import 'package:flutter/material.dart';
import 'package:uuid/uuid.dart';

import '../../data/stagebook_repository.dart';
import '../../models/stagebook_models.dart';
import '../../utils/setlist_timing.dart';
import '../theme/stage_theme.dart';

/// Global searchable catalog of all setlists with duration summary & management actions.
class SetlistCatalogDialog extends StatefulWidget {
  const SetlistCatalogDialog({
    super.key,
    required this.repository,
    required this.activeSetlistId,
    this.defaultSongDurationSec = kDefaultSongDurationSec,
    required this.onSelectSetlist,
    required this.onCreateSetlist,
    required this.onEditSetlist,
  });

  final StageBookRepository repository;
  final String activeSetlistId;
  final int defaultSongDurationSec;
  final ValueChanged<Setlist> onSelectSetlist;
  final Future<void> Function() onCreateSetlist;
  final Future<void> Function(Setlist) onEditSetlist;

  @override
  State<SetlistCatalogDialog> createState() => _SetlistCatalogDialogState();
}

class _SetlistCatalogDialogState extends State<SetlistCatalogDialog> {
  final _uuid = const Uuid();
  String _query = '';
  bool _onlyFavorites = false;

  int _totalDurationSec(Setlist sl) {
    var total = 0;
    for (final e in sl.entries) {
      if (e.entryType != SetlistEntryType.song) continue;
      final s = widget.repository.db.songs[e.songId];
      if (s != null && !s.isDeleted) {
        total += s.durationSec > 0
            ? s.durationSec
            : widget.defaultSongDurationSec;
      }
    }
    return total;
  }

  Future<void> _duplicateSetlist(Setlist sl) async {
    final copy = Setlist(
      id: _uuid.v4(),
      name: '${sl.name} (Kopie)',
      users: List<String>.from(sl.users),
      notes: sl.notes,
      entries: sl.entries
          .map((e) => SetlistEntry(
                id: _uuid.v4(),
                entryType: e.entryType,
                songId: e.songId,
                label: e.label,
              ))
          .toList(),
    );
    await widget.repository.upsertSetlist(copy);
    if (mounted) setState(() {});
  }

  @override
  Widget build(BuildContext context) {
    final repo = widget.repository;
    final q = _query.trim().toLowerCase();
    final filtered = repo.activeSetlists.where((s) {
      if (_onlyFavorites && !s.isFavorite) return false;
      if (q.isNotEmpty && !s.name.toLowerCase().contains(q)) return false;
      return true;
    }).toList()
      ..sort((a, b) {
        if (a.isFavorite != b.isFavorite) return a.isFavorite ? -1 : 1;
        return a.name.toLowerCase().compareTo(b.name.toLowerCase());
      });

    return AlertDialog(
      title: Row(
        children: [
          const Icon(Icons.queue_music, color: StageColors.amber),
          const SizedBox(width: 8),
          Text('Setlist-Katalog (${filtered.length})'),
          const Spacer(),
          FilledButton.icon(
            onPressed: () async {
              await widget.onCreateSetlist();
              if (mounted) setState(() {});
            },
            icon: const Icon(Icons.playlist_add, size: 18),
            label: const Text('Neue Setlist'),
          ),
        ],
      ),
      content: SizedBox(
        width: (MediaQuery.sizeOf(context).width * 0.88).clamp(320.0, 780.0),
        height: (MediaQuery.sizeOf(context).height * 0.72).clamp(360.0, 520.0),
        child: Column(
          children: [
            Row(
              children: [
                Expanded(
                  child: TextField(
                    autofocus: true,
                    onChanged: (v) => setState(() => _query = v),
                    decoration: const InputDecoration(
                      hintText: 'Setlist suchen...',
                      prefixIcon: Icon(Icons.search, size: 18),
                    ),
                  ),
                ),
                const SizedBox(width: 8),
                FilterChip(
                  avatar: Icon(
                    Icons.star,
                    size: 15,
                    color: _onlyFavorites
                        ? StageColors.amber
                        : StageColors.textMuted,
                  ),
                  label: const Text('Nur Favoriten'),
                  selected: _onlyFavorites,
                  onSelected: (v) => setState(() => _onlyFavorites = v),
                ),
              ],
            ),
            const SizedBox(height: 10),
            const Divider(height: 1),
            Expanded(
              child: filtered.isEmpty
                  ? const Center(
                      child: Text(
                        'Keine Setlists gefunden.',
                        style: TextStyle(color: StageColors.textMuted),
                      ),
                    )
                  : ListView.separated(
                      itemCount: filtered.length,
                      separatorBuilder: (_, _) => const Divider(height: 1),
                      itemBuilder: (_, i) {
                        final sl = filtered[i];
                        final isActive = sl.id == widget.activeSetlistId;
                        final sets = sl.entries
                            .where((e) => e.entryType == SetlistEntryType.setBreak)
                            .length;
                        final dur = _totalDurationSec(sl);

                        return ListTile(
                          onTap: () {
                            Navigator.pop(context);
                            widget.onSelectSetlist(sl);
                          },
                          leading: Icon(
                            isActive ? Icons.play_circle_filled : Icons.queue_music,
                            color: isActive ? StageColors.green : StageColors.cyan,
                          ),
                          title: Row(
                            children: [
                              Expanded(
                                child: Text(
                                  sl.name,
                                  style: TextStyle(
                                    fontWeight: isActive
                                        ? FontWeight.w800
                                        : FontWeight.w600,
                                  ),
                                ),
                              ),
                              if (isActive)
                                Container(
                                  padding: const EdgeInsets.symmetric(
                                    horizontal: 6,
                                    vertical: 1,
                                  ),
                                  decoration: BoxDecoration(
                                    color: StageColors.green.withValues(alpha: 0.2),
                                    borderRadius: BorderRadius.circular(6),
                                  ),
                                  child: const Text(
                                    'AKTIV',
                                    style: TextStyle(
                                      fontSize: 10,
                                      fontWeight: FontWeight.w800,
                                      color: StageColors.green,
                                    ),
                                  ),
                                ),
                            ],
                          ),
                          subtitle: Text(
                            '${sl.songCount} Songs • $sets Sets • Gesamtdauer: ${formatDurationClock(dur)}',
                            style: const TextStyle(fontSize: 12),
                          ),
                          trailing: Row(
                            mainAxisSize: MainAxisSize.min,
                            children: [
                              IconButton(
                                tooltip: sl.isFavorite
                                    ? 'Aus Schnellauswahl entfernen'
                                    : 'Als Favorit (Schnellauswahl) markieren',
                                icon: Icon(
                                  sl.isFavorite
                                      ? Icons.star
                                      : Icons.star_border,
                                  size: 20,
                                  color: sl.isFavorite
                                      ? StageColors.amber
                                      : StageColors.textMuted,
                                ),
                                onPressed: () async {
                                  await repo.toggleSetlistFavorite(sl.id);
                                  if (mounted) setState(() {});
                                },
                              ),
                              IconButton(
                                tooltip: 'Setlist laden',
                                icon: const Icon(
                                  Icons.open_in_new,
                                  size: 18,
                                  color: StageColors.cyan,
                                ),
                                onPressed: () {
                                  Navigator.pop(context);
                                  widget.onSelectSetlist(sl);
                                },
                              ),
                              IconButton(
                                tooltip: 'Bearbeiten',
                                icon: const Icon(Icons.edit_outlined, size: 18),
                                onPressed: () async {
                                  await widget.onEditSetlist(sl);
                                  if (mounted) setState(() {});
                                },
                              ),
                              IconButton(
                                tooltip: 'Duplizieren',
                                icon: const Icon(Icons.copy_outlined, size: 17),
                                onPressed: () => _duplicateSetlist(sl),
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
                                      title: const Text('Setlist löschen?'),
                                      content: Text(
                                        '"${sl.name}" wird in den Papierkorb verschoben.',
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
                                    await repo.softDeleteSetlist(sl.id);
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
