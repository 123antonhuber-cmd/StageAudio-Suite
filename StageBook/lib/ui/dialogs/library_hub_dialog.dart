import 'package:flutter/material.dart';

import '../../data/stagebook_repository.dart';
import '../../models/stagebook_models.dart';
import '../../services/midi_input_service.dart';
import '../../services/midi_output_service.dart';
import '../theme/stage_theme.dart';
import 'document_catalog_dialog.dart';
import 'midi_osc_catalog_dialog.dart';
import 'setlist_catalog_dialog.dart';
import 'song_catalog_dialog.dart';

/// Unified 4-tab Library Hub combining Songs, Setlists, Documents, and MIDI/OSC
/// catalogs into one clean pillar of the StageBook Edit/Setup workflow.
class LibraryHubDialog extends StatefulWidget {
  const LibraryHubDialog({
    super.key,
    required this.repository,
    required this.activeSetlistId,
    this.activeSongId,
    required this.onOpenSong,
    required this.onCreateSong,
    required this.onEditSong,
    required this.onSelectSetlist,
    required this.onCreateSetlist,
    required this.onEditSetlist,
    this.midiOutputService,
    this.midiInputService,
    this.defaultSongDurationSec = kDefaultSongDurationSec,
    this.initialTab = 0,
  });

  final StageBookRepository repository;
  final String activeSetlistId;
  final String? activeSongId;
  final ValueChanged<Song> onOpenSong;
  final Future<void> Function() onCreateSong;
  final Future<void> Function(Song) onEditSong;
  final ValueChanged<Setlist> onSelectSetlist;
  final Future<void> Function() onCreateSetlist;
  final Future<void> Function(Setlist) onEditSetlist;
  final MidiOutputService? midiOutputService;
  final MidiInputService? midiInputService;
  final int defaultSongDurationSec;
  final int initialTab;

  @override
  State<LibraryHubDialog> createState() => _LibraryHubDialogState();
}

class _LibraryHubDialogState extends State<LibraryHubDialog>
    with SingleTickerProviderStateMixin {
  late final TabController _tabController;

  @override
  void initState() {
    super.initState();
    _tabController = TabController(
      length: 4,
      initialIndex: widget.initialTab.clamp(0, 3),
      vsync: this,
    );
  }

  @override
  void dispose() {
    _tabController.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final size = MediaQuery.sizeOf(context);
    final isPhone = size.width < 650;
    final dialogW = isPhone ? size.width : (size.width * 0.94).clamp(360.0, 1180.0);
    final dialogH = isPhone ? size.height * 0.90 : (size.height * 0.86).clamp(460.0, 760.0);

    final body = Column(
      children: [
        Padding(
          padding: EdgeInsets.fromLTRB(isPhone ? 10 : 18, 12, isPhone ? 6 : 12, 0),
          child: Row(
            children: [
              Container(
                padding: const EdgeInsets.all(6),
                decoration: BoxDecoration(
                  color: StageColors.cyan.withValues(alpha: 0.16),
                  borderRadius: BorderRadius.circular(8),
                ),
                child: Icon(
                  Icons.library_books_outlined,
                  color: StageColors.cyan,
                  size: 20,
                ),
              ),
              const SizedBox(width: 10),
              const Expanded(
                child: Text(
                  'Bibliothek',
                  style: TextStyle(fontSize: 18, fontWeight: FontWeight.w800),
                  overflow: TextOverflow.ellipsis,
                ),
              ),
              IconButton(
                tooltip: 'Schließen',
                icon: const Icon(Icons.close),
                onPressed: () => Navigator.pop(context),
              ),
            ],
          ),
        ),
        TabBar(
          controller: _tabController,
          isScrollable: isPhone,
          tabAlignment: isPhone ? TabAlignment.start : TabAlignment.fill,
          tabs: const [
            Tab(icon: Icon(Icons.library_music, size: 17), text: 'Songs'),
            Tab(icon: Icon(Icons.queue_music, size: 17), text: 'Setlists'),
            Tab(
              icon: Icon(Icons.description_outlined, size: 17),
              text: 'Dokumente',
            ),
            Tab(icon: Icon(Icons.piano, size: 17), text: 'MIDI / OSC'),
          ],
        ),
        const Divider(height: 1),
        Expanded(
          child: Padding(
            padding: EdgeInsets.all(isPhone ? 10 : 14),
            child: TabBarView(
              controller: _tabController,
              children: [
                SongCatalogBody(
                  repository: widget.repository,
                  activeSongId: widget.activeSongId,
                  onOpenSong: widget.onOpenSong,
                  onCreateSong: widget.onCreateSong,
                  onEditSong: widget.onEditSong,
                ),
                SetlistCatalogBody(
                  repository: widget.repository,
                  activeSetlistId: widget.activeSetlistId,
                  defaultSongDurationSec: widget.defaultSongDurationSec,
                  onSelectSetlist: widget.onSelectSetlist,
                  onCreateSetlist: widget.onCreateSetlist,
                  onEditSetlist: widget.onEditSetlist,
                ),
                DocumentCatalogBody(
                  repository: widget.repository,
                ),
                MidiOscCatalogBody(
                  repository: widget.repository,
                  midiOutputService: widget.midiOutputService,
                  midiInputService: widget.midiInputService,
                ),
              ],
            ),
          ),
        ),
      ],
    );

    if (isPhone) {
      return Dialog.fullscreen(
        backgroundColor: StageColors.bgSurface,
        child: SafeArea(child: body),
      );
    }

    return Dialog(
      insetPadding: const EdgeInsets.symmetric(horizontal: 20, vertical: 20),
      backgroundColor: StageColors.bgSurface,
      shape: RoundedRectangleBorder(
        borderRadius: BorderRadius.circular(14),
        side: BorderSide(color: StageColors.border),
      ),
      child: SizedBox(width: dialogW, height: dialogH, child: body),
    );
  }
}
