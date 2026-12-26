import 'package:flutter/material.dart';

import '../../data/stagebook_repository.dart';
import '../../models/stagebook_models.dart';
import '../theme/stage_theme.dart';

enum _DocFormatFilter { all, pdf, image, text }

/// Global searchable, filterable catalog of all documents with inline per-user assignment.
class DocumentCatalogDialog extends StatefulWidget {
  const DocumentCatalogDialog({super.key, required this.repository});

  final StageBookRepository repository;

  @override
  State<DocumentCatalogDialog> createState() => _DocumentCatalogDialogState();
}

class _DocumentCatalogDialogState extends State<DocumentCatalogDialog> {
  String _query = '';
  _DocFormatFilter _formatFilter = _DocFormatFilter.all;
  String _userFilter = '__ALL__';
  bool _onlyMissingFiles = false;

  bool _matchesFormat(DocumentAsset doc) {
    final fmt = doc.format.toLowerCase();
    switch (_formatFilter) {
      case _DocFormatFilter.all:
        return true;
      case _DocFormatFilter.pdf:
        return fmt == 'pdf';
      case _DocFormatFilter.image:
        return fmt == 'jpg' || fmt == 'jpeg' || fmt == 'png';
      case _DocFormatFilter.text:
        return fmt == 'txt';
    }
  }

  @override
  Widget build(BuildContext context) {
    final repo = widget.repository;
    final allUsers = repo.db.users;
    final q = _query.trim().toLowerCase();

    // Map docId -> list of songs referencing it
    final docToSongs = <String, List<Song>>{};
    for (final s in repo.activeSongs) {
      for (final dId in s.documentIds) {
        docToSongs.putIfAbsent(dId, () => <Song>[]).add(s);
      }
    }

    final filtered = repo.db.documents.values.where((d) {
      if (!d.active) return false;
      if (!_matchesFormat(d)) return false;
      final exists = repo.resolveAssetFile(d) != null;
      if (_onlyMissingFiles && exists) return false;

      if (_userFilter == '__UNASSIGNED__' && d.users.isNotEmpty) return false;
      if (_userFilter != '__ALL__' &&
          _userFilter != '__UNASSIGNED__' &&
          !d.appliesToUser(_userFilter)) {
        return false;
      }

      if (q.isNotEmpty) {
        final linkedSongs = docToSongs[d.id] ?? const <Song>[];
        final match = d.name.toLowerCase().contains(q) ||
            d.originalFilename.toLowerCase().contains(q) ||
            linkedSongs.any((s) => s.title.toLowerCase().contains(q));
        if (!match) return false;
      }
      return true;
    }).toList()
      ..sort((a, b) => a.name.toLowerCase().compareTo(b.name.toLowerCase()));

    return AlertDialog(
      title: Row(
        children: [
          const Icon(Icons.description_outlined, color: StageColors.cyan),
          const SizedBox(width: 8),
          Text(
            'Dokumente-Katalog (${filtered.length} / ${repo.db.documents.length})',
          ),
        ],
      ),
      content: SizedBox(
        width: (MediaQuery.sizeOf(context).width * 0.88).clamp(320.0, 960.0),
        height: (MediaQuery.sizeOf(context).height * 0.72).clamp(360.0, 580.0),
        child: Column(
          children: [
            Row(
              children: [
                Expanded(
                  flex: 2,
                  child: TextField(
                    onChanged: (v) => setState(() => _query = v),
                    decoration: const InputDecoration(
                      hintText: 'Suche Dokumentname oder Songtitel...',
                      prefixIcon: Icon(Icons.search, size: 18),
                    ),
                  ),
                ),
                const SizedBox(width: 8),
                SegmentedButton<_DocFormatFilter>(
                  showSelectedIcon: false,
                  segments: const [
                    ButtonSegment(value: _DocFormatFilter.all, label: Text('Alle')),
                    ButtonSegment(value: _DocFormatFilter.pdf, label: Text('PDF')),
                    ButtonSegment(value: _DocFormatFilter.image, label: Text('Bild')),
                    ButtonSegment(value: _DocFormatFilter.text, label: Text('TXT')),
                  ],
                  selected: {_formatFilter},
                  onSelectionChanged: (s) =>
                      setState(() => _formatFilter = s.first),
                ),
                const SizedBox(width: 8),
                SizedBox(
                  width: 170,
                  child: DropdownButtonFormField<String>(
                    initialValue: _userFilter,
                    isExpanded: true,
                    decoration: const InputDecoration(labelText: 'User'),
                    items: [
                      const DropdownMenuItem(value: '__ALL__', child: Text('Alle')),
                      const DropdownMenuItem(
                        value: '__UNASSIGNED__',
                        child: Text('Nicht zugewiesen'),
                      ),
                      ...allUsers.map((u) => DropdownMenuItem(
                            value: u.id,
                            child: Text(u.displayName),
                          )),
                    ],
                    onChanged: (v) => setState(() => _userFilter = v ?? '__ALL__'),
                  ),
                ),
                const SizedBox(width: 8),
                FilterChip(
                  label: const Text('Fehlende'),
                  selected: _onlyMissingFiles,
                  onSelected: (v) => setState(() => _onlyMissingFiles = v),
                ),
              ],
            ),
            const SizedBox(height: 10),
            const Divider(height: 1),
            Expanded(
              child: filtered.isEmpty
                  ? const Center(
                      child: Text(
                        'Keine Dokumente für diesen Filter gefunden.',
                        style: TextStyle(color: StageColors.textMuted),
                      ),
                    )
                  : ListView.separated(
                      itemCount: filtered.length,
                      separatorBuilder: (_, _) => const Divider(height: 1),
                      itemBuilder: (_, i) {
                        final doc = filtered[i];
                        final exists = repo.resolveAssetFile(doc) != null;
                        final linked = docToSongs[doc.id] ?? const <Song>[];
                        final label = doc.name.isNotEmpty
                            ? '${doc.name}.${doc.format}'
                            : (doc.originalFilename.isNotEmpty
                                ? doc.originalFilename
                                : '(Unbenannt)');
                        return Padding(
                          padding: const EdgeInsets.symmetric(
                            horizontal: 8,
                            vertical: 8,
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
                                  const SizedBox(width: 8),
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
                                  if (linked.isNotEmpty)
                                    Text(
                                      linked.length == 1
                                          ? 'Song: ${linked.first.title}'
                                          : '${linked.length} Songs',
                                      style: const TextStyle(
                                        fontSize: 11,
                                        color: StageColors.textMuted,
                                      ),
                                    )
                                  else
                                    const Text(
                                      'Kein Song verknüpft',
                                      style: TextStyle(
                                        fontSize: 11,
                                        color: StageColors.amber,
                                      ),
                                    ),
                                ],
                              ),
                              const SizedBox(height: 6),
                              Wrap(
                                spacing: 6,
                                runSpacing: 4,
                                children: allUsers.map((u) {
                                  final assigned = doc.appliesToUser(u.id);
                                  return FilterChip(
                                    visualDensity: VisualDensity.compact,
                                    label: Text(
                                      u.displayName,
                                      style: const TextStyle(fontSize: 11),
                                    ),
                                    selected: assigned,
                                    onSelected: (checked) async {
                                      final updated = List<String>.from(doc.users);
                                      updated.removeWhere((x) =>
                                          x.toLowerCase() == u.id.toLowerCase());
                                      if (checked) updated.add(u.id);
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
        FilledButton(
          onPressed: () => Navigator.pop(context),
          child: const Text('Schließen'),
        ),
      ],
    );
  }
}
