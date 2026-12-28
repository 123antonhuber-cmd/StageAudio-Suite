import 'package:flutter/material.dart';

import '../../data/stagebook_repository.dart';
import '../theme/stage_theme.dart';

class TrashAndConflictsDialog extends StatefulWidget {
  const TrashAndConflictsDialog({
    super.key,
    required this.repository,
    this.initialTab = 0,
  });

  final StageBookRepository repository;
  final int initialTab;

  @override
  State<TrashAndConflictsDialog> createState() =>
      _TrashAndConflictsDialogState();
}

class _TrashAndConflictsDialogState extends State<TrashAndConflictsDialog>
    with SingleTickerProviderStateMixin {
  late final TabController _tabController;

  @override
  void initState() {
    super.initState();
    _tabController = TabController(
      length: 2,
      initialIndex: widget.initialTab.clamp(0, 1),
      vsync: this,
    );
  }

  @override
  void dispose() {
    _tabController.dispose();
    super.dispose();
  }

  String _formatDate(DateTime? dt) {
    if (dt == null) return '';
    final l = dt.toLocal();
    return '${l.day.toString().padLeft(2, '0')}.${l.month.toString().padLeft(2, '0')}.${l.year} '
        '${l.hour.toString().padLeft(2, '0')}:${l.minute.toString().padLeft(2, '0')}';
  }

  String _entityTypeLabel(String type) => switch (type) {
        'song' => 'Song',
        'setlist' => 'Setlist',
        'userSongSettings' => 'Persönliche Notizen/Text',
        _ => type,
      };

  Future<bool> _confirmAction({
    required String title,
    required String body,
    required String confirmLabel,
    bool destructive = false,
  }) async {
    final res = await showDialog<bool>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: Text(title),
        content: Text(body),
        actions: [
          TextButton(
            onPressed: () => Navigator.pop(ctx, false),
            child: const Text('Abbrechen'),
          ),
          FilledButton(
            onPressed: () => Navigator.pop(ctx, true),
            style: destructive
                ? FilledButton.styleFrom(backgroundColor: StageColors.red)
                : null,
            child: Text(confirmLabel),
          ),
        ],
      ),
    );
    return res == true;
  }

  Widget _buildTrashTab() {
    final repo = widget.repository;
    final songs = repo.deletedSongs;
    final setlists = repo.deletedSetlists;

    if (songs.isEmpty && setlists.isEmpty) {
      return Center(
        child: Column(
          mainAxisSize: MainAxisSize.min,
          children: [
            Icon(Icons.delete_outline, size: 48, color: StageColors.textMuted),
            const SizedBox(height: 10),
            Text(
              'Der Papierkorb ist leer.',
              style: TextStyle(color: StageColors.textMuted),
            ),
            const SizedBox(height: 4),
            Text(
              'Gelöschte Songs & Setlists bleiben 30 Tage wiederherstellbar.',
              style: TextStyle(fontSize: 12, color: StageColors.textMuted),
            ),
          ],
        ),
      );
    }

    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        Padding(
          padding: const EdgeInsets.only(top: 10, bottom: 6),
          child: Row(
            children: [
              Expanded(
                child: Text(
                  '${songs.length} Song(s) • ${setlists.length} Setlist(s) im Papierkorb',
                  style: TextStyle(fontSize: 12, color: StageColors.textMuted),
                ),
              ),
              TextButton.icon(
                onPressed: () async {
                  final removed = await repo.purgeExpiredTrash();
                  if (!mounted) return;
                  setState(() {});
                  ScaffoldMessenger.of(context).showSnackBar(
                    SnackBar(
                      content: Text(
                        removed > 0
                            ? '$removed abgelaufene(r) Eintrag/Einträge (>30 Tage) endgültig entfernt.'
                            : 'Keine Einträge älter als 30 Tage gefunden.',
                      ),
                    ),
                  );
                },
                icon: const Icon(Icons.cleaning_services_outlined, size: 16),
                label: const Text('>30 Tage bereinigen'),
              ),
            ],
          ),
        ),
        Expanded(
          child: ListView(
            children: [
              if (songs.isNotEmpty) ...[
                Padding(
                  padding: const EdgeInsets.symmetric(vertical: 4),
                  child: Text(
                    'Gelöschte Songs',
                    style: TextStyle(
                      fontSize: 12.5,
                      fontWeight: FontWeight.w700,
                      color: StageColors.cyan,
                    ),
                  ),
                ),
                ...songs.map(
                  (s) => _buildTrashRow(
                    icon: Icons.music_note_outlined,
                    title: s.title,
                    subtitle: [
                      if (s.artist.trim().isNotEmpty) s.artist.trim(),
                      'Gelöscht: ${_formatDate(s.deletedAt)}',
                    ].join(' • '),
                    onRestore: () async {
                      await repo.restoreSong(s.id);
                      if (mounted) setState(() {});
                    },
                    onDeleteForever: () async {
                      final ok = await _confirmAction(
                        title: 'Endgültig löschen?',
                        body:
                            'Der Song "${s.title}" wird unwiderruflich gelöscht.',
                        confirmLabel: 'Endgültig löschen',
                        destructive: true,
                      );
                      if (!ok) return;
                      await repo.permanentlyDeleteSong(s.id);
                      if (mounted) setState(() {});
                    },
                  ),
                ),
              ],
              if (setlists.isNotEmpty) ...[
                Padding(
                  padding: const EdgeInsets.only(top: 10, bottom: 4),
                  child: Text(
                    'Gelöschte Setlists',
                    style: TextStyle(
                      fontSize: 12.5,
                      fontWeight: FontWeight.w700,
                      color: StageColors.amber,
                    ),
                  ),
                ),
                ...setlists.map(
                  (sl) => _buildTrashRow(
                    icon: Icons.queue_music,
                    title: sl.name,
                    subtitle:
                        '${sl.songCount} Songs • Gelöscht: ${_formatDate(sl.deletedAt)}',
                    onRestore: () async {
                      await repo.restoreSetlist(sl.id);
                      if (mounted) setState(() {});
                    },
                    onDeleteForever: () async {
                      final ok = await _confirmAction(
                        title: 'Endgültig löschen?',
                        body:
                            'Die Setlist "${sl.name}" wird unwiderruflich gelöscht.',
                        confirmLabel: 'Endgültig löschen',
                        destructive: true,
                      );
                      if (!ok) return;
                      await repo.permanentlyDeleteSetlist(sl.id);
                      if (mounted) setState(() {});
                    },
                  ),
                ),
              ],
            ],
          ),
        ),
      ],
    );
  }

  Widget _buildTrashRow({
    required IconData icon,
    required String title,
    required String subtitle,
    required VoidCallback onRestore,
    required VoidCallback onDeleteForever,
  }) {
    return Container(
      margin: const EdgeInsets.only(bottom: 6),
      padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 8),
      decoration: BoxDecoration(
        color: StageColors.bgMain,
        borderRadius: BorderRadius.circular(8),
        border: Border.all(color: StageColors.border),
      ),
      child: Row(
        children: [
          Icon(icon, size: 18, color: StageColors.textMuted),
          const SizedBox(width: 10),
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text(
                  title,
                  maxLines: 1,
                  overflow: TextOverflow.ellipsis,
                  style: const TextStyle(
                    fontWeight: FontWeight.w700,
                    fontSize: 13.5,
                  ),
                ),
                Text(
                  subtitle,
                  maxLines: 1,
                  overflow: TextOverflow.ellipsis,
                  style: TextStyle(fontSize: 11.5, color: StageColors.textMuted),
                ),
              ],
            ),
          ),
          TextButton.icon(
            onPressed: onRestore,
            icon: const Icon(Icons.restore_from_trash, size: 16),
            label: const Text('Wiederherstellen'),
          ),
          IconButton(
            tooltip: 'Endgültig löschen',
            icon: Icon(Icons.delete_forever, color: StageColors.red, size: 19),
            onPressed: onDeleteForever,
          ),
        ],
      ),
    );
  }

  Widget _buildConflictsTab() {
    final repo = widget.repository;
    final conflicts = repo.unresolvedConflicts;

    if (conflicts.isEmpty) {
      return Center(
        child: Column(
          mainAxisSize: MainAxisSize.min,
          children: [
            Icon(Icons.check_circle_outline, size: 48, color: StageColors.green),
            const SizedBox(height: 10),
            Text(
              'Keine offenen Konflikt-Kopien.',
              style: TextStyle(color: StageColors.textMuted),
            ),
            const SizedBox(height: 4),
            Text(
              'Bei gleichzeitigen Änderungen auf zwei Geräten wird die '
              'überschriebene Version hier automatisch gesichert.',
              textAlign: TextAlign.center,
              style: TextStyle(fontSize: 12, color: StageColors.textMuted),
            ),
          ],
        ),
      );
    }

    return ListView.builder(
      padding: const EdgeInsets.only(top: 10),
      itemCount: conflicts.length,
      itemBuilder: (ctx, i) {
        final c = conflicts[i];
        return Container(
          margin: const EdgeInsets.only(bottom: 8),
          padding: const EdgeInsets.all(10),
          decoration: BoxDecoration(
            color: StageColors.bgMain,
            borderRadius: BorderRadius.circular(8),
            border: Border.all(color: StageColors.amber.withValues(alpha: 0.6)),
          ),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Row(
                children: [
                  Icon(Icons.difference_outlined,
                      size: 18, color: StageColors.amber),
                  const SizedBox(width: 8),
                  Expanded(
                    child: Text(
                      c.originalTitle,
                      style: const TextStyle(
                        fontWeight: FontWeight.w800,
                        fontSize: 13.5,
                      ),
                    ),
                  ),
                  Container(
                    padding: const EdgeInsets.symmetric(
                      horizontal: 6,
                      vertical: 2,
                    ),
                    decoration: BoxDecoration(
                      color: StageColors.amber.withValues(alpha: 0.16),
                      borderRadius: BorderRadius.circular(6),
                    ),
                    child: Text(
                      _entityTypeLabel(c.entityType),
                      style: TextStyle(
                        fontSize: 10.5,
                        fontWeight: FontWeight.w700,
                        color: StageColors.amber,
                      ),
                    ),
                  ),
                ],
              ),
              const SizedBox(height: 4),
              Text(
                'Erstellt: ${_formatDate(c.createdAt)}'
                '${c.conflictWithUser.isNotEmpty ? ' • Bearbeiter: ${c.conflictWithUser}' : ''}',
                style: TextStyle(fontSize: 11.5, color: StageColors.textMuted),
              ),
              const SizedBox(height: 8),
              Wrap(
                spacing: 8,
                runSpacing: 6,
                children: [
                  FilledButton.tonalIcon(
                    onPressed: () async {
                      await repo.resolveConflictCopy(
                        c.id,
                        restoreAsCopy: true,
                      );
                      if (!mounted) return;
                      setState(() {});
                      ScaffoldMessenger.of(context).showSnackBar(
                        SnackBar(
                          content: Text(
                            '"${c.originalTitle}" wurde als Kopie wiederhergestellt.',
                          ),
                        ),
                      );
                    },
                    icon: const Icon(Icons.copy_all_outlined, size: 16),
                    label: const Text('Als Kopie wiederherstellen'),
                  ),
                  OutlinedButton.icon(
                    onPressed: () async {
                      final ok = await _confirmAction(
                        title: 'Konfliktkopie verwerfen?',
                        body:
                            'Die gesicherte Konflikt-Version von "${c.originalTitle}" wird entfernt.',
                        confirmLabel: 'Verwerfen',
                        destructive: true,
                      );
                      if (!ok) return;
                      await repo.resolveConflictCopy(
                        c.id,
                        restoreAsCopy: false,
                      );
                      if (mounted) setState(() {});
                    },
                    icon: Icon(Icons.delete_outline,
                        size: 16, color: StageColors.red),
                    label: const Text('Verwerfen'),
                  ),
                ],
              ),
            ],
          ),
        );
      },
    );
  }

  @override
  Widget build(BuildContext context) {
    final repo = widget.repository;
    final trashCount = repo.deletedSongs.length + repo.deletedSetlists.length;
    final conflictCount = repo.unresolvedConflicts.length;
    final size = MediaQuery.sizeOf(context);

    return AlertDialog(
      title: Row(
        children: [
          Icon(Icons.restore_from_trash, color: StageColors.cyan),
          const SizedBox(width: 8),
          const Flexible(
            child: Text(
              'Papierkorb & Konflikt-Kopien',
              overflow: TextOverflow.ellipsis,
            ),
          ),
        ],
      ),
      content: SizedBox(
        width: (size.width * 0.88).clamp(340.0, 680.0),
        height: (size.height * 0.68).clamp(320.0, 520.0),
        child: Column(
          children: [
            TabBar(
              controller: _tabController,
              tabs: [
                Tab(
                  icon: const Icon(Icons.delete_outline, size: 18),
                  text: 'Papierkorb ($trashCount)',
                ),
                Tab(
                  icon: const Icon(Icons.difference_outlined, size: 18),
                  text: 'Konflikte ($conflictCount)',
                ),
              ],
            ),
            Expanded(
              child: TabBarView(
                controller: _tabController,
                children: [
                  _buildTrashTab(),
                  _buildConflictsTab(),
                ],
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
