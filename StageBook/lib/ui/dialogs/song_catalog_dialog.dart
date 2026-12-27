import 'package:flutter/material.dart';

import '../../data/stagebook_repository.dart';
import '../../models/stagebook_models.dart';
import '../theme/stage_theme.dart';

/// Structured, searchable & filterable catalog of all songs in StageBook.
class SongCatalogDialog extends StatelessWidget {
  const SongCatalogDialog({
    super.key,
    required this.repository,
    this.activeSongId,
    required this.onOpenSong,
    required this.onCreateSong,
    required this.onEditSong,
  });

  final StageBookRepository repository;
  final String? activeSongId;
  final ValueChanged<Song> onOpenSong;
  final Future<void> Function() onCreateSong;
  final Future<void> Function(Song) onEditSong;

  @override
  Widget build(BuildContext context) {
    final size = MediaQuery.sizeOf(context);
    final dialogW = (size.width * 0.92).clamp(320.0, 1060.0);
    final dialogH = (size.height * 0.82).clamp(400.0, 700.0);
    return AlertDialog(
      title: Row(
        children: [
          Container(
            padding: const EdgeInsets.all(6),
            decoration: BoxDecoration(
              color: StageColors.cyan.withValues(alpha: 0.16),
              borderRadius: BorderRadius.circular(8),
            ),
            child: Icon(Icons.library_music, color: StageColors.cyan, size: 20),
          ),
          const SizedBox(width: 10),
          const Expanded(
            child: Text('Song-Katalog', overflow: TextOverflow.ellipsis),
          ),
        ],
      ),
      content: SizedBox(
        width: dialogW,
        height: dialogH,
        child: SongCatalogBody(
          repository: repository,
          activeSongId: activeSongId,
          onOpenSong: onOpenSong,
          onCreateSong: onCreateSong,
          onEditSong: onEditSong,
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

class SongCatalogBody extends StatefulWidget {
  const SongCatalogBody({
    super.key,
    required this.repository,
    this.activeSongId,
    required this.onOpenSong,
    required this.onCreateSong,
    required this.onEditSong,
  });

  final StageBookRepository repository;
  final String? activeSongId;
  final ValueChanged<Song> onOpenSong;
  final Future<void> Function() onCreateSong;
  final Future<void> Function(Song) onEditSong;

  @override
  State<SongCatalogBody> createState() => _SongCatalogBodyState();
}

class _SongCatalogBodyState extends State<SongCatalogBody> {
  final ScrollController _scrollController = ScrollController();
  final GlobalKey _activeSongKey = GlobalKey();
  bool _didInitialScroll = false;

  String _query = '';
  String _singerFilterId = '__ALL__';
  String _genreFilter = '__ALL__';
  bool _onlyActive = true;
  bool _onlyWithOsc = false;
  bool _onlyWithMyDoc = false;

  @override
  void dispose() {
    _scrollController.dispose();
    super.dispose();
  }

  void _scheduleInitialScroll(int activeIndex) {
    if (_didInitialScroll) return;
    _didInitialScroll = true;
    if (activeIndex < 0) return;

    WidgetsBinding.instance.addPostFrameCallback((_) {
      if (!mounted) return;
      final ctx = _activeSongKey.currentContext;
      if (ctx != null) {
        Scrollable.ensureVisible(
          ctx,
          alignment: 0.35,
          duration: Duration.zero,
        );
        return;
      }
      if (!_scrollController.hasClients) return;
      // Approximate card height (~64px) + separator (6px)
      const estItemHeight = 70.0;
      final target = (activeIndex * estItemHeight - 120.0).clamp(
        0.0,
        _scrollController.position.maxScrollExtent,
      );
      _scrollController.jumpTo(target);
      WidgetsBinding.instance.addPostFrameCallback((_) {
        if (!mounted) return;
        final ctx2 = _activeSongKey.currentContext;
        if (ctx2 != null) {
          Scrollable.ensureVisible(
            ctx2,
            alignment: 0.35,
            duration: Duration.zero,
          );
        }
      });
    });
  }

  bool _matchesSingerFilter(Song s, List<NamedColorOption> singers) {
    if (_singerFilterId == '__ALL__') return true;
    final opt = singers.cast<NamedColorOption?>().firstWhere(
          (o) => o?.id == _singerFilterId,
          orElse: () => null,
        );
    if (opt == null) return true;
    return opt.matches(s.primarySinger);
  }

  @override
  Widget build(BuildContext context) {
    final repo = widget.repository;
    final activeUser = repo.activeUser;
    final singers = repo.db.singers;
    final genreNamesSet = <String>{
      for (final g in repo.db.genres)
        if (g.name.trim().isNotEmpty) g.name.trim(),
      for (final s in repo.activeSongs)
        for (final t in s.tags)
          if (t.trim().isNotEmpty) t.trim(),
    };
    final genreNames = genreNamesSet.toList()
      ..sort((a, b) => a.toLowerCase().compareTo(b.toLowerCase()));
    final q = _query.trim().toLowerCase();

    final totalLiveActive = repo.liveActiveSongs.length;
    final filtered = repo.activeSongs.where((s) {
      if (_onlyActive && !s.active) return false;
      if (!_matchesSingerFilter(s, singers)) return false;
      if (_genreFilter != '__ALL__' &&
          !s.tags.any(
            (t) => t.trim().toLowerCase() == _genreFilter.toLowerCase(),
          )) {
        return false;
      }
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
            s.customFields.values.any((v) => v.toLowerCase().contains(q)) ||
            s.tags.any((t) => t.toLowerCase().contains(q));
        if (!match) return false;
      }
      return true;
    }).toList();

    final activeIdx = widget.activeSongId != null
        ? filtered.indexWhere((s) => s.id == widget.activeSongId)
        : -1;
    if (!_didInitialScroll) {
      _scheduleInitialScroll(activeIdx);
    }

    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        Row(
          children: [
            Expanded(
              child: Text(
                '${filtered.length} / ${_onlyActive ? '$totalLiveActive aktiv' : '${repo.activeSongs.length} gesamt'}',
                style: TextStyle(
                  fontSize: 12.5,
                  fontWeight: FontWeight.w700,
                  color: StageColors.textMuted,
                ),
                overflow: TextOverflow.ellipsis,
              ),
            ),
            FilledButton.icon(
              onPressed: () async {
                await widget.onCreateSong();
                if (mounted) setState(() {});
              },
              icon: const Icon(Icons.add, size: 17),
              label: const Text('Neuer Song'),
            ),
          ],
        ),
        const SizedBox(height: 8),
        // Structured Filter Toolbar
        Container(
          padding: const EdgeInsets.all(10),
          decoration: BoxDecoration(
            color: StageColors.bgMain,
            borderRadius: BorderRadius.circular(10),
            border: Border.all(color: StageColors.border),
          ),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              TextField(
                onChanged: (v) => setState(() => _query = v),
                decoration: const InputDecoration(
                  hintText:
                      'Suche Titel, Interpret, Genre, Tonart, Gitarre, Keys, StagePlayer-Name...',
                  prefixIcon: Icon(Icons.search, size: 18),
                ),
              ),
              const SizedBox(height: 8),
              Wrap(
                spacing: 6,
                runSpacing: 6,
                crossAxisAlignment: WrapCrossAlignment.center,
                children: [
                  SizedBox(
                    width: 175,
                    child: DropdownButtonFormField<String>(
                      initialValue: genreNames.any(
                        (g) => g.toLowerCase() == _genreFilter.toLowerCase(),
                      )
                          ? genreNames.firstWhere(
                              (g) =>
                                  g.toLowerCase() == _genreFilter.toLowerCase(),
                            )
                          : '__ALL__',
                      isExpanded: true,
                      decoration: const InputDecoration(labelText: 'Genre'),
                      items: [
                        const DropdownMenuItem(
                          value: '__ALL__',
                          child: Text('Alle Genres'),
                        ),
                        ...genreNames.map(
                          (g) => DropdownMenuItem(
                            value: g,
                            child: Text(g, overflow: TextOverflow.ellipsis),
                          ),
                        ),
                      ],
                      onChanged: (v) =>
                          setState(() => _genreFilter = v ?? '__ALL__'),
                    ),
                  ),
                      ChoiceChip(
                        visualDensity: VisualDensity.compact,
                        label: const Text('Alle Sänger'),
                        selected: _singerFilterId == '__ALL__',
                        onSelected: (_) =>
                            setState(() => _singerFilterId = '__ALL__'),
                      ),
                      ...singers.map((opt) {
                        final c = Color(opt.colorValue);
                        return ChoiceChip(
                          visualDensity: VisualDensity.compact,
                          label: Text(opt.name),
                          selected: _singerFilterId == opt.id,
                          selectedColor: c.withValues(alpha: 0.30),
                          onSelected: (_) =>
                              setState(() => _singerFilterId = opt.id),
                        );
                      }),
                      FilterChip(
                        visualDensity: VisualDensity.compact,
                        label: const Text('Nur aktive'),
                        selected: _onlyActive,
                        onSelected: (v) => setState(() => _onlyActive = v),
                      ),
                      FilterChip(
                        visualDensity: VisualDensity.compact,
                        label: const Text('Mit OSC'),
                        selected: _onlyWithOsc,
                        onSelected: (v) => setState(() => _onlyWithOsc = v),
                      ),
                      FilterChip(
                        visualDensity: VisualDensity.compact,
                        label: Text('Mit Dokument (${activeUser.displayName})'),
                        selected: _onlyWithMyDoc,
                        onSelected: (v) => setState(() => _onlyWithMyDoc = v),
                      ),
                    ],
                  ),
                ],
              ),
            ),
            const SizedBox(height: 10),

            // Song Cards List
            Expanded(
              child: filtered.isEmpty
                  ? Center(
                      child: Text(
                        'Keine Songs für diesen Filter gefunden.',
                        style: TextStyle(color: StageColors.textMuted),
                      ),
                    )
                  : ListView.separated(
                      controller: _scrollController,
                      itemCount: filtered.length,
                      separatorBuilder: (_, _) => const SizedBox(height: 6),
                      itemBuilder: (_, i) {
                        final s = filtered[i];
                        final isCurrent = s.id == widget.activeSongId;
                        final c = singerColorFor(s.primarySinger);
                        final guitar = s.customFields['Gitarre']?.trim() ?? '';
                        final guitarColor = guitarColorFor(guitar);
                        final keys = s.customFields['Keys']?.trim() ?? '';
                        final myDocs = repo
                            .documentsForSongAndUser(s, activeUser.id)
                            .length;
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

                        return InkWell(
                          key: isCurrent ? _activeSongKey : null,
                          onTap: () {
                            Navigator.pop(context);
                            widget.onOpenSong(s);
                          },
                          borderRadius: BorderRadius.circular(9),
                          child: Container(
                            padding: const EdgeInsets.symmetric(
                              horizontal: 10,
                              vertical: 8,
                            ),
                            decoration: BoxDecoration(
                              color: isCurrent
                                  ? StageColors.cyan.withValues(alpha: 0.14)
                                  : StageColors.bgMain,
                              borderRadius: BorderRadius.circular(9),
                              border: Border.all(
                                color: isCurrent
                                    ? StageColors.cyan
                                    : StageColors.border,
                                width: isCurrent ? 1.6 : 1.0,
                              ),
                            ),
                            child: Row(
                              children: [
                                Container(
                                  width: 5,
                                  height: 40,
                                  decoration: BoxDecoration(
                                    color: c ?? StageColors.border,
                                    borderRadius: BorderRadius.circular(3),
                                  ),
                                ),
                                const SizedBox(width: 10),
                                Expanded(
                                  child: Column(
                                    crossAxisAlignment:
                                        CrossAxisAlignment.start,
                                    children: [
                                      Row(
                                        children: [
                                          Expanded(
                                            child: Text(
                                              s.title,
                                              style: TextStyle(
                                                fontWeight: isCurrent
                                                    ? FontWeight.w800
                                                    : FontWeight.w700,
                                                fontSize: 13.5,
                                              ),
                                              overflow: TextOverflow.ellipsis,
                                            ),
                                          ),
                                          if (isCurrent)
                                            _badge('Aktiv', StageColors.cyan),
                                          if (!s.active)
                                            _badge(
                                              'Archiv',
                                              StageColors.textMuted,
                                            ),
                                          if (s.primarySinger.isNotEmpty)
                                            _badge(
                                              s.primarySinger,
                                              c ?? StageColors.textMuted,
                                            ),
                                          if (guitar.isNotEmpty &&
                                              guitarColor != null)
                                            _badge(guitar, guitarColor),
                                          ...s.tags
                                              .map((t) => t.trim())
                                              .where((t) => t.isNotEmpty)
                                              .take(2)
                                              .map(
                                                (g) => _badge(
                                                  g,
                                                  genreColorFor(g) ??
                                                      StageColors.textMuted,
                                                ),
                                              ),
                                          if (s.tags
                                                  .where(
                                                      (t) => t.trim().isNotEmpty)
                                                  .length >
                                              2)
                                            _badge(
                                              '+${s.tags.where((t) => t.trim().isNotEmpty).length - 2}',
                                              StageColors.textMuted,
                                            ),
                                          if (s.stagePlayerSongName.isNotEmpty)
                                            Padding(
                                              padding:
                                                  const EdgeInsets.only(left: 6),
                                              child: Icon(
                                                Icons.link,
                                                size: 15,
                                                color: StageColors.green,
                                              ),
                                            ),
                                        ],
                                      ),
                                      const SizedBox(height: 3),
                                      Text(
                                        [
                                          if (s.artist.isNotEmpty) s.artist,
                                          if (s.musicalKey.isNotEmpty)
                                            s.musicalKey,
                                          if (s.tempo.isNotEmpty)
                                            '${s.tempo} BPM',
                                          if (s.formattedDuration.isNotEmpty)
                                            s.formattedDuration,
                                          if (keys.isNotEmpty) 'Keys: $keys',
                                          'Docs: $myDocs/$allDocs',
                                          'MIDI: $midiCount',
                                        ].join(' • '),
                                        maxLines: 1,
                                        overflow: TextOverflow.ellipsis,
                                        style: TextStyle(
                                          fontSize: 11.5,
                                          color: StageColors.textMuted,
                                        ),
                                      ),
                                    ],
                                  ),
                                ),
                                const SizedBox(width: 6),
                                OutlinedButton.icon(
                                  onPressed: () async {
                                    await widget.onEditSong(s);
                                    if (mounted) setState(() {});
                                  },
                                  icon: const Icon(Icons.edit_outlined,
                                      size: 15),
                                  label: const Text('Bearbeiten'),
                                ),
                                const SizedBox(width: 4),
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
                          ),
                        );
                      },
                    ),
            ),
          ],
        );
  }

  Widget _badge(String text, Color color) {
    return Container(
      margin: const EdgeInsets.only(left: 6),
      padding: const EdgeInsets.symmetric(horizontal: 6, vertical: 1.5),
      decoration: BoxDecoration(
        color: color.withValues(alpha: 0.18),
        borderRadius: BorderRadius.circular(8),
        border: Border.all(color: color.withValues(alpha: 0.5), width: 0.7),
      ),
      child: Text(
        text,
        style: TextStyle(
          fontSize: 10.5,
          fontWeight: FontWeight.w700,
          color: color,
        ),
      ),
    );
  }
}
