import 'dart:io';

import 'package:file_picker/file_picker.dart';
import 'package:flutter/material.dart';
import 'package:uuid/uuid.dart';

import '../../data/stagebook_repository.dart';
import '../../models/stagebook_models.dart';
import '../../network/stageplayer_client.dart';
import '../../services/midi_output_service.dart';
import '../../utils/rich_lyrics_parser.dart';
import '../theme/stage_theme.dart';
import 'midi_osc_editor_dialog.dart';

class SongEditorDialog extends StatefulWidget {
  const SongEditorDialog({
    super.key,
    required this.repository,
    required this.stagePlayerClient,
    this.midiOutputService,
    this.existingSong,
    required this.activeUser,
    required this.userSongSettings,
    this.initialTab = 0,
    required this.onSave,
    this.onDelete,
  });

  final StageBookRepository repository;
  final StagePlayerClient stagePlayerClient;
  final MidiOutputService? midiOutputService;
  final Song? existingSong;
  final BandUser activeUser;
  final UserSongSettings? userSongSettings;
  final int initialTab;
  final Future<void> Function(
    Song song,
    String personalLyrics,
    String personalNotes,
  ) onSave;
  final Future<void> Function()? onDelete;

  @override
  State<SongEditorDialog> createState() => _SongEditorDialogState();
}

