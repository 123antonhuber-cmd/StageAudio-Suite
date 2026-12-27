import 'package:flutter/material.dart';
import 'package:uuid/uuid.dart';

import '../../data/stagebook_repository.dart';
import '../../models/stagebook_models.dart';
import '../../utils/setlist_timing.dart';
import '../theme/stage_theme.dart';

/// Structured global catalog of all setlists with duration summary & management actions.
class SetlistCatalogDialog extends StatelessWidget {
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
  Widget build(BuildContext context) {
    final size = MediaQuery.sizeOf(context);
    final dialogW = (size.width * 0.90).clamp(320.0, 960.0);
    final dialogH = (size.height * 0.80).clamp(400.0, 660.0);
    return AlertDialog(
      title: Row(
        children: [
          Container(
            padding: const EdgeInsets.all(6),
            decoration: BoxDecoration(
              color: StageColors.amber.withValues(alpha: 0.16),
              borderRadius: BorderRadius.circular(8),
            ),
            child: Icon(Icons.queue_music, color: StageColors.amber, size: 20),
          ),
          const SizedBox(width: 10),
          const Expanded(
            child: Text('Setlist-Katalog', overflow: TextOverflow.ellipsis),
          ),
        ],
      ),
      content: SizedBox(
        width: dialogW,
        height: dialogH,
        child: SetlistCatalogBody(
          repository: repository,
          activeSetlistId: activeSetlistId,
          defaultSongDurationSec: defaultSongDurationSec,
          onSelectSetlist: onSelectSetlist,
          onCreateSetlist: onCreateSetlist,
          onEditSetlist: onEditSetlist,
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

class SetlistCatalogBody extends StatefulWidget {
  const SetlistCatalogBody({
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
  State<SetlistCatalogBody> createState() => _SetlistCatalogBodyState();
}

class _SetlistCatalogBodyState extends State<SetlistCatalogBody> {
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

    return Column(
      children: [
        Row(
          children: [
            Expanded(
              child: Text(
                '${filtered.length} Setlist(s)',
                style: TextStyle(
                  fontSize: 12.5,
                  fontWeight: FontWeight.w700,
                  color: StageColors.textMuted,
                ),
              ),
            ),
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
        const SizedBox(height: 8),
        Container(
          padding: const EdgeInsets.all(10),
          decoration: BoxDecoration(
            color: StageColors.bgMain,
            borderRadius: BorderRadius.circular(10),
            border: Border.all(color: StageColors.border),
          ),
          child: Row(
            children: [
              Expanded(
                child: TextField(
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
            ),
            const SizedBox(height: 10),
            Expanded(
              child: filtered.isEmpty
                  ? Center(
                      child: Text(
                        'Keine Setlists gefunden.',
                        style: TextStyle(color: StageColors.textMuted),
                      ),
                    )
                  : ListView.separated(
                      itemCount: filtered.length,
                      separatorBuilder: (_, _) => const SizedBox(height: 6),
                      itemBuilder: (_, i) {
                        final sl = filtered[i];
                        final isActive = sl.id == widget.activeSetlistId;
                        final sets = sl.entries
                            .where(
                                (e) => e.entryType == SetlistEntryType.setBreak)
                            .length;
                        final dur = _totalDurationSec(sl);

                        return InkWell(
                          onTap: () {
                            Navigator.pop(context);
                            widget.onSelectSetlist(sl);
                          },
                          borderRadius: BorderRadius.circular(9),
                          child: Container(
                            padding: const EdgeInsets.symmetric(
                              horizontal: 12,
                              vertical: 10,
                            ),
                            decoration: BoxDecoration(
                              color: StageColors.bgMain,
                              borderRadius: BorderRadius.circular(9),
                              border: Border.all(
                                color: isActive
                                    ? StageColors.green
                                    : StageColors.border,
                                width: isActive ? 1.5 : 1.0,
                              ),
                            ),
                            child: Row(
                              children: [
                                IconButton(
                                  tooltip: sl.isFavorite
                                      ? 'Aus Schnellauswahl entfernen'
                                      : 'Als Favorit markieren',
                                  visualDensity: VisualDensity.compact,
                                  icon: Icon(
                                    sl.isFavorite
                                        ? Icons.star
                                        : Icons.star_border,
                                    size: 21,
                                    color: sl.isFavorite
                                        ? StageColors.amber
                                        : StageColors.textMuted,
                                  ),
                                  onPressed: () async {
                                    await repo.toggleSetlistFavorite(sl.id);
                                    if (mounted) setState(() {});
                                  },
                                ),
                                const SizedBox(width: 6),
                                Expanded(
                                  child: Column(
                                    crossAxisAlignment:
                                        CrossAxisAlignment.start,
                                    children: [
                                      Row(
                                        children: [
                                          Expanded(
                                            child: Text(
                                              sl.name,
                                              style: TextStyle(
                                                fontSize: 14,
                                                fontWeight: isActive
                                                    ? FontWeight.w800
                                                    : FontWeight.w700,
                                              ),
                                              overflow: TextOverflow.ellipsis,
                                            ),
                                          ),
                                          if (isActive)
                                            Container(
                                              padding:
                                                  const EdgeInsets.symmetric(
                                                horizontal: 7,
                                                vertical: 2,
                                              ),
                                              decoration: BoxDecoration(
                                                color: StageColors.green
                                                    .withValues(alpha: 0.18),
                                                borderRadius:
                                                    BorderRadius.circular(8),
                                              ),
                                              child: Text(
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
                                      const SizedBox(height: 3),
                                      Text(
                                        '${sl.songCount} Songs • $sets Sets • Gesamtdauer: ${formatDurationClock(dur)}',
                                        style: TextStyle(
                                          fontSize: 12,
                                          color: StageColors.textMuted,
                                        ),
                                      ),
                                    ],
                                  ),
                                ),
                                const SizedBox(width: 8),
                                OutlinedButton.icon(
                                  onPressed: () async {
                                    await widget.onEditSetlist(sl);
                                    if (mounted) setState(() {});
                                  },
                                  icon: const Icon(Icons.edit_outlined,
                                      size: 15),
                                  label: const Text('Bearbeiten'),
                                ),
                                const SizedBox(width: 4),
                                IconButton(
                                  tooltip: 'Setlist laden',
                                  icon: Icon(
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
                                  tooltip: 'Duplizieren',
                                  icon: const Icon(Icons.copy_outlined,
                                      size: 17),
                                  onPressed: () => _duplicateSetlist(sl),
                                ),
                                IconButton(
                                  tooltip: 'In Papierkorb',
                                  icon: Icon(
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
                          ),
                        );
                      },
                    ),
            ),
          ],
        );
  }
}
