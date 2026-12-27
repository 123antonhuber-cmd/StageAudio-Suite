import 'dart:convert';
import 'dart:io';

import 'package:file_picker/file_picker.dart';
import 'package:flutter/material.dart';
import 'package:pdfrx/pdfrx.dart';

import '../../data/stagebook_repository.dart';
import '../../models/stagebook_models.dart';
import '../theme/stage_theme.dart';

enum _DocFormatFilter { all, pdf, image, text }

/// Global searchable, filterable & editable catalog of all documents
/// with integrated live preview (PDF, Image, TXT), renaming, file replacement,
/// user assignment, and song linking.
class DocumentCatalogDialog extends StatelessWidget {
  const DocumentCatalogDialog({super.key, required this.repository});

  final StageBookRepository repository;

  @override
  Widget build(BuildContext context) {
    final size = MediaQuery.sizeOf(context);
    final dialogW = (size.width * 0.92).clamp(320.0, 1140.0);
    final dialogH = (size.height * 0.84).clamp(400.0, 720.0);
    return AlertDialog(
      title: Row(
        children: [
          Container(
            padding: const EdgeInsets.all(6),
            decoration: BoxDecoration(
              color: StageColors.green.withValues(alpha: 0.16),
              borderRadius: BorderRadius.circular(8),
            ),
            child: Icon(Icons.description_outlined,
                color: StageColors.green, size: 20),
          ),
          const SizedBox(width: 10),
          const Expanded(
            child: Text('Dokumente-Katalog', overflow: TextOverflow.ellipsis),
          ),
        ],
      ),
      content: SizedBox(
        width: dialogW,
        height: dialogH,
        child: DocumentCatalogBody(repository: repository),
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

class DocumentCatalogBody extends StatefulWidget {
  const DocumentCatalogBody({super.key, required this.repository});

  final StageBookRepository repository;

  @override
  State<DocumentCatalogBody> createState() => _DocumentCatalogBodyState();
}

class _DocumentCatalogBodyState extends State<DocumentCatalogBody> {
  String _query = '';
  _DocFormatFilter _formatFilter = _DocFormatFilter.all;
  String _userFilter = '__ALL__';
  bool _onlyMissingFiles = false;
  String? _selectedDocId;
  bool _showDetailOnNarrow = false;

  final TextEditingController _nameCtrl = TextEditingController();
  final PdfViewerController _pdfController = PdfViewerController();
  int _pdfPage = 1;
  int _pdfTotalPages = 0;

  @override
  void dispose() {
    _nameCtrl.dispose();
    super.dispose();
  }

  void _selectDocument(DocumentAsset? doc) {
    setState(() {
      _selectedDocId = doc?.id;
      _nameCtrl.text = doc?.name ?? '';
      _pdfPage = 1;
      _pdfTotalPages = 0;
    });
  }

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

  IconData _iconForFormat(String format) {
    switch (format.toLowerCase()) {
      case 'pdf':
        return Icons.picture_as_pdf_outlined;
      case 'jpg':
      case 'jpeg':
      case 'png':
        return Icons.image_outlined;
      case 'txt':
        return Icons.article_outlined;
      default:
        return Icons.insert_drive_file_outlined;
    }
  }

  String _formatBytes(int bytes) {
    if (bytes <= 0) return '0 KB';
    if (bytes < 1024 * 1024) {
      return '${(bytes / 1024).toStringAsFixed(0)} KB';
    }
    return '${(bytes / (1024 * 1024)).toStringAsFixed(2)} MB';
  }

  Future<void> _addNewDocument() async {
    final picked = await FilePicker.pickFiles(
      dialogTitle: 'PDF, Bild oder Textdatei hinzufügen',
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
    final created = await widget.repository.addDocumentToCatalog(
      sourceFile: File(path),
      displayName: baseName,
      users: [widget.repository.activeUser.id],
    );
    if (mounted) {
      _selectDocument(created);
    }
  }

  Future<void> _replaceFile(DocumentAsset doc) async {
    final picked = await FilePicker.pickFiles(
      dialogTitle: 'Neue Datei für "${doc.name}" wählen',
      type: FileType.custom,
      allowedExtensions: const ['pdf', 'jpg', 'jpeg', 'png', 'txt'],
    );
    if (picked.isEmpty) return;
    final path = picked.first.path;
    if (path == null || path.isEmpty) return;
    await widget.repository.replaceDocumentFile(doc.id, File(path));
    if (mounted) {
      setState(() {
        _pdfPage = 1;
        _pdfTotalPages = 0;
      });
    }
  }

  Future<void> _editLinkedSongs(
    DocumentAsset doc,
    List<Song> currentlyLinked,
  ) async {
    final repo = widget.repository;
    final allSongs = repo.liveActiveSongs;
    final selectedIds = currentlyLinked.map((s) => s.id).toSet();
    final filterCtrl = TextEditingController();

    final ok = await showDialog<bool>(
      context: context,
      builder: (ctx) => StatefulBuilder(
        builder: (ctx, setDlg) {
          final q = filterCtrl.text.trim().toLowerCase();
          final list = q.isEmpty
              ? allSongs
              : allSongs
                  .where((s) =>
                      s.title.toLowerCase().contains(q) ||
                      s.artist.toLowerCase().contains(q))
                  .toList();
          return AlertDialog(
            title: Text('Songs verknüpfen: "${doc.name}"'),
            content: SizedBox(
              width: 500,
              height: 440,
              child: Column(
                children: [
                  TextField(
                    controller: filterCtrl,
                    autofocus: true,
                    onChanged: (_) => setDlg(() {}),
                    decoration: const InputDecoration(
                      hintText: 'Song suchen...',
                      prefixIcon: Icon(Icons.search, size: 18),
                    ),
                  ),
                  const SizedBox(height: 8),
                  Expanded(
                    child: ListView.builder(
                      itemCount: list.length,
                      itemBuilder: (_, i) {
                        final s = list[i];
                        final checked = selectedIds.contains(s.id);
                        return CheckboxListTile(
                          dense: true,
                          value: checked,
                          title: Text(s.title),
                          subtitle:
                              s.artist.isNotEmpty ? Text(s.artist) : null,
                          onChanged: (v) => setDlg(() {
                            if (v == true) {
                              selectedIds.add(s.id);
                            } else {
                              selectedIds.remove(s.id);
                            }
                          }),
                        );
                      },
                    ),
                  ),
                ],
              ),
            ),
            actions: [
              TextButton(
                onPressed: () => Navigator.pop(ctx, false),
                child: const Text('Abbrechen'),
              ),
              FilledButton(
                onPressed: () => Navigator.pop(ctx, true),
                child: Text('Übernehmen (${selectedIds.length})'),
              ),
            ],
          );
        },
      ),
    );
    if (ok == true) {
      await repo.setDocumentSongLinks(doc.id, selectedIds.toList());
      if (mounted) setState(() {});
    }
  }

  Future<void> _deleteDocument(DocumentAsset doc, int songCount) async {
    final ok = await showDialog<bool>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: const Text('Dokument global löschen?'),
        content: Text(
          '"${doc.name}.${doc.format}" wird aus dem Katalog und aus $songCount Song(s) entfernt.',
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.pop(ctx, false),
            child: const Text('Abbrechen'),
          ),
          FilledButton(
            onPressed: () => Navigator.pop(ctx, true),
            style: FilledButton.styleFrom(backgroundColor: StageColors.red),
            child: const Text('Löschen'),
          ),
        ],
      ),
    );
    if (ok == true) {
      await widget.repository.deleteDocumentGlobally(doc.id);
      if (mounted) {
        _selectDocument(null);
      }
    }
  }

  Widget _buildPreviewArea(DocumentAsset doc, File? file) {
    if (file == null) {
      return Center(
        child: Padding(
          padding: const EdgeInsets.all(20),
          child: Column(
            mainAxisSize: MainAxisSize.min,
            children: [
              Icon(Icons.broken_image_outlined,
                  size: 42, color: StageColors.amber),
              const SizedBox(height: 8),
              const Text(
                'Lokale Datei nicht im Cache gefunden',
                style: TextStyle(fontWeight: FontWeight.w700),
              ),
              const SizedBox(height: 6),
              Text(
                doc.originalFilename.isNotEmpty
                    ? doc.originalFilename
                    : doc.localRelPath,
                style: TextStyle(fontSize: 11.5, color: StageColors.textMuted),
              ),
              const SizedBox(height: 12),
              FilledButton.tonalIcon(
                onPressed: () => _replaceFile(doc),
                icon: const Icon(Icons.upload_file, size: 16),
                label: const Text('Datei jetzt zuordnen'),
              ),
            ],
          ),
        ),
      );
    }

    final fmt = doc.format.toLowerCase();
    if (fmt == 'pdf') {
      return Stack(
        children: [
          Positioned.fill(
            child: PdfViewer.file(
              file.path,
              key: ValueKey('${doc.id}_${doc.sha256}'),
              controller: _pdfController,
              params: PdfViewerParams(
                backgroundColor: StageColors.bgMain,
                onViewerReady: (document, controller) {
                  if (mounted) {
                    setState(() {
                      _pdfTotalPages = document.pages.length;
                      _pdfPage = 1;
                    });
                  }
                },
                onPageChanged: (page) {
                  if (page != null && mounted) {
                    setState(() => _pdfPage = page);
                  }
                },
              ),
            ),
          ),
          if (_pdfTotalPages > 1)
            Positioned(
              bottom: 8,
              right: 8,
              child: Container(
                padding: const EdgeInsets.symmetric(horizontal: 6, vertical: 2),
                decoration: BoxDecoration(
                  color: Colors.black.withValues(alpha: 0.72),
                  borderRadius: BorderRadius.circular(14),
                ),
                child: Row(
                  mainAxisSize: MainAxisSize.min,
                  children: [
                    IconButton(
                      visualDensity: VisualDensity.compact,
                      iconSize: 16,
                      color: Colors.white,
                      icon: const Icon(Icons.chevron_left),
                      onPressed: _pdfPage > 1
                          ? () => _pdfController.goToPage(
                              pageNumber: _pdfPage - 1)
                          : null,
                    ),
                    Text(
                      '$_pdfPage / $_pdfTotalPages',
                      style: const TextStyle(
                        color: Colors.white,
                        fontSize: 11.5,
                        fontWeight: FontWeight.w700,
                      ),
                    ),
                    IconButton(
                      visualDensity: VisualDensity.compact,
                      iconSize: 16,
                      color: Colors.white,
                      icon: const Icon(Icons.chevron_right),
                      onPressed: _pdfPage < _pdfTotalPages
                          ? () => _pdfController.goToPage(
                              pageNumber: _pdfPage + 1)
                          : null,
                    ),
                  ],
                ),
              ),
            ),
        ],
      );
    }

    if (fmt == 'jpg' || fmt == 'jpeg' || fmt == 'png') {
      return InteractiveViewer(
        minScale: 0.5,
        maxScale: 4.0,
        child: Center(
          child: Image.file(
            file,
            key: ValueKey('${doc.id}_${doc.sha256}'),
            fit: BoxFit.contain,
          ),
        ),
      );
    }

    if (fmt == 'txt') {
      String text;
      try {
        text = file.readAsStringSync(encoding: utf8);
      } catch (_) {
        text = latin1.decode(file.readAsBytesSync());
      }
      return SingleChildScrollView(
        padding: const EdgeInsets.all(14),
        child: SelectableText(
          text,
          style: TextStyle(
            fontFamily: 'monospace',
            fontSize: 13,
            color: StageColors.textPrimary,
            height: 1.4,
          ),
        ),
      );
    }

    return Center(
      child: Text(
        'Keine Vorschau für Format .${doc.format}',
        style: TextStyle(color: StageColors.textMuted),
      ),
    );
  }

  Widget _buildDetailPane(
    DocumentAsset doc,
    List<Song> linkedSongs,
    List<BandUser> allUsers,
  ) {
    final repo = widget.repository;
    final file = repo.resolveAssetFile(doc);

    return Container(
      decoration: BoxDecoration(
        color: StageColors.bgMain,
        borderRadius: BorderRadius.circular(10),
        border: Border.all(color: StageColors.border),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          // Preview header
          Container(
            padding: const EdgeInsets.symmetric(horizontal: 12, vertical: 8),
            decoration: BoxDecoration(
              color: StageColors.bgElevated,
              borderRadius:
                  const BorderRadius.vertical(top: Radius.circular(9)),
              border: Border(bottom: BorderSide(color: StageColors.border)),
            ),
            child: Row(
              children: [
                Icon(_iconForFormat(doc.format),
                    size: 18, color: StageColors.cyan),
                const SizedBox(width: 8),
                Expanded(
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Text(
                        '${doc.name}.${doc.format}',
                        maxLines: 1,
                        overflow: TextOverflow.ellipsis,
                        style: const TextStyle(
                          fontWeight: FontWeight.w700,
                          fontSize: 13,
                        ),
                      ),
                      Text(
                        '${doc.format.toUpperCase()} • ${_formatBytes(doc.byteSize)}'
                        '${file != null ? ' • Offline bereit' : ' • Datei fehlt'}',
                        style: TextStyle(
                          fontSize: 11,
                          color: file != null
                              ? StageColors.textMuted
                              : StageColors.amber,
                        ),
                      ),
                    ],
                  ),
                ),
                OutlinedButton.icon(
                  onPressed: () => _replaceFile(doc),
                  icon: const Icon(Icons.swap_horiz, size: 15),
                  label: const Text('Datei ersetzen'),
                ),
                const SizedBox(width: 6),
                IconButton(
                  tooltip: 'Dokument global löschen',
                  icon: Icon(Icons.delete_outline,
                      size: 19, color: StageColors.red),
                  onPressed: () => _deleteDocument(doc, linkedSongs.length),
                ),
              ],
            ),
          ),

          // Live preview canvas
          Expanded(
            flex: 5,
            child: ClipRect(child: _buildPreviewArea(doc, file)),
          ),

          const Divider(height: 1),

          // Edit properties panel
          Expanded(
            flex: 4,
            child: SingleChildScrollView(
              padding: const EdgeInsets.all(12),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.stretch,
                children: [
                  Row(
                    children: [
                      Expanded(
                        child: TextField(
                          controller: _nameCtrl,
                          decoration: const InputDecoration(
                            labelText: 'Dokumentname',
                          ),
                          onSubmitted: (_) async {
                            final trimmed = _nameCtrl.text.trim();
                            if (trimmed.isNotEmpty) {
                              doc.name = trimmed;
                              await repo.updateDocumentAsset(doc);
                              if (mounted) setState(() {});
                            }
                          },
                        ),
                      ),
                      const SizedBox(width: 8),
                      FilledButton.tonalIcon(
                        onPressed: () async {
                          final trimmed = _nameCtrl.text.trim();
                          if (trimmed.isEmpty) return;
                          doc.name = trimmed;
                          await repo.updateDocumentAsset(doc);
                          if (mounted) setState(() {});
                        },
                        icon: const Icon(Icons.save, size: 16),
                        label: const Text('Umbenennen'),
                      ),
                    ],
                  ),
                  const SizedBox(height: 10),
                  Text(
                    'Zugewiesene Benutzer:',
                    style: TextStyle(
                      fontSize: 11.5,
                      fontWeight: FontWeight.w700,
                      color: StageColors.textMuted,
                    ),
                  ),
                  const SizedBox(height: 4),
                  Wrap(
                    spacing: 6,
                    runSpacing: 4,
                    children: allUsers.map((u) {
                      final assigned = doc.appliesToUser(u.id);
                      return FilterChip(
                        visualDensity: VisualDensity.compact,
                        label: Text(
                          u.displayName,
                          style: const TextStyle(fontSize: 11.5),
                        ),
                        selected: assigned,
                        onSelected: (checked) async {
                          final updated = List<String>.from(doc.users);
                          updated.removeWhere(
                              (x) => x.toLowerCase() == u.id.toLowerCase());
                          if (checked) updated.add(u.id);
                          await repo.updateDocumentUsers(doc.id, updated);
                          if (mounted) setState(() {});
                        },
                      );
                    }).toList(),
                  ),
                  const SizedBox(height: 10),
                  Row(
                    children: [
                      Text(
                        'Verknüpfte Songs (${linkedSongs.length}):',
                        style: TextStyle(
                          fontSize: 11.5,
                          fontWeight: FontWeight.w700,
                          color: StageColors.textMuted,
                        ),
                      ),
                      const Spacer(),
                      TextButton.icon(
                        onPressed: () => _editLinkedSongs(doc, linkedSongs),
                        icon: const Icon(Icons.link, size: 15),
                        label: const Text('Songs zuweisen'),
                      ),
                    ],
                  ),
                  if (linkedSongs.isEmpty)
                    Text(
                      'Noch mit keinem Song verknüpft.',
                      style:
                          TextStyle(fontSize: 11.5, color: StageColors.amber),
                    )
                  else
                    Wrap(
                      spacing: 6,
                      runSpacing: 4,
                      children: linkedSongs
                          .map((s) => Chip(
                                visualDensity: VisualDensity.compact,
                                label: Text(
                                  s.title,
                                  style: const TextStyle(fontSize: 11),
                                ),
                                onDeleted: () async {
                                  final nextIds = linkedSongs
                                      .where((x) => x.id != s.id)
                                      .map((x) => x.id)
                                      .toList();
                                  await repo.setDocumentSongLinks(
                                    doc.id,
                                    nextIds,
                                  );
                                  if (mounted) setState(() {});
                                },
                              ))
                          .toList(),
                    ),
                ],
              ),
            ),
          ),
        ],
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    final repo = widget.repository;
    final allUsers = repo.db.users;
    final q = _query.trim().toLowerCase();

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

    DocumentAsset? selectedDoc;
    if (_selectedDocId != null) {
      selectedDoc = filtered.cast<DocumentAsset?>().firstWhere(
            (d) => d?.id == _selectedDocId,
            orElse: () => null,
          );
    }
    if (selectedDoc == null && filtered.isNotEmpty) {
      selectedDoc = filtered.first;
      if (_selectedDocId != selectedDoc.id) {
        _selectedDocId = selectedDoc.id;
        _nameCtrl.text = selectedDoc.name;
      }
    }

    final size = MediaQuery.sizeOf(context);
    final isWide = size.width >= 780;

    return LayoutBuilder(
      builder: (context, constraints) {
        final isNarrow = constraints.maxWidth < 680;
        final listPane = Container(
          decoration: BoxDecoration(
            color: StageColors.bgMain,
            borderRadius: BorderRadius.circular(10),
            border: Border.all(color: StageColors.border),
          ),
          child: ListView.separated(
            padding: const EdgeInsets.all(6),
            itemCount: filtered.length,
            separatorBuilder: (_, _) => const SizedBox(height: 4),
            itemBuilder: (_, i) {
              final doc = filtered[i];
              final isSelected = doc.id == selectedDoc?.id;
              final exists = repo.resolveAssetFile(doc) != null;
              final linked = docToSongs[doc.id] ?? const <Song>[];
              final label = doc.name.isNotEmpty
                  ? '${doc.name}.${doc.format}'
                  : (doc.originalFilename.isNotEmpty
                      ? doc.originalFilename
                      : '(Unbenannt)');
              return InkWell(
                onTap: () {
                  _selectDocument(doc);
                  if (isNarrow) {
                    setState(() => _showDetailOnNarrow = true);
                  }
                },
                borderRadius: BorderRadius.circular(8),
                child: Container(
                  padding: const EdgeInsets.symmetric(
                    horizontal: 10,
                    vertical: 8,
                  ),
                  decoration: BoxDecoration(
                    color: isSelected
                        ? StageColors.cyan.withValues(alpha: 0.16)
                        : StageColors.bgSurface,
                    borderRadius: BorderRadius.circular(8),
                    border: Border.all(
                      color: isSelected ? StageColors.cyan : StageColors.border,
                      width: isSelected ? 1.5 : 1.0,
                    ),
                  ),
                  child: Row(
                    children: [
                      Icon(
                        _iconForFormat(doc.format),
                        size: 18,
                        color: exists ? StageColors.cyan : StageColors.amber,
                      ),
                      const SizedBox(width: 8),
                      Expanded(
                        child: Column(
                          crossAxisAlignment: CrossAxisAlignment.start,
                          children: [
                            Text(
                              label,
                              maxLines: 1,
                              overflow: TextOverflow.ellipsis,
                              style: TextStyle(
                                fontWeight: isSelected
                                    ? FontWeight.w800
                                    : FontWeight.w600,
                                fontSize: 12.5,
                              ),
                            ),
                            const SizedBox(height: 2),
                            Text(
                              '${linked.isEmpty ? 'Kein Song' : (linked.length == 1 ? linked.first.title : '${linked.length} Songs')}'
                              ' • ${doc.users.isEmpty ? 'Kein User' : doc.users.join(', ')}',
                              maxLines: 1,
                              overflow: TextOverflow.ellipsis,
                              style: TextStyle(
                                fontSize: 11,
                                color: doc.users.isEmpty
                                    ? StageColors.amber
                                    : StageColors.textMuted,
                              ),
                            ),
                          ],
                        ),
                      ),
                      if (!exists)
                        Icon(
                          Icons.warning_amber_rounded,
                          size: 16,
                          color: StageColors.amber,
                        ),
                    ],
                  ),
                ),
              );
            },
          ),
        );

        final detailPane = selectedDoc == null
            ? Center(
                child: Text(
                  'Dokument links auswählen für Vorschau & Bearbeitung.',
                  style: TextStyle(color: StageColors.textMuted),
                ),
              )
            : _buildDetailPane(
                selectedDoc,
                docToSongs[selectedDoc.id] ?? const <Song>[],
                allUsers,
              );

        return Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            Row(
              children: [
                Expanded(
                  child: Text(
                    '${filtered.length} / ${repo.db.documents.length} Dokument(e)',
                    style: TextStyle(
                      fontSize: 12.5,
                      fontWeight: FontWeight.w700,
                      color: StageColors.textMuted,
                    ),
                    overflow: TextOverflow.ellipsis,
                  ),
                ),
                FilledButton.icon(
                  onPressed: _addNewDocument,
                  icon: const Icon(Icons.upload_file, size: 17),
                  label: Text(isNarrow ? 'Neu' : 'Dokument hinzufügen'),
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
              child: Wrap(
                spacing: 8,
                runSpacing: 8,
                crossAxisAlignment: WrapCrossAlignment.center,
                children: [
                  SizedBox(
                    width: isWide && !isNarrow ? 280 : double.infinity,
                    child: TextField(
                      onChanged: (v) => setState(() => _query = v),
                      decoration: const InputDecoration(
                        hintText: 'Suche Dokumentname oder Song...',
                        prefixIcon: Icon(Icons.search, size: 18),
                      ),
                    ),
                  ),
                  SegmentedButton<_DocFormatFilter>(
                    showSelectedIcon: false,
                    segments: const [
                      ButtonSegment(
                          value: _DocFormatFilter.all, label: Text('Alle')),
                      ButtonSegment(
                          value: _DocFormatFilter.pdf, label: Text('PDF')),
                      ButtonSegment(
                          value: _DocFormatFilter.image, label: Text('Bild')),
                      ButtonSegment(
                          value: _DocFormatFilter.text, label: Text('TXT')),
                    ],
                    selected: {_formatFilter},
                    onSelectionChanged: (s) =>
                        setState(() => _formatFilter = s.first),
                  ),
                  SizedBox(
                    width: isNarrow ? 150 : 165,
                    child: DropdownButtonFormField<String>(
                      initialValue: _userFilter,
                      isExpanded: true,
                      decoration: const InputDecoration(labelText: 'User'),
                      items: [
                        const DropdownMenuItem(
                            value: '__ALL__', child: Text('Alle')),
                        const DropdownMenuItem(
                          value: '__UNASSIGNED__',
                          child: Text('Nicht zugewiesen'),
                        ),
                        ...allUsers.map((u) => DropdownMenuItem(
                              value: u.id,
                              child: Text(u.displayName),
                            )),
                      ],
                      onChanged: (v) =>
                          setState(() => _userFilter = v ?? '__ALL__'),
                    ),
                  ),
                  FilterChip(
                    label: const Text('Fehlende Dateien'),
                    selected: _onlyMissingFiles,
                    onSelected: (v) => setState(() => _onlyMissingFiles = v),
                  ),
                ],
              ),
            ),
            if (isNarrow && filtered.isNotEmpty) ...[
              const SizedBox(height: 8),
              SegmentedButton<bool>(
                showSelectedIcon: false,
                segments: const [
                  ButtonSegment(
                    value: false,
                    icon: Icon(Icons.list, size: 16),
                    label: Text('Liste'),
                  ),
                  ButtonSegment(
                    value: true,
                    icon: Icon(Icons.preview_outlined, size: 16),
                    label: Text('Vorschau & Bearbeiten'),
                  ),
                ],
                selected: {_showDetailOnNarrow},
                onSelectionChanged: (s) =>
                    setState(() => _showDetailOnNarrow = s.first),
              ),
            ],
            const SizedBox(height: 10),

            // Master-Detail Body
            Expanded(
              child: filtered.isEmpty
                  ? Center(
                      child: Text(
                        'Keine Dokumente für diesen Filter gefunden.',
                        style: TextStyle(color: StageColors.textMuted),
                      ),
                    )
                  : isNarrow
                      ? (_showDetailOnNarrow ? detailPane : listPane)
                      : Row(
                          children: [
                            Expanded(
                              flex: isWide ? 4 : 5,
                              child: listPane,
                            ),
                            const SizedBox(width: 10),
                            Expanded(
                              flex: isWide ? 6 : 5,
                              child: detailPane,
                            ),
                          ],
                        ),
            ),
          ],
        );
      },
    );
  }
}
