import 'package:flutter/material.dart';

import '../../models/stagebook_models.dart';
import '../../utils/setlist_timing.dart';
import '../theme/stage_theme.dart';

/// Continuously resizable setlist sidebar where fonts, badges, icons, and spacing
/// scale proportionally with [width] (safe down to 155 pt without overflow).
class SetlistSidebar extends StatefulWidget {
  const SetlistSidebar({
    super.key,
    required this.width,
    required this.setlists,
    required this.activeSetlistId,
    required this.allSongs,
    required this.songsById,
    required this.selectedSongId,
    required this.selectedEntryId,
    required this.activeUserName,
    required this.visibleFields,
    required this.defaultSongDurationSec,
    required this.onSelectSetlist,
    required this.onSelectSong,
    required this.onCreateSetlist,
    required this.onEditActiveSetlist,
    required this.onOpenSetlistCatalog,
    required this.onCreateSong,
  });

  static const String allSongsId = '__ALL_SONGS__';
  static const String _manageFavoritesId = '__MANAGE_FAVORITES__';

  final double width;
  final List<Setlist> setlists;
  final String activeSetlistId;
  final List<Song> allSongs;
  final Map<String, Song> songsById;
  final String? selectedSongId;
  final String? selectedEntryId;
  final String activeUserName;
  final List<String> visibleFields;
  final int defaultSongDurationSec;
  final ValueChanged<String> onSelectSetlist;
  final void Function(Song song, String entryId) onSelectSong;
  final VoidCallback onCreateSetlist;
  final VoidCallback onEditActiveSetlist;
  final VoidCallback onOpenSetlistCatalog;
  final VoidCallback onCreateSong;

  @override
  State<SetlistSidebar> createState() => _SetlistSidebarState();
}

class _SetlistSidebarState extends State<SetlistSidebar> {
  final TextEditingController _searchController = TextEditingController();
  String _query = '';
  bool _showLegend = false;

  @override
  void dispose() {
    _searchController.dispose();
    super.dispose();
  }

  int _countSongsUntilNextBreak(List<SetlistEntry> entries, int startAfter) {
    var count = 0;
    for (var i = startAfter + 1; i < entries.length; i++) {
      final e = entries[i];
      if (e.entryType == SetlistEntryType.setBreak ||
          e.entryType == SetlistEntryType.pause) {
        break;
      }
      if (e.entryType == SetlistEntryType.song) {
        final song = widget.songsById[e.songId];
        if (song != null && !song.isDeleted) count++;
      }
    }
    return count;
  }

