import 'dart:io';

import 'package:file_picker/file_picker.dart';
import 'package:flutter/material.dart';

import '../../data/stagebook_repository.dart';
import '../../models/stagebook_models.dart';
import '../theme/stage_theme.dart';

/// Dialog to manage explicit per-user document assignments for a song.
class DocumentAssignmentDialog extends StatefulWidget {
  const DocumentAssignmentDialog({
    super.key,
    required this.repository,
    required this.song,
  });

  final StageBookRepository repository;
  final Song song;

  @override
  State<DocumentAssignmentDialog> createState() =>
      _DocumentAssignmentDialogState();
}

class _DocumentAssignmentDialogState extends State<DocumentAssignmentDialog> {
  Future<void> _attachNewFile() async {
    final picked = await FilePicker.pickFiles(
      dialogTitle: 'PDF, Bild oder Textdatei wählen',
      type: FileType.custom,
      allowedExtensions: const ['pdf', 'jpg', 'jpeg', 'png', 'txt'],
    );
    if (picked.isEmpty) return;
    final pf = picked.first;
    final path = pf.path;
    if (path == null || path.isEmpty) return;
    final baseName = pf.name.contains('.')
        ? pf.name.substring(0, pf.name.lastIndexOf('.'))
        : pf.name;
    await widget.repository.attachDocumentToSong(
      song: widget.song,
      sourceFile: File(path),
      displayName: baseName,
      users: [widget.repository.activeUser.displayName],
    );
    if (mounted) setState(() {});
  }

  @override
  Widget build(BuildContext context) {
    final repo = widget.repository;
    final docs = repo.documentsForSongAndUser(
      widget.song,
      repo.activeUser.id,
      includeAllBandUsers: true,
    );
    final allUsers = repo.db.users;

    return AlertDialog(
      title: Row(
        children: [
          const Icon(Icons.assignment_ind_outlined, color: StageColors.cyan),
          const SizedBox(width: 8),
          Expanded(
            child: Text(
              'Dokument-Zuweisung: "${widget.song.title}"',
              overflow: TextOverflow.ellipsis,
            ),
          ),
        ],
      ),
      content: SizedBox(
        width: 680,
        height: 460,
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            const Text(
              'Jedes Dokument wird nur den hier markierten Anwendern angezeigt. '
              'Dokumente ohne Markierung bleiben unsichtbar, bis sie jemandem zugewiesen werden.',
              style: TextStyle(fontSize: 12, color: StageColors.textMuted),
            ),
            const SizedBox(height: 12),
            Expanded(
              child: docs.isEmpty
                  ? const Center(
                      child: Text(
                        'Für diesen Song sind noch keine Dokumente hinterlegt.',
                        style: TextStyle(color: StageColors.textMuted),
                      ),
                    )
                  : ListView.separated(
                      itemCount: docs.length,
                      separatorBuilder: (_, _) => const Divider(height: 12),
                      itemBuilder: (ctx, i) {
                        final doc = docs[i];
                        final exists = repo.resolveAssetFile(doc) != null;
                        final label = doc.name.isNotEmpty
                            ? '${doc.name}.${doc.format}'
                            : doc.originalFilename;
                        return Container(
                          padding: const EdgeInsets.all(10),
                          decoration: BoxDecoration(
                            color: StageColors.bgMain,
                            borderRadius: BorderRadius.circular(8),
                            border: Border.all(
                              color: doc.users.isEmpty
                                  ? StageColors.amber.withValues(alpha: 0.5)
                                  : StageColors.border,
                            ),
                          ),
                          child: Column(
                            crossAxisAlignment: CrossAxisAlignment.start,
                            children: [
                              Row(
                                children: [
                                  Icon(
                                    exists
                                        ? Icons.check_circle_outline
                                        : Icons.warning_amber_rounded,
                                    size: 16,
                                    color: exists
                                        ? StageColors.green
                                        : StageColors.amber,
                                  ),
                                  const SizedBox(width: 6),
                                  Expanded(
                                    child: Text(
                                      label,
                                      style: const TextStyle(
                                        fontWeight: FontWeight.w600,
                                        fontSize: 13,
                                      ),
                                      overflow: TextOverflow.ellipsis,
                                    ),
                                  ),
                                  if (doc.users.isEmpty)
                                    const Padding(
                                      padding: EdgeInsets.only(right: 6),
                                      child: Text(
                                        'Nicht zugewiesen',
                                        style: TextStyle(
                                          fontSize: 11,
                                          color: StageColors.amber,
                                        ),
                                      ),
                                    ),
                                  IconButton(
                                    tooltip: 'Vom Song entfernen',
                                    icon: const Icon(
                                      Icons.delete_outline,
                                      size: 18,
                                      color: StageColors.red,
                                    ),
                                    onPressed: () async {
                                      final ok = await showDialog<bool>(
                                        context: context,
                                        builder: (ctx) => AlertDialog(
                                          title: const Text(
                                            'Dokument entfernen?',
                                          ),
                                          content: Text(
                                            '"$label" wird von "${widget.song.title}" entfernt.',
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
                                                backgroundColor:
                                                    StageColors.red,
                                              ),
                                              child: const Text('Entfernen'),
                                            ),
                                          ],
                                        ),
                                      );
                                      if (ok == true) {
                                        await repo.removeDocumentFromSong(
                                          widget.song,
                                          doc.id,
                                        );
                                        if (mounted) setState(() {});
                                      }
                                    },
                                  ),
                                ],
                              ),
                              const SizedBox(height: 6),
                              Wrap(
                                spacing: 6,
                                runSpacing: 6,
                                children: allUsers.map((u) {
                                  final assigned = doc.appliesToUser(u.id);
                                  return FilterChip(
                                    label: Text(u.displayName),
                                    selected: assigned,
                                    onSelected: (checked) async {
                                      final updated = List<String>.from(doc.users);
                                      updated.removeWhere((x) =>
                                          x.toLowerCase() == u.id.toLowerCase());
                                      if (checked) {
                                        updated.add(u.id);
                                      }
                                      await repo.updateDocumentUsers(
                                        doc.id,
                                        updated,
                                      );
                                      if (mounted) setState(() {});
                                    },
                                  );
                                }).toList(),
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
        OutlinedButton.icon(
          onPressed: _attachNewFile,
          icon: const Icon(Icons.attach_file, size: 18),
          label: const Text('Neue PDF / Bild / TXT anhängen'),
        ),
        FilledButton(
          onPressed: () => Navigator.pop(context),
          child: const Text('Fertig'),
        ),
      ],
    );
  }
}
