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
    required this.onOpenSetlistCatalog,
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
  final VoidCallback onOpenSetlistCatalog;

  @override
  State<SetlistSidebar> createState() => _SetlistSidebarState();
}

class _SetlistSidebarState extends State<SetlistSidebar> {
  final TextEditingController _searchController = TextEditingController();
  final ScrollController _scrollController = ScrollController();
  final GlobalKey _activeRowKey = GlobalKey();
  String _query = '';
  String? _lastScrollSignature;

  @override
  void dispose() {
    _searchController.dispose();
    _scrollController.dispose();
    super.dispose();
  }

  void _scheduleScrollToActive({
    required String signature,
    required int? activeIndex,
    required double scale,
  }) {
    if (_lastScrollSignature == signature) return;
    _lastScrollSignature = signature;
    if (activeIndex == null || activeIndex < 0) return;

    WidgetsBinding.instance.addPostFrameCallback((_) {
      if (!mounted) return;
      final ctx = _activeRowKey.currentContext;
      if (ctx != null) {
        Scrollable.ensureVisible(
          ctx,
          alignment: 0.35,
          duration: Duration.zero,
        );
        return;
      }
      if (!_scrollController.hasClients) return;
      final estRowHeight = (54.0 * scale).clamp(40.0, 68.0);
      final target = (activeIndex * estRowHeight - 120.0).clamp(
        0.0,
        _scrollController.position.maxScrollExtent,
      );
      _scrollController.jumpTo(target);
      WidgetsBinding.instance.addPostFrameCallback((_) {
        if (!mounted) return;
        final ctx2 = _activeRowKey.currentContext;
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
    // 1/3 smaller than 63px -> crisp 42px stage height for both fields
    final fieldHeight = (42 * scale).clamp(34.0, 50.0);
    final fieldTextSize = (13.5 * scale).clamp(10.5, 16.0);
    final fieldRadius = BorderRadius.circular(StageColors.activeTheme.cardRadius);
    final scrollSig =
        '${widget.activeSetlistId}|${widget.selectedEntryId}|${widget.selectedSongId}|$q';

    return Container(
      width: widget.width,
      decoration: BoxDecoration(
        color: StageColors.bgSurface,
        border: Border(right: BorderSide(color: StageColors.border)),
      ),
      child: Column(
        children: [
          Padding(
            padding: EdgeInsets.fromLTRB(
              8 * scale,
              8 * scale,
              8 * scale,
              5 * scale,
            ),
            child: Container(
              height: fieldHeight,
              padding: EdgeInsets.symmetric(horizontal: 10 * scale),
              alignment: Alignment.center,
              decoration: BoxDecoration(
                color: StageColors.bgMain,
                borderRadius: fieldRadius,
                border: Border.all(color: StageColors.border),
              ),
              child: DropdownButtonHideUnderline(
                child: DropdownButton<String>(
                  value: isAllSongs
                      ? SetlistSidebar.allSongsId
                      : widget.activeSetlistId,
                  isExpanded: true,
                  dropdownColor: StageColors.bgElevated,
                  style: TextStyle(
                    fontSize: fieldTextSize,
                    fontWeight: FontWeight.w600,
                    color: StageColors.textPrimary,
                  ),
                  iconSize: (22 * scale).clamp(18.0, 26.0),
                  items: [
                    DropdownMenuItem(
                      value: SetlistSidebar.allSongsId,
                      child: Text(
                        'Alle Songs (${widget.allSongs.length})',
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
                    DropdownMenuItem(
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
            ),
          ),
          Padding(
            padding: EdgeInsets.fromLTRB(
              8 * scale,
              0,
              8 * scale,
              6 * scale,
            ),
            child: SizedBox(
              height: fieldHeight,
              child: TextField(
                controller: _searchController,
                onChanged: (v) => setState(() => _query = v),
                expands: true,
                maxLines: null,
                minLines: null,
                textAlignVertical: TextAlignVertical.center,
                style: TextStyle(
                  fontSize: fieldTextSize,
                ),
                decoration: InputDecoration(
                  isDense: true,
                  hintText: isCompact ? 'Suche...' : 'Suche Titel, Sänger...',
                  prefixIconConstraints: BoxConstraints(
                    minWidth: (38 * scale).clamp(30.0, 44.0),
                    maxHeight: fieldHeight,
                  ),
                  prefixIcon: Icon(
                    Icons.search,
                    size: (20 * scale).clamp(16.0, 24.0),
                  ),
                  contentPadding: EdgeInsets.symmetric(
                    horizontal: 8 * scale,
                    vertical: 0,
                  ),
                  suffixIconConstraints: BoxConstraints(
                    minWidth: (36 * scale).clamp(28.0, 42.0),
                    maxHeight: fieldHeight,
                  ),
                  suffixIcon: _query.isNotEmpty
                      ? IconButton(
                          padding: EdgeInsets.zero,
                          icon: Icon(
                            Icons.clear,
                            size: (18 * scale).clamp(14.0, 22.0),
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
          ),
          const Divider(height: 1),
          Expanded(
            child: isAllSongs
                ? _buildAllSongsList(q, scale, scrollSig)
                : _buildSetlistEntries(activeSetlist!, q, scale, scrollSig),
          ),
        ],
      ),
    );
  }

  Widget _buildAllSongsList(String q, double scale, String scrollSig) {
    final filtered = widget.allSongs.where((s) {
      if (!s.active || s.isDeleted) return false;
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

    final activeIdx =
        filtered.indexWhere((s) => s.id == widget.selectedSongId);
    _scheduleScrollToActive(
      signature: scrollSig,
      activeIndex: activeIdx >= 0 ? activeIdx : null,
      scale: scale,
    );

    return ListView.builder(
      controller: _scrollController,
      padding: EdgeInsets.symmetric(vertical: 4 * scale),
      itemCount: filtered.length,
      itemBuilder: (context, index) {
        final song = filtered[index];
        final isSelected = song.id == widget.selectedSongId;
        return _SongRow(
          key: isSelected ? _activeRowKey : null,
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

  Widget _buildSetlistEntries(
    Setlist setlist,
    String q,
    double scale,
    String scrollSig,
  ) {
    final isCompact = widget.width < 210;
    var songOrdinal = 0;
    int? activeWidgetIndex;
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
                color: StageColors.isLight
                    ? StageColors.amber.withValues(alpha: 0.14)
                    : const Color(0xFF281F0C),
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
                    color: StageColors.isLight
                        ? StageColors.amber
                        : const Color(0xFFFCD34D),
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
                        color: StageColors.isLight
                            ? StageColors.amber
                            : const Color(0xFFFCD34D),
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
                color: StageColors.setHeaderBg,
                borderRadius: BorderRadius.circular(7 * scale),
                border: Border.all(
                  color: StageColors.setHeaderBorder,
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
                                    color: StageColors.textPrimary,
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
                                    color: StageColors.setHeaderBadgeBg,
                                    borderRadius: BorderRadius.circular(10),
                                    border: Border.all(
                                      color: StageColors.setHeaderBorder,
                                      width: 0.8,
                                    ),
                                  ),
                                  child: Text(
                                    badgeText,
                                    style: TextStyle(
                                      fontSize:
                                          (10.0 * scale).clamp(8.0, 12.0),
                                      fontWeight: FontWeight.w700,
                                      color: StageColors.setHeaderBadgeFg,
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
      final isFirstSelected = isSelected && activeWidgetIndex == null;
      if (isFirstSelected) {
        activeWidgetIndex = widgets.length;
      }
      widgets.add(
        _SongRow(
          key: isFirstSelected ? _activeRowKey : null,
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

    _scheduleScrollToActive(
      signature: scrollSig,
      activeIndex: activeWidgetIndex,
      scale: scale,
    );

    return ListView.builder(
      controller: _scrollController,
      padding: EdgeInsets.only(bottom: 12 * scale),
      itemCount: widgets.length,
      itemBuilder: (_, i) => widgets[i],
    );
  }
}

class _SongRow extends StatelessWidget {
  const _SongRow({
    super.key,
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
    final genreText = song.genreSummary;
    final genreColor = genreColorFor(song.primaryGenre);
    final hasOsc = song.stagePlayerSongName.isNotEmpty;
    final showMetaText = scale >= 0.78;

    final showSingerBadge =
        visibleFields.contains('singer') && singer.isNotEmpty;
    final showGenreBadge =
        visibleFields.contains('genre') && genreText.isNotEmpty && scale >= 0.78;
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
            accent.withValues(alpha: StageColors.isLight ? 0.18 : 0.30),
            StageColors.selectedRowTint,
          )
        : (singerColor != null
            ? singerColor.withValues(alpha: StageColors.isLight ? 0.06 : 0.08)
            : Colors.transparent);

    final selectedBorderColor =
        StageColors.isLight ? accent : Colors.white;
    final selectedFgColor =
        StageColors.isLight ? StageColors.textPrimary : Colors.white;
    final selectedSubColor =
        StageColors.isLight ? StageColors.textMuted : const Color(0xFFE2E8F0);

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
            ? Border.all(color: selectedBorderColor, width: 1.8)
            : Border(
                left: BorderSide(
                  color:
                      singerColor?.withValues(alpha: 0.8) ?? Colors.transparent,
                  width: (4 * scale).clamp(2.5, 5.0),
                ),
                bottom: BorderSide(
                  color: StageColors.rowDivider,
                  width: 0.9,
                ),
              ),
        boxShadow: isSelected
            ? [
                BoxShadow(
                  color: accent.withValues(alpha: StageColors.isLight ? 0.20 : 0.35),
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
                    decoration: BoxDecoration(
                      color: StageColors.isLight ? accent : Colors.white,
                      shape: BoxShape.circle,
                    ),
                    child: Icon(
                      Icons.play_arrow_rounded,
                      size: (16 * scale).clamp(11.0, 20.0),
                      color: StageColors.isLight
                          ? Colors.white
                          : const Color(0xFF0B1220),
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
                                      ? selectedFgColor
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
                                      alpha: isSelected ? 0.30 : 0.20,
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
                                      color: isSelected && !StageColors.isLight
                                          ? Colors.white
                                          : (singerColor ??
                                              StageColors.textPrimary),
                                    ),
                                  ),
                                ),
                              ),
                              if (showMetaText && metaParts.isNotEmpty ||
                                  showGenreBadge ||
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
                                        ? selectedSubColor
                                        : StageColors.textMuted,
                                  ),
                                ),
                              )
                            else if (showGenreBadge || showGuitarBadge)
                              const Spacer(),
                            if (showGenreBadge && genreColor != null) ...[
                              SizedBox(width: 4 * scale),
                              Flexible(
                                flex: 0,
                                child: Container(
                                  constraints: BoxConstraints(
                                    maxWidth: (86 * scale).clamp(48.0, 108.0),
                                  ),
                                  padding: EdgeInsets.symmetric(
                                    horizontal: 4.5 * scale,
                                    vertical: 1,
                                  ),
                                  decoration: BoxDecoration(
                                    color: genreColor.withValues(
                                      alpha: isSelected ? 0.30 : 0.18,
                                    ),
                                    borderRadius: BorderRadius.circular(6),
                                    border: Border.all(
                                      color: genreColor.withValues(alpha: 0.75),
                                      width: 0.7,
                                    ),
                                  ),
                                  child: Text(
                                    genreText,
                                    maxLines: 1,
                                    overflow: TextOverflow.ellipsis,
                                    style: TextStyle(
                                      fontSize: (9.2 * scale).clamp(7.5, 11.0),
                                      fontWeight: FontWeight.w700,
                                      height: 1.05,
                                      color: isSelected && !StageColors.isLight
                                          ? Colors.white
                                          : genreColor,
                                    ),
                                  ),
                                ),
                              ),
                            ],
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
                                      alpha: isSelected ? 0.30 : 0.20,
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
                                      color: isSelected && !StageColors.isLight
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