  @override
  Widget build(BuildContext context) {
    final scale = (widget.width / 270.0).clamp(0.68, 1.25);
    final isCompact = widget.width < 225;

    final isAllSongs = widget.activeSetlistId == SetlistSidebar.allSongsId ||
        widget.setlists.every((s) => s.id != widget.activeSetlistId);

    final activeSetlist = isAllSongs
        ? null
        : widget.setlists.firstWhere((s) => s.id == widget.activeSetlistId);

    // Quick-select shows ONLY favorite setlists (plus active setlist if opened from catalog).
    final favoriteSetlists = widget.setlists.where((s) => s.isFavorite).toList();
    final dropdownSetlists = <Setlist>[
      ...favoriteSetlists,
      if (activeSetlist != null && !activeSetlist.isFavorite) activeSetlist,
    ];

    final q = _query.trim().toLowerCase();

    return Container(
      width: widget.width,
      decoration: const BoxDecoration(
        color: StageColors.bgSurface,
        border: Border(right: BorderSide(color: StageColors.border)),
      ),
      child: Column(
        children: [
          Padding(
            padding: EdgeInsets.fromLTRB(
              8 * scale,
              8 * scale,
              6 * scale,
              5 * scale,
            ),
            child: Row(
              children: [
                Expanded(
                  child: DropdownButtonFormField<String>(
                    initialValue: isAllSongs
                        ? SetlistSidebar.allSongsId
                        : widget.activeSetlistId,
                    isExpanded: true,
                    dropdownColor: StageColors.bgElevated,
                    style: TextStyle(
                      fontSize: (13 * scale).clamp(10.5, 16.0),
                      color: StageColors.textPrimary,
                    ),
                    decoration: InputDecoration(
                      contentPadding: EdgeInsets.symmetric(
                        horizontal: 8 * scale,
                        vertical: 6 * scale,
                      ),
                    ),
                    items: [
                      DropdownMenuItem(
                        value: SetlistSidebar.allSongsId,
                        child: Text(
                          'Alle (${widget.allSongs.length})',
                          overflow: TextOverflow.ellipsis,
                        ),
                      ),
                      ...dropdownSetlists.map(
                        (s) => DropdownMenuItem(
                          value: s.id,
                          child: Text(
                            '${s.isFavorite ? '★ ' : ''}${s.name} (${s.songCount})',
                            overflow: TextOverflow.ellipsis,
                          ),
                        ),
                      ),
                      const DropdownMenuItem(
                        value: SetlistSidebar._manageFavoritesId,
                        child: Text(
                          '☆ Favoriten verwalten...',
                          overflow: TextOverflow.ellipsis,
                          style: TextStyle(color: StageColors.amber),
                        ),
                      ),
                    ],
                    onChanged: (val) {
                      if (val == null) return;
                      if (val == SetlistSidebar._manageFavoritesId) {
                        widget.onOpenSetlistCatalog();
                      } else {
                        widget.onSelectSetlist(val);
                      }
                    },
                  ),
                ),
                if (isCompact)
                  PopupMenuButton<String>(
                    tooltip: 'Setlist-Aktionen',
                    color: StageColors.bgElevated,
                    padding: EdgeInsets.zero,
                    iconSize: (20 * scale).clamp(16.0, 22.0),
                    icon: const Icon(Icons.more_horiz),
                    onSelected: (v) {
                      switch (v) {
                        case 'new_sl':
                          widget.onCreateSetlist();
                        case 'edit_sl':
                          widget.onEditActiveSetlist();
                        case 'legend':
                          setState(() => _showLegend = !_showLegend);
                        case 'new_song':
                          widget.onCreateSong();
                      }
                    },
                    itemBuilder: (_) => [
                      const PopupMenuItem(
                        value: 'new_sl',
                        child: Text('Neue Setlist'),
                      ),
                      if (!isAllSongs)
                        const PopupMenuItem(
                          value: 'edit_sl',
                          child: Text('Setlist bearbeiten'),
                        ),
                      PopupMenuItem(
                        value: 'legend',
                        child: Text(
                          _showLegend
                              ? 'Farblegende ausblenden'
                              : 'Farblegende zeigen',
                        ),
                      ),
                      const PopupMenuItem(
                        value: 'new_song',
                        child: Text('Neuer Song'),
                      ),
                    ],
                  )
                else ...[
                  SizedBox(width: 2 * scale),
                  IconButton(
                    tooltip: 'Neue Setlist',
                    visualDensity: VisualDensity.compact,
                    iconSize: (19 * scale).clamp(15.0, 22.0),
                    icon: const Icon(Icons.playlist_add),
                    onPressed: widget.onCreateSetlist,
                  ),
                  if (!isAllSongs)
                    IconButton(
                      tooltip: 'Setlist & Setnamen bearbeiten',
                      visualDensity: VisualDensity.compact,
                      iconSize: (17 * scale).clamp(14.0, 20.0),
                      icon: const Icon(Icons.edit_outlined),
                      onPressed: widget.onEditActiveSetlist,
                    ),
                ],
              ],
            ),
          ),
          Padding(
            padding: EdgeInsets.fromLTRB(
              8 * scale,
              0,
              6 * scale,
              6 * scale,
            ),
            child: Row(
              children: [
                Expanded(
                  child: TextField(
                    controller: _searchController,
                    onChanged: (v) => setState(() => _query = v),
                    style: TextStyle(
                      fontSize: (12.5 * scale).clamp(10.0, 15.0),
                    ),
                    decoration: InputDecoration(
                      hintText: isCompact ? 'Suche...' : 'Suche Titel, Sänger...',
                      prefixIcon: Icon(
                        Icons.search,
                        size: (17 * scale).clamp(14.0, 20.0),
                      ),
                      contentPadding: EdgeInsets.symmetric(
                        horizontal: 8 * scale,
                        vertical: 6 * scale,
                      ),
                      suffixIcon: _query.isNotEmpty
                          ? IconButton(
                              icon: Icon(
                                Icons.clear,
                                size: (15 * scale).clamp(12.0, 18.0),
                              ),
                              onPressed: () {
                                _searchController.clear();
                                setState(() => _query = '');
                              },
                            )
                          : null,
                    ),
                  ),
                ),
                if (!isCompact) ...[
                  IconButton(
                    tooltip: 'Sänger-Farblegende',
                    visualDensity: VisualDensity.compact,
                    iconSize: (18 * scale).clamp(14.0, 22.0),
                    icon: Icon(
                      Icons.palette_outlined,
                      color:
                          _showLegend ? StageColors.cyan : StageColors.textMuted,
                    ),
                    onPressed: () => setState(() => _showLegend = !_showLegend),
                  ),
                  IconButton(
                    tooltip: 'Neuer Song',
                    visualDensity: VisualDensity.compact,
                    iconSize: (19 * scale).clamp(15.0, 22.0),
                    icon: const Icon(Icons.add_circle_outline),
                    onPressed: widget.onCreateSong,
                  ),
                ],
              ],
            ),
          ),
          if (_showLegend)
            Container(
              width: double.infinity,
              padding: EdgeInsets.fromLTRB(
                8 * scale,
                2,
                8 * scale,
                6 * scale,
              ),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  Wrap(
                    spacing: 4 * scale,
                    runSpacing: 4 * scale,
                    children: kSingerColorLegend.map((entry) {
                      return Container(
                        padding: EdgeInsets.symmetric(
                          horizontal: 5 * scale,
                          vertical: 2,
                        ),
                        decoration: BoxDecoration(
                          color: entry.color.withValues(alpha: 0.16),
                          borderRadius: BorderRadius.circular(10),
                          border: Border.all(
                            color: entry.color.withValues(alpha: 0.6),
                            width: 0.8,
                          ),
                        ),
                        child: Row(
                          mainAxisSize: MainAxisSize.min,
                          children: [
                            Container(
                              width: (7 * scale).clamp(5.0, 9.0),
                              height: (7 * scale).clamp(5.0, 9.0),
                              decoration: BoxDecoration(
                                color: entry.color,
                                shape: BoxShape.circle,
                              ),
                            ),
                            SizedBox(width: 4 * scale),
                            Text(
                              entry.label,
                              style: TextStyle(
                                fontSize: (10 * scale).clamp(8.5, 12.0),
                                fontWeight: FontWeight.w600,
                                color: entry.color,
                              ),
                            ),
                          ],
                        ),
                      );
                    }).toList(),
                  ),
                  if (widget.visibleFields.contains('guitar')) ...[
                    SizedBox(height: 4 * scale),
                    Wrap(
                      spacing: 4 * scale,
                      runSpacing: 4 * scale,
                      crossAxisAlignment: WrapCrossAlignment.center,
                      children: [
                        Text(
                          'Gitarren:',
                          style: TextStyle(
                            fontSize: (9.5 * scale).clamp(8.0, 11.5),
                            fontWeight: FontWeight.w600,
                            color: StageColors.textMuted,
                          ),
                        ),
                        ...kGuitarColorLegend.map((entry) {
                          return Container(
                            padding: EdgeInsets.symmetric(
                              horizontal: 5 * scale,
                              vertical: 1.5,
                            ),
                            decoration: BoxDecoration(
                              color: entry.color.withValues(alpha: 0.16),
                              borderRadius: BorderRadius.circular(8),
                              border: Border.all(
                                color: entry.color.withValues(alpha: 0.65),
                                width: 0.8,
                              ),
                            ),
                            child: Text(
                              entry.label,
                              style: TextStyle(
                                fontSize: (9.5 * scale).clamp(8.0, 11.5),
                                fontWeight: FontWeight.w700,
                                color: entry.color,
                              ),
                            ),
                          );
                        }),
                      ],
                    ),
                  ],
                ],
              ),
            ),
          const Divider(height: 1),
          Expanded(
            child: isAllSongs
                ? _buildAllSongsList(q, scale)
                : _buildSetlistEntries(activeSetlist!, q, scale),
          ),
        ],
      ),
    );
  }

  Widget _buildAllSongsList(String q, double scale) {
    final filtered = widget.allSongs.where((s) {
      if (q.isEmpty) return true;
      return s.title.toLowerCase().contains(q) ||
          s.artist.toLowerCase().contains(q) ||
          s.tags.any((t) => t.toLowerCase().contains(q)) ||
          s.customFields.values.any((v) => v.toLowerCase().contains(q));
    }).toList();

    if (filtered.isEmpty) {
      return Center(
        child: Padding(
          padding: EdgeInsets.all(14 * scale),
          child: Text(
            'Keine Songs gefunden.',
            textAlign: TextAlign.center,
            style: TextStyle(
              color: StageColors.textMuted,
              fontSize: (13 * scale).clamp(10.0, 15.0),
            ),
          ),
        ),
      );
    }

    return ListView.builder(
      padding: EdgeInsets.symmetric(vertical: 4 * scale),
      itemCount: filtered.length,
      itemBuilder: (context, index) {
        final song = filtered[index];
        final isSelected = song.id == widget.selectedSongId;
        return _SongRow(
          ordinal: index + 1,
          song: song,
          isSelected: isSelected,
          scale: scale,
          visibleFields: widget.visibleFields,
          onTap: () => widget.onSelectSong(song, 'all_${song.id}'),
        );
      },
    );
  }

  Widget _buildSetlistEntries(Setlist setlist, String q, double scale) {
    final isCompact = widget.width < 210;
    var songOrdinal = 0;
    final widgets = <Widget>[];
    for (var i = 0; i < setlist.entries.length; i++) {
      final entry = setlist.entries[i];
      if (entry.entryType == SetlistEntryType.setBreak ||
          entry.entryType == SetlistEntryType.pause) {
        if (entry.entryType == SetlistEntryType.setBreak) {
          songOrdinal = 0; // Restart numbering for each set
        }
        if (q.isNotEmpty) continue;
        final isPause = entry.entryType == SetlistEntryType.pause;
        final setSongCount =
            isPause ? 0 : _countSongsUntilNextBreak(setlist.entries, i);
        final setDurationSec = isPause
            ? 0
            : calculateSetDurationSec(
                entries: setlist.entries,
                setHeaderIndex: i,
                songsById: widget.songsById,
                defaultSongDurationSec: widget.defaultSongDurationSec,
              );
        final durationText = formatDurationClock(setDurationSec);
        final badgeText =
            isCompact ? durationText : '$setSongCount • $durationText';

        if (isPause) {
          widgets.add(
            Container(
              width: double.infinity,
              margin: EdgeInsets.fromLTRB(
                6 * scale,
                12 * scale,
                6 * scale,
                6 * scale,
              ),
              padding: EdgeInsets.symmetric(
                horizontal: 9 * scale,
                vertical: 5 * scale,
              ),
              decoration: BoxDecoration(
                color: const Color(0xFF281F0C),
                borderRadius: BorderRadius.circular(16 * scale),
                border: Border.all(
                  color: StageColors.amber.withValues(alpha: 0.45),
                  width: 1,
                ),
              ),
              child: Row(
                mainAxisAlignment: MainAxisAlignment.center,
                children: [
                  Icon(
                    Icons.coffee_outlined,
                    size: (13.5 * scale).clamp(10.0, 17.0),
                    color: const Color(0xFFFCD34D),
                  ),
                  SizedBox(width: 6 * scale),
                  Flexible(
                    child: Text(
                      entry.label.toUpperCase(),
                      maxLines: 1,
                      overflow: TextOverflow.ellipsis,
                      style: TextStyle(
                        fontSize: (10.5 * scale).clamp(8.5, 13.0),
                        fontWeight: FontWeight.w800,
                        letterSpacing: 1.0 * scale,
                        color: const Color(0xFFFCD34D),
                      ),
                    ),
                  ),
                ],
              ),
            ),
          );
        } else {
          widgets.add(
            Container(
              width: double.infinity,
              margin: EdgeInsets.fromLTRB(
                5 * scale,
                (i == 0 ? 6 : 14) * scale,
                5 * scale,
                5 * scale,
              ),
              decoration: BoxDecoration(
                color: const Color(0xFF1C2536),
                borderRadius: BorderRadius.circular(7 * scale),
                border: Border.all(
                  color: const Color(0xFF334155),
                  width: 1,
                ),
              ),
              child: ClipRRect(
                borderRadius: BorderRadius.circular(6 * scale),
                child: IntrinsicHeight(
                  child: Row(
                    crossAxisAlignment: CrossAxisAlignment.stretch,
                    children: [
                      Container(
                        width: 3,
                        color: StageColors.cyan,
                      ),
                      Expanded(
                        child: Padding(
                          padding: EdgeInsets.symmetric(
                            horizontal: 8 * scale,
                            vertical: 6 * scale,
                          ),
                          child: Row(
                            children: [
                              Expanded(
                                child: Text(
                                  entry.label.toUpperCase(),
                                  maxLines: 1,
                                  overflow: TextOverflow.ellipsis,
                                  style: TextStyle(
                                    fontSize: (11.5 * scale).clamp(9.0, 14.0),
                                    fontWeight: FontWeight.w800,
                                    letterSpacing: 0.9 * scale,
                                    color: const Color(0xFFE2E8F0),
                                  ),
                                ),
                              ),
                              if (setSongCount > 0) ...[
                                SizedBox(width: 5 * scale),
                                Container(
                                  padding: EdgeInsets.symmetric(
                                    horizontal: 6 * scale,
                                    vertical: 1.5 * scale,
                                  ),
                                  decoration: BoxDecoration(
                                    color: const Color(0xFF0F172A),
                                    borderRadius: BorderRadius.circular(10),
                                    border: Border.all(
                                      color: const Color(0xFF475569),
                                      width: 0.8,
                                    ),
                                  ),
                                  child: Text(
                                    badgeText,
                                    style: TextStyle(
                                      fontSize:
                                          (10.0 * scale).clamp(8.0, 12.0),
                                      fontWeight: FontWeight.w700,
                                      color: const Color(0xFF93C5FD),
                                      fontFeatures: const [
                                        FontFeature.tabularFigures(),
                                      ],
                                    ),
                                  ),
                                ),
                              ],
                            ],
                          ),
                        ),
                      ),
                    ],
                  ),
                ),
              ),
            ),
          );
        }
        continue;
      }

      final song = widget.songsById[entry.songId];
      if (song == null || song.isDeleted) continue;
      songOrdinal++;
      if (q.isNotEmpty) {
        final matches = song.title.toLowerCase().contains(q) ||
            song.artist.toLowerCase().contains(q) ||
            song.primarySinger.toLowerCase().contains(q) ||
            song.tags.any((t) => t.toLowerCase().contains(q));
        if (!matches) continue;
      }

      final isSelected = (widget.selectedEntryId != null &&
              widget.selectedEntryId == entry.id) ||
          (widget.selectedEntryId == null && song.id == widget.selectedSongId);
      final ordinalCopy = songOrdinal;
      widgets.add(
        _SongRow(
          ordinal: ordinalCopy,
          song: song,
          isSelected: isSelected,
          scale: scale,
          visibleFields: widget.visibleFields,
          onTap: () => widget.onSelectSong(song, entry.id),
        ),
      );
    }

    if (widgets.isEmpty) {
      return Center(
        child: Text(
          'Setlist ist leer.',
          style: TextStyle(
            color: StageColors.textMuted,
            fontSize: (13 * scale).clamp(10.0, 15.0),
          ),
        ),
      );
    }

    return ListView(
      padding: EdgeInsets.only(bottom: 12 * scale),
      children: widgets,
    );
  }
}