class _SongEditorDialogState extends State<SongEditorDialog>
    with SingleTickerProviderStateMixin {
  late final TabController _tabController;

  late final TextEditingController _titleCtrl;
  late final TextEditingController _artistCtrl;
  late final TextEditingController _singerCtrl;
  late final TextEditingController _singer2Ctrl;
  late final TextEditingController _guitarCtrl;
  late final TextEditingController _keysCtrl;
  late final TextEditingController _genreCtrl;
  late final TextEditingController _keyCtrl;
  late final TextEditingController _tempoCtrl;
  late final TextEditingController _durCtrl;
  late final StyledLyricsController _personalLyricsCtrl;
  late final TextEditingController _personalNotesCtrl;
  late bool _isActive;

  late Song _workingSong;
  bool _isPersisted = false;

  @override
  void initState() {
    super.initState();
    _tabController = TabController(
      length: 4,
      vsync: this,
      initialIndex: widget.initialTab.clamp(0, 3),
    );
    final s = widget.existingSong;
    _isPersisted = s != null;
    _workingSong = s ?? Song(id: const Uuid().v4(), title: '');

    _titleCtrl = TextEditingController(text: s?.title ?? '');
    _artistCtrl = TextEditingController(text: s?.artist ?? '');
    _singerCtrl = TextEditingController(text: s?.customFields['Sänger'] ?? '');
    _singer2Ctrl = TextEditingController(text: s?.customFields['Sänger 2'] ?? '');
    _guitarCtrl = TextEditingController(text: s?.customFields['Gitarre'] ?? '');
    _keysCtrl = TextEditingController(text: s?.customFields['Keys'] ?? '');
    _genreCtrl = TextEditingController(text: s?.genreSummary ?? '');
    _keyCtrl = TextEditingController(text: s?.musicalKey ?? '');
    _tempoCtrl = TextEditingController(text: s?.tempo ?? '');
    _durCtrl = TextEditingController(
      text: s != null && s.durationSec > 0 ? s.formattedDuration : '',
    );
    _personalLyricsCtrl = StyledLyricsController.fromHtml(
      widget.userSongSettings?.reflowLyricsText ?? '',
    );
    _personalNotesCtrl = TextEditingController(
      text: widget.userSongSettings?.personalNotes ?? '',
    );
    _isActive = s?.active ?? true;
  }

  @override
  void dispose() {
    _tabController.dispose();
    _titleCtrl.dispose();
    _artistCtrl.dispose();
    _singerCtrl.dispose();
    _singer2Ctrl.dispose();
    _guitarCtrl.dispose();
    _keysCtrl.dispose();
    _genreCtrl.dispose();
    _keyCtrl.dispose();
    _tempoCtrl.dispose();
    _durCtrl.dispose();
    _personalLyricsCtrl.dispose();
    _personalNotesCtrl.dispose();
    super.dispose();
  }

  int _parseDurationSec(String raw) {
    final t = raw.trim();
    if (t.isEmpty) return 0;
    if (t.contains(':')) {
      final parts = t.split(':');
      final m = int.tryParse(parts[0]) ?? 0;
      final s = parts.length > 1 ? (int.tryParse(parts[1]) ?? 0) : 0;
      return m * 60 + s;
    }
    return int.tryParse(t) ?? 0;
  }

  void _syncFormToWorkingSong() {
    final title = _titleCtrl.text.trim();
    if (title.isNotEmpty) {
      _workingSong.title = title;
    }
    _workingSong
      ..artist = _artistCtrl.text.trim()
      ..musicalKey = _keyCtrl.text.trim()
      ..tempo = _tempoCtrl.text.trim()
      ..durationSec = _parseDurationSec(_durCtrl.text)
      ..active = _isActive;

    void setOrRemove(String key, String val) {
      final t = val.trim();
      if (t.isEmpty) {
        _workingSong.customFields.remove(key);
      } else {
        _workingSong.customFields[key] = t;
      }
    }

    setOrRemove('Sänger', _singerCtrl.text);
    setOrRemove('Sänger 2', _singer2Ctrl.text);
    setOrRemove('Gitarre', _guitarCtrl.text);
    setOrRemove('Keys', _keysCtrl.text);

    // Deduplicated Genre / Tag list from comma-separated input
    final seen = <String>{};
    final parsedGenres = <String>[];
    for (final raw in _genreCtrl.text.split(',')) {
      final t = raw.trim();
      if (t.isEmpty) continue;
      if (seen.add(t.toLowerCase())) {
        parsedGenres.add(t);
      }
    }
    _workingSong.tags = parsedGenres;
  }

  Future<bool> _ensureSongPersisted() async {
    if (_isPersisted) return true;
    final title = _titleCtrl.text.trim();
    if (title.isEmpty) {
      ScaffoldMessenger.of(context).showSnackBar(
        const SnackBar(
          content: Text('Bitte zuerst im Tab „Allgemein“ einen Songtitel eingeben.'),
        ),
      );
      _tabController.animateTo(0);
      return false;
    }
    _syncFormToWorkingSong();
    await widget.repository.upsertSong(_workingSong);
    _isPersisted = true;
    return true;
  }

  Future<void> _attachNewDocument() async {
    if (!await _ensureSongPersisted()) return;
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
      song: _workingSong,
      sourceFile: File(path),
      displayName: baseName,
      users: [widget.activeUser.displayName],
    );
    if (mounted) setState(() {});
  }

  Future<void> _attachExistingDocumentFromCatalog() async {
    if (!await _ensureSongPersisted()) return;
    if (!mounted) return;
    final repo = widget.repository;
    final available = repo.db.documents.values
        .where((d) => d.active && !_workingSong.documentIds.contains(d.id))
        .toList()
      ..sort((a, b) => a.name.toLowerCase().compareTo(b.name.toLowerCase()));

    final filterCtrl = TextEditingController();
    final picked = await showDialog<DocumentAsset>(
      context: context,
      builder: (ctx) => StatefulBuilder(
        builder: (ctx, setDlg) {
          final q = filterCtrl.text.trim().toLowerCase();
          final filtered = q.isEmpty
              ? available
              : available
                  .where((d) =>
                      d.name.toLowerCase().contains(q) ||
                      d.originalFilename.toLowerCase().contains(q))
                  .toList();
          return AlertDialog(
            title: const Text('Dokument aus Katalog zuweisen'),
            content: SizedBox(
              width: 520,
              height: 420,
              child: Column(
                children: [
                  TextField(
                    controller: filterCtrl,
                    autofocus: true,
                    onChanged: (_) => setDlg(() {}),
                    decoration: const InputDecoration(
                      hintText: 'Dokument suchen...',
                      prefixIcon: Icon(Icons.search, size: 18),
                    ),
                  ),
                  const SizedBox(height: 8),
                  Expanded(
                    child: filtered.isEmpty
                        ? Center(
                            child: Text(
                              'Keine weiteren Dokumente verfügbar.',
                              style: TextStyle(color: StageColors.textMuted),
                            ),
                          )
                        : ListView.separated(
                            itemCount: filtered.length,
                            separatorBuilder: (_, _) =>
                                const Divider(height: 1),
                            itemBuilder: (_, i) {
                              final d = filtered[i];
                              final label = d.name.isNotEmpty
                                  ? '${d.name}.${d.format}'
                                  : d.originalFilename;
                              return ListTile(
                                dense: true,
                                leading: Icon(Icons.description_outlined,
                                    size: 18, color: StageColors.cyan),
                                title: Text(label),
                                subtitle: Text(
                                  d.users.isNotEmpty
                                      ? 'User: ${d.users.join(', ')}'
                                      : 'Nicht zugewiesen',
                                  style: const TextStyle(fontSize: 11.5),
                                ),
                                onTap: () => Navigator.pop(ctx, d),
                              );
                            },
                          ),
                  ),
                ],
              ),
            ),
            actions: [
              TextButton(
                onPressed: () => Navigator.pop(ctx),
                child: const Text('Abbrechen'),
              ),
            ],
          );
        },
      ),
    );
    if (picked != null) {
      _workingSong.documentIds.add(picked.id);
      await repo.upsertSong(_workingSong);
      if (mounted) setState(() {});
    }
  }

  // === TAB 1: ALLGEMEIN ===
  Widget _buildGeneralTab() {
    final repo = widget.repository;
    final singers = repo.db.singers;
    final guitars = repo.db.guitars;
    final keysList = repo.db.keysOptions;

    return SingleChildScrollView(
      padding: const EdgeInsets.only(top: 12, right: 4),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Row(
            children: [
              Expanded(
                flex: 3,
                child: TextField(
                  controller: _titleCtrl,
                  decoration: const InputDecoration(labelText: 'Songtitel *'),
                ),
              ),
              const SizedBox(width: 8),
              Expanded(
                flex: 2,
                child: TextField(
                  controller: _artistCtrl,
                  decoration: const InputDecoration(labelText: 'Interpret'),
                ),
              ),
            ],
          ),
          const SizedBox(height: 12),
          Row(
            children: [
              Expanded(
                child: TextField(
                  controller: _singerCtrl,
                  decoration: const InputDecoration(
                    labelText: 'Sänger (bestimmt Song-Farbe)',
                  ),
                ),
              ),
              const SizedBox(width: 8),
              Expanded(
                child: TextField(
                  controller: _singer2Ctrl,
                  decoration: const InputDecoration(
                    labelText: 'Sänger 2 (optional)',
                  ),
                ),
              ),
            ],
          ),
          const SizedBox(height: 6),
          Wrap(
            spacing: 6,
            runSpacing: 4,
            children: singers.map((opt) {
              final c = Color(opt.colorValue);
              final selected =
                  _singerCtrl.text.trim().toLowerCase() ==
                      opt.name.trim().toLowerCase();
              return ChoiceChip(
                visualDensity: VisualDensity.compact,
                label: Text(opt.name),
                selected: selected,
                selectedColor: c.withValues(alpha: 0.32),
                onSelected: (_) => setState(() => _singerCtrl.text = opt.name),
              );
            }).toList(),
          ),
          const SizedBox(height: 12),
          Row(
            children: [
              Expanded(
                child: TextField(
                  controller: _keyCtrl,
                  decoration: const InputDecoration(labelText: 'Tonart'),
                ),
              ),
              const SizedBox(width: 8),
              Expanded(
                child: TextField(
                  controller: _tempoCtrl,
                  decoration: const InputDecoration(labelText: 'Tempo (BPM)'),
                ),
              ),
              const SizedBox(width: 8),
              Expanded(
                child: TextField(
                  controller: _durCtrl,
                  decoration: const InputDecoration(labelText: 'Dauer (mm:ss)'),
                ),
              ),
            ],
          ),
          const SizedBox(height: 12),
          TextField(
            controller: _guitarCtrl,
            decoration: const InputDecoration(labelText: 'Gitarre'),
          ),
          if (guitars.isNotEmpty) ...[
            const SizedBox(height: 6),
            Wrap(
              spacing: 6,
              runSpacing: 4,
              children: guitars.map((opt) {
                final c = Color(opt.colorValue);
                final selected = _guitarCtrl.text.trim().toLowerCase() ==
                    opt.name.trim().toLowerCase();
                return ChoiceChip(
                  visualDensity: VisualDensity.compact,
                  label: Text(opt.name),
                  selected: selected,
                  selectedColor: c.withValues(alpha: 0.30),
                  onSelected: (_) => setState(() =>
                      _guitarCtrl.text = selected ? '' : opt.name),
                );
              }).toList(),
            ),
          ],
          const SizedBox(height: 12),
          TextField(
            controller: _keysCtrl,
            decoration: const InputDecoration(labelText: 'Keys'),
          ),
          if (keysList.isNotEmpty) ...[
            const SizedBox(height: 6),
            Wrap(
              spacing: 6,
              runSpacing: 4,
              children: keysList.map((opt) {
                final c = Color(opt.colorValue);
                final selected = _keysCtrl.text.trim().toLowerCase() ==
                    opt.name.trim().toLowerCase();
                return ChoiceChip(
                  visualDensity: VisualDensity.compact,
                  label: Text(opt.name),
                  selected: selected,
                  selectedColor: c.withValues(alpha: 0.30),
                  onSelected: (_) => setState(() =>
                      _keysCtrl.text = selected ? '' : opt.name),
                );
              }).toList(),
            ),
          ],
          const SizedBox(height: 12),
          TextField(
            controller: _genreCtrl,
            onChanged: (_) => setState(() {}),
            decoration: const InputDecoration(
              labelText: 'Genre / Stil (kommagetrennt, z. B. Fox, Party Hits)',
            ),
          ),
          if (repo.db.genres.isNotEmpty) ...[
            const SizedBox(height: 6),
            Wrap(
              spacing: 6,
              runSpacing: 4,
              children: repo.db.genres.map((opt) {
                final c = Color(opt.colorValue);
                final currentLower = _genreCtrl.text
                    .split(',')
                    .map((e) => e.trim().toLowerCase())
                    .where((e) => e.isNotEmpty)
                    .toSet();
                final selected =
                    currentLower.contains(opt.name.trim().toLowerCase());
                return FilterChip(
                  visualDensity: VisualDensity.compact,
                  label: Text(opt.name),
                  selected: selected,
                  selectedColor: c.withValues(alpha: 0.30),
                  onSelected: (v) {
                    final list = _genreCtrl.text
                        .split(',')
                        .map((e) => e.trim())
                        .where((e) => e.isNotEmpty)
                        .toList();
                    list.removeWhere((e) =>
                        e.toLowerCase() == opt.name.trim().toLowerCase());
                    if (v) list.add(opt.name.trim());
                    setState(() => _genreCtrl.text = list.join(', '));
                  },
                );
              }).toList(),
            ),
          ],
          const SizedBox(height: 8),
          SwitchListTile(
            contentPadding: EdgeInsets.zero,
            title: const Text(
              'Song aktiv (deaktivierte Songs erscheinen nicht unter „Alle Songs“)',
            ),
            value: _isActive,
            onChanged: (v) => setState(() => _isActive = v),
          ),
        ],
      ),
    );
  }

  // === TAB 2: DOKUMENTE ===
  Widget _buildDocumentsTab() {
    final repo = widget.repository;
    final docs = repo.documentsForSongAndUser(
      _workingSong,
      widget.activeUser.id,
      includeAllBandUsers: true,
    );
    final allUsers = repo.db.users;

    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        const SizedBox(height: 10),
        Wrap(
          spacing: 8,
          runSpacing: 6,
          children: [
            FilledButton.tonalIcon(
              onPressed: _attachNewDocument,
              icon: const Icon(Icons.upload_file, size: 16),
              label: const Text('Neue PDF / Bild / TXT anhängen'),
            ),
            OutlinedButton.icon(
              onPressed: _attachExistingDocumentFromCatalog,
              icon: const Icon(Icons.folder_copy_outlined, size: 16),
              label: const Text('Aus Dokumente-Katalog zuweisen'),
            ),
          ],
        ),
        const SizedBox(height: 6),
        Text(
          'Dokumente werden nur den markierten Musikern angezeigt.',
          style: TextStyle(fontSize: 11.5, color: StageColors.textMuted),
        ),
        const SizedBox(height: 10),
        Expanded(
          child: docs.isEmpty
              ? Center(
                  child: Text(
                    'Diesem Song sind noch keine Dokumente zugeordnet.',
                    style: TextStyle(color: StageColors.textMuted),
                  ),
                )
              : ListView.separated(
                  itemCount: docs.length,
                  separatorBuilder: (_, _) => const SizedBox(height: 8),
                  itemBuilder: (_, i) {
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
                              IconButton(
                                tooltip: 'Vom Song entfernen',
                                icon: Icon(
                                  Icons.delete_outline,
                                  size: 18,
                                  color: StageColors.red,
                                ),
                                onPressed: () async {
                                  final ok = await showDialog<bool>(
                                    context: context,
                                    builder: (ctx) => AlertDialog(
                                      title: const Text('Dokument entfernen?'),
                                      content: Text(
                                        '"$label" wird von "${_workingSong.title}" gelöst.',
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
                                          child: const Text('Entfernen'),
                                        ),
                                      ],
                                    ),
                                  );
                                  if (ok == true) {
                                    await repo.removeDocumentFromSong(
                                      _workingSong,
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
                            runSpacing: 4,
                            children: allUsers.map((u) {
                              final assigned = doc.appliesToUser(u.id);
                              return FilterChip(
                                visualDensity: VisualDensity.compact,
                                label: Text(u.displayName),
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
    );
  }

  // === TAB 3: MIDI / OSC ===
  Widget _buildMidiOscTab() {
    if (!_isPersisted) {
      return Center(
        child: Column(
          mainAxisSize: MainAxisSize.min,
          children: [
            Text(
              'Lege den Song zuerst mit einem Titel an, um MIDI-/OSC-Presets zuzuordnen.',
              style: TextStyle(color: StageColors.textMuted),
            ),
            const SizedBox(height: 12),
            FilledButton.tonalIcon(
              onPressed: () async {
                if (await _ensureSongPersisted() && mounted) {
                  setState(() {});
                }
              },
              icon: const Icon(Icons.save, size: 16),
              label: const Text('Song jetzt anlegen & MIDI/OSC öffnen'),
            ),
          ],
        ),
      );
    }
    return Padding(
      padding: const EdgeInsets.only(top: 10),
      child: SongMidiOscPanel(
        repository: widget.repository,
        song: _workingSong,
        stagePlayerClient: widget.stagePlayerClient,
        midiOutputService: widget.midiOutputService,
        onSongChanged: () {
          if (mounted) setState(() {});
        },
      ),
    );
  }

  // === TAB 4: PERSÖNLICH ===
  Widget _buildPersonalTab() {
    final userName = widget.activeUser.displayName;
    return SingleChildScrollView(
      padding: const EdgeInsets.only(top: 12, right: 4),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Text(
            'Persönliche Inhalte — ausschließlich sichtbar für "$userName"',
            style: TextStyle(
              fontSize: 12.5,
              fontWeight: FontWeight.w700,
              color: StageColors.amber,
            ),
          ),
          const SizedBox(height: 10),
          TextField(
            controller: _personalNotesCtrl,
            maxLines: 3,
            decoration: InputDecoration(
              labelText: 'Persönliche Notizen ($userName)',
              alignLabelWithHint: true,
            ),
          ),
          const SizedBox(height: 12),
          Wrap(
            spacing: 6,
            runSpacing: 4,
            children: [
              ActionChip(
                label: const Text('Fett'),
                onPressed: _personalLyricsCtrl.toggleBold,
              ),
              ActionChip(
                label: const Text('Unterstr.'),
                onPressed: _personalLyricsCtrl.toggleUnderline,
              ),
              ActionChip(
                label: const Text('Grün',
                    style: TextStyle(color: Color(0xFF51D43E))),
                onPressed: () =>
                    _personalLyricsCtrl.setColor(const Color(0xFF51D43E)),
              ),
              ActionChip(
                label: const Text('Gelb',
                    style: TextStyle(color: Color(0xFFF0BE03))),
                onPressed: () =>
                    _personalLyricsCtrl.setColor(const Color(0xFFF0BE03)),
              ),
              ActionChip(
                label: const Text('Cyan',
                    style: TextStyle(color: Color(0xFF32C1F1))),
                onPressed: () =>
                    _personalLyricsCtrl.setColor(const Color(0xFF32C1F1)),
              ),
              ActionChip(
                label: const Text('Orange',
                    style: TextStyle(color: Color(0xFFF68B27))),
                onPressed: () =>
                    _personalLyricsCtrl.setColor(const Color(0xFFF68B27)),
              ),
              ActionChip(
                label: const Text('Standard'),
                onPressed: () => _personalLyricsCtrl.setColor(null),
              ),
            ],
          ),
          const SizedBox(height: 8),
          TextField(
            controller: _personalLyricsCtrl,
            maxLines: 10,
            style: const TextStyle(fontSize: 15, height: 1.35),
            decoration: InputDecoration(
              labelText: 'Persönlicher Songtext ($userName)',
              alignLabelWithHint: true,
            ),
          ),
        ],
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    final isNew = widget.existingSong == null;
    final size = MediaQuery.sizeOf(context);
    final dialogW = (size.width * 0.90).clamp(360.0, 820.0);
    final dialogH = (size.height * 0.80).clamp(440.0, 640.0);

    final docCount = _workingSong.documentIds
        .where((id) => widget.repository.db.documents[id]?.active == true)
        .length;
    final midiCount = _workingSong.midiPresetIds
        .where((id) => widget.repository.db.midiPresets[id]?.active == true)
        .length;

    return AlertDialog(
      title: Row(
        children: [
          Icon(Icons.music_note, color: StageColors.cyan),
          const SizedBox(width: 8),
          Expanded(
            child: Text(
              isNew ? 'Neuer Song' : 'Song bearbeiten: "${_workingSong.title}"',
              overflow: TextOverflow.ellipsis,
            ),
          ),
        ],
      ),
      content: SizedBox(
        width: dialogW,
        height: dialogH,
        child: Column(
          children: [
            TabBar(
              controller: _tabController,
              isScrollable: true,
              tabAlignment: TabAlignment.start,
              tabs: [
                const Tab(
                  icon: Icon(Icons.info_outline, size: 18),
                  text: 'Allgemein',
                ),
                Tab(
                  icon: const Icon(Icons.description_outlined, size: 18),
                  text: 'Dokumente ($docCount)',
                ),
                Tab(
                  icon: const Icon(Icons.piano, size: 18),
                  text: 'MIDI / OSC ($midiCount)',
                ),
                Tab(
                  icon: const Icon(Icons.person_outline, size: 18),
                  text: 'Persönlich (${widget.activeUser.displayName})',
                ),
              ],
            ),
            Expanded(
              child: TabBarView(
                controller: _tabController,
                children: [
                  _buildGeneralTab(),
                  _buildDocumentsTab(),
                  _buildMidiOscTab(),
                  _buildPersonalTab(),
                ],
              ),
            ),
          ],
        ),
      ),
      actions: [
        if (!isNew && widget.onDelete != null)
          TextButton(
            onPressed: () async {
              final ok = await showDialog<bool>(
                context: context,
                builder: (ctx) => AlertDialog(
                  title: const Text('Song löschen?'),
                  content: Text(
                    '"${widget.existingSong!.title}" wird in den Papierkorb verschoben.',
                  ),
                  actions: [
                    TextButton(
                      onPressed: () => Navigator.pop(ctx, false),
                      child: const Text('Abbrechen'),
                    ),
                    FilledButton(
                      onPressed: () => Navigator.pop(ctx, true),
                      style: FilledButton.styleFrom(
                        backgroundColor: StageColors.red,
                      ),
                      child: const Text('Löschen'),
                    ),
                  ],
                ),
              );
              if (ok == true) {
                await widget.onDelete!();
                if (context.mounted) Navigator.pop(context);
              }
            },
            style: TextButton.styleFrom(foregroundColor: StageColors.red),
            child: const Text('In Papierkorb'),
          ),
        TextButton(
          onPressed: () => Navigator.pop(context),
          child: const Text('Abbrechen'),
        ),
        FilledButton.icon(
          onPressed: () async {
            final title = _titleCtrl.text.trim();
            if (title.isEmpty) {
              _tabController.animateTo(0);
              return;
            }
            _syncFormToWorkingSong();
            await widget.onSave(
              _workingSong,
              _personalLyricsCtrl.toHtml(),
              _personalNotesCtrl.text.trim(),
            );
            if (context.mounted) Navigator.pop(context);
          },
          icon: const Icon(Icons.check, size: 17),
          label: const Text('Speichern'),
        ),
      ],
    );
  }
}