class _SongRow extends StatelessWidget {
  const _SongRow({
    required this.ordinal,
    required this.song,
    required this.isSelected,
    required this.scale,
    required this.visibleFields,
    required this.onTap,
  });

  final int ordinal;
  final Song song;
  final bool isSelected;
  final double scale;
  final List<String> visibleFields;
  final VoidCallback onTap;

  @override
  Widget build(BuildContext context) {
    final singer = song.primarySinger;
    final singer2 = song.secondarySinger;
    final singerColor = singerColorFor(singer);
    final accent = singerColor ?? StageColors.cyan;
    final guitar = song.customFields['Gitarre']?.trim() ?? '';
    final guitarColor = guitarColorFor(guitar);
    final keys = song.customFields['Keys']?.trim() ?? '';
    final hasOsc = song.stagePlayerSongName.isNotEmpty;
    final showMetaText = scale >= 0.78;

    final showSingerBadge =
        visibleFields.contains('singer') && singer.isNotEmpty;
    final showGuitarBadge =
        visibleFields.contains('guitar') && guitar.isNotEmpty && scale >= 0.80;

    final metaParts = <String>[];
    if (visibleFields.contains('key') && song.musicalKey.isNotEmpty) {
      metaParts.add(song.musicalKey);
    }
    if (visibleFields.contains('tempo') && song.tempo.isNotEmpty) {
      metaParts.add(song.tempo);
    }
    if (visibleFields.contains('duration') &&
        song.formattedDuration.isNotEmpty) {
      metaParts.add(song.formattedDuration);
    }
    if (visibleFields.contains('keys') && keys.isNotEmpty && scale >= 0.85) {
      metaParts.add(keys);
    }

    final bgColor = isSelected
        ? Color.alphaBlend(
            accent.withValues(alpha: 0.30),
            const Color(0xFF1D3557),
          )
        : (singerColor != null
            ? singerColor.withValues(alpha: 0.08)
            : Colors.transparent);

    final line1Height = (20 * scale).clamp(15.0, 25.0);
    final line2Height = (18 * scale).clamp(13.0, 22.0);

    return Container(
      margin: isSelected
          ? EdgeInsets.symmetric(horizontal: 4 * scale, vertical: 2.5 * scale)
          : EdgeInsets.only(left: 5 * scale, right: 5 * scale, bottom: 1),
      decoration: BoxDecoration(
        color: bgColor,
        borderRadius: isSelected ? BorderRadius.circular(7 * scale) : null,
        border: isSelected
            ? Border.all(color: Colors.white, width: 1.8)
            : Border(
                left: BorderSide(
                  color:
                      singerColor?.withValues(alpha: 0.8) ?? Colors.transparent,
                  width: (4 * scale).clamp(2.5, 5.0),
                ),
                bottom: const BorderSide(
                  color: Color(0x45E2E8F0),
                  width: 0.9,
                ),
              ),
        boxShadow: isSelected
            ? [
                BoxShadow(
                  color: accent.withValues(alpha: 0.35),
                  blurRadius: 6,
                  spreadRadius: 0.5,
                ),
              ]
            : null,
      ),
      child: Material(
        color: Colors.transparent,
        child: InkWell(
          borderRadius: BorderRadius.circular(isSelected ? 6 * scale : 3),
          onTap: onTap,
          child: Padding(
            padding: EdgeInsets.symmetric(
              horizontal: 7 * scale,
              vertical: 6 * scale,
            ),
            child: Row(
              crossAxisAlignment: CrossAxisAlignment.center,
              children: [
                if (isSelected)
                  Container(
                    width: (22 * scale).clamp(15.0, 26.0),
                    height: (22 * scale).clamp(15.0, 26.0),
                    margin: EdgeInsets.only(right: 5 * scale),
                    decoration: const BoxDecoration(
                      color: Colors.white,
                      shape: BoxShape.circle,
                    ),
                    child: Icon(
                      Icons.play_arrow_rounded,
                      size: (16 * scale).clamp(11.0, 20.0),
                      color: const Color(0xFF0B1220),
                    ),
                  )
                else
                  SizedBox(
                    width: (25 * scale).clamp(17.0, 32.0),
                    child: Text(
                      '$ordinal.',
                      style: TextStyle(
                        fontSize: (11.5 * scale).clamp(8.5, 14.0),
                        fontWeight: FontWeight.w700,
                        color: singerColor ?? StageColors.textMuted,
                      ),
                    ),
                  ),
                Expanded(
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    mainAxisSize: MainAxisSize.min,
                    children: [
                      // Line 1: fixed height for exact uniform row height
                      SizedBox(
                        height: line1Height,
                        child: Row(
                          children: [
                            Expanded(
                              child: Text(
                                song.title,
                                maxLines: 1,
                                overflow: TextOverflow.ellipsis,
                                style: TextStyle(
                                  fontSize: ((isSelected ? 14.2 : 13.5) * scale)
                                      .clamp(9.5, 18.0),
                                  fontWeight: isSelected
                                      ? FontWeight.w900
                                      : FontWeight.w600,
                                  color: isSelected
                                      ? Colors.white
                                      : StageColors.textPrimary,
                                ),
                              ),
                            ),
                            if (hasOsc && !isSelected && scale >= 0.78)
                              Padding(
                                padding: EdgeInsets.only(left: 3 * scale),
                                child: Icon(
                                  Icons.link,
                                  size: (13 * scale).clamp(9.0, 16.0),
                                  color: StageColors.green,
                                ),
                              ),
                          ],
                        ),
                      ),
                      SizedBox(height: 2 * scale),
                      // Line 2: ALWAYS rendered with fixed height so rows without singer match rows with singer
                      SizedBox(
                        height: line2Height,
                        child: Row(
                          crossAxisAlignment: CrossAxisAlignment.center,
                          children: [
                            if (showSingerBadge) ...[
                              Flexible(
                                flex: showMetaText ? 0 : 1,
                                child: Container(
                                  padding: EdgeInsets.symmetric(
                                    horizontal: 5 * scale,
                                    vertical: 1,
                                  ),
                                  decoration: BoxDecoration(
                                    color:
                                        (singerColor ?? StageColors.textMuted)
                                            .withValues(
                                      alpha: isSelected ? 0.35 : 0.22,
                                    ),
                                    borderRadius: BorderRadius.circular(8),
                                    border: Border.all(
                                      color:
                                          (singerColor ?? StageColors.textMuted)
                                              .withValues(alpha: 0.75),
                                      width: 0.7,
                                    ),
                                  ),
                                  child: Text(
                                    singer2.isNotEmpty && scale >= 0.88
                                        ? '$singer + $singer2'
                                        : singer,
                                    maxLines: 1,
                                    overflow: TextOverflow.ellipsis,
                                    style: TextStyle(
                                      fontSize: (9.5 * scale).clamp(7.5, 11.5),
                                      fontWeight: FontWeight.w700,
                                      height: 1.05,
                                      color: isSelected
                                          ? Colors.white
                                          : (singerColor ??
                                              StageColors.textPrimary),
                                    ),
                                  ),
                                ),
                              ),
                              if (showMetaText && metaParts.isNotEmpty ||
                                  showGuitarBadge)
                                SizedBox(width: 4 * scale),
                            ],
                            if (showMetaText && metaParts.isNotEmpty)
                              Expanded(
                                child: Text(
                                  metaParts.join(' • '),
                                  maxLines: 1,
                                  overflow: TextOverflow.ellipsis,
                                  style: TextStyle(
                                    fontSize: (10.5 * scale).clamp(8.0, 12.5),
                                    color: isSelected
                                        ? const Color(0xFFE2E8F0)
                                        : StageColors.textMuted,
                                  ),
                                ),
                              )
                            else if (showGuitarBadge)
                              const Spacer(),
                            if (showGuitarBadge && guitarColor != null) ...[
                              SizedBox(width: 4 * scale),
                              Flexible(
                                flex: 0,
                                child: Container(
                                  constraints: BoxConstraints(
                                    maxWidth: (64 * scale).clamp(40.0, 78.0),
                                  ),
                                  padding: EdgeInsets.symmetric(
                                    horizontal: 4.5 * scale,
                                    vertical: 1,
                                  ),
                                  decoration: BoxDecoration(
                                    color: guitarColor.withValues(
                                      alpha: isSelected ? 0.35 : 0.20,
                                    ),
                                    borderRadius: BorderRadius.circular(6),
                                    border: Border.all(
                                      color: guitarColor.withValues(alpha: 0.75),
                                      width: 0.7,
                                    ),
                                  ),
                                  child: Text(
                                    guitar,
                                    maxLines: 1,
                                    overflow: TextOverflow.ellipsis,
                                    style: TextStyle(
                                      fontSize: (9.2 * scale).clamp(7.5, 11.0),
                                      fontWeight: FontWeight.w700,
                                      height: 1.05,
                                      color: isSelected
                                          ? Colors.white
                                          : guitarColor,
                                    ),
                                  ),
                                ),
                              ),
                            ],
                          ],
                        ),
                      ),
                    ],
                  ),
                ),
              ],
            ),
          ),
        ),
      ),
    );
  }
}
