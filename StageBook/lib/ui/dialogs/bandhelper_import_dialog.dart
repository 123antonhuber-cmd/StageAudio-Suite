import 'dart:io';

import 'package:file_picker/file_picker.dart';
import 'package:flutter/foundation.dart';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';

import '../../data/stagebook_repository.dart';
import '../../services/bandhelper_importer.dart';
import '../theme/stage_theme.dart';

const MethodChannel _kIosFileChannel =
    MethodChannel('de.stageaudio.stagebook/files');

class BandHelperImportDialog extends StatefulWidget {
  const BandHelperImportDialog({super.key, required this.repository});

  final StageBookRepository repository;

  @override
  State<BandHelperImportDialog> createState() => _BandHelperImportDialogState();
}

class _BandHelperImportDialogState extends State<BandHelperImportDialog> {
  final TextEditingController _pathController = TextEditingController();
  bool _copyAssets = true;
  bool _importing = false;
  String _statusText = '';
  double _progress = 0.0;
  String? _error;
  BandHelperImportReport? _report;

  @override
  void dispose() {
    if (!kIsWeb && Platform.isIOS) {
      _kIosFileChannel
          .invokeMethod<dynamic>('releaseDirectoryAccess')
          .catchError((_) {});
    }
    _pathController.dispose();
    super.dispose();
  }

  Future<void> _pickFolder() async {
    String? selected;
    if (!kIsWeb && Platform.isIOS) {
      try {
        selected =
            await _kIosFileChannel.invokeMethod<String>('pickDirectory');
      } catch (_) {
        selected = await FilePicker.getDirectoryPath(
          dialogTitle: 'BandHelper Backup-Ordner wählen',
        );
      }
    } else {
      selected = await FilePicker.getDirectoryPath(
        dialogTitle: 'BandHelper Backup-Ordner wählen',
      );
    }
    if (selected != null && selected.isNotEmpty) {
      final cleanPath = selected.startsWith('file://')
          ? Uri.parse(selected).toFilePath()
          : selected;
      setState(() {
        _pathController.text = cleanPath;
        _error = null;
      });
    }
  }

  Future<void> _runImport() async {
    final rawPath = _pathController.text.trim();
    if (rawPath.isEmpty) {
      setState(() => _error = 'Bitte zuerst einen Backup-Ordner auswählen.');
      return;
    }

    setState(() {
      _importing = true;
      _error = null;
      _report = null;
      _statusText = 'Starte Import...';
      _progress = 0.02;
    });

    try {
      final report = await BandHelperImporter.importFromDirectory(
        Directory(rawPath),
        widget.repository,
        copyAssetsToCache: _copyAssets,
        onProgress: (status, progress) {
          if (!mounted) return;
          setState(() {
            _statusText = status;
            _progress = progress;
          });
        },
      );
      if (!mounted) return;
      setState(() {
        _importing = false;
        _report = report;
      });
    } catch (e) {
      if (!mounted) return;
      setState(() {
        _importing = false;
        _error = e.toString();
      });
    }
  }

  @override
  Widget build(BuildContext context) {
    return AlertDialog(
      title: Row(
        children: [
          Icon(Icons.folder_copy_outlined, color: StageColors.cyan),
          SizedBox(width: 8),
          Text('BandHelper-Backup importieren'),
        ],
      ),
      content: SizedBox(
        width: 560,
        child: SingleChildScrollView(
          child: Column(
            mainAxisSize: MainAxisSize.min,
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              Text(
                'Der Quellordner wird ausschließlich lesend geöffnet. '
                'Alle Songs, Setlists, MIDI/OSC-Presets und Dokumente werden '
                'lokal in den App-Speicher (SHA-256-dedupliziert) importiert.',
                style: TextStyle(color: StageColors.textMuted, fontSize: 13),
              ),
              const SizedBox(height: 14),
              Row(
                children: [
                  Expanded(
                    child: TextField(
                      controller: _pathController,
                      enabled: !_importing,
                      decoration: const InputDecoration(
                        labelText: 'BandHelper Backup-Ordner',
                        hintText: r'z.B. C:\Users\...\Documents\Bandhelper Sicherung\24.12.2026',
                      ),
                    ),
                  ),
                  const SizedBox(width: 8),
                  FilledButton.tonalIcon(
                    onPressed: _importing ? null : _pickFolder,
                    icon: const Icon(Icons.folder_open),
                    label: const Text('Ordner'),
                  ),
                ],
              ),
              const SizedBox(height: 8),
              SwitchListTile(
                contentPadding: EdgeInsets.zero,
                title: const Text('Dokumente (PDF/JPG/TXT) in lokalen Offline-Cache kopieren'),
                subtitle: Text(
                  'Empfohlen für vollständigen Offline-Betrieb auf der Bühne',
                  style: TextStyle(fontSize: 12, color: StageColors.textMuted),
                ),
                value: _copyAssets,
                onChanged: _importing ? null : (v) => setState(() => _copyAssets = v),
              ),
              if (_importing) ...[
                const SizedBox(height: 12),
                LinearProgressIndicator(value: _progress),
                const SizedBox(height: 6),
                Text(
                  _statusText,
                  style: TextStyle(fontSize: 12, color: StageColors.cyan),
                ),
              ],
              if (_error != null) ...[
                const SizedBox(height: 12),
                Container(
                  padding: const EdgeInsets.all(10),
                  decoration: BoxDecoration(
                    color: StageColors.red.withValues(alpha: 0.14),
                    borderRadius: BorderRadius.circular(8),
                    border: Border.all(color: StageColors.red.withValues(alpha: 0.5)),
                  ),
                  child: Text(
                    _error!,
                    style: TextStyle(color: StageColors.red, fontSize: 13),
                  ),
                ),
              ],
              if (_report != null) ...[
                const SizedBox(height: 14),
                _ReportCard(report: _report!),
              ],
            ],
          ),
        ),
      ),
      actions: [
        TextButton(
          onPressed: _importing ? null : () => Navigator.pop(context, _report != null),
          child: Text(_report != null ? 'Fertig' : 'Abbrechen'),
        ),
        if (_report == null)
          FilledButton.icon(
            onPressed: _importing ? null : _runImport,
            icon: const Icon(Icons.download_done),
            label: const Text('Import starten'),
          ),
      ],
    );
  }
}

class _ReportCard extends StatelessWidget {
  const _ReportCard({required this.report});

  final BandHelperImportReport report;

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.all(12),
      decoration: BoxDecoration(
        color: StageColors.green.withValues(alpha: 0.12),
        borderRadius: BorderRadius.circular(8),
        border: Border.all(color: StageColors.green.withValues(alpha: 0.45)),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              Icon(Icons.check_circle, color: StageColors.green, size: 18),
              const SizedBox(width: 6),
              Text(
                'Import erfolgreich (${report.jsonFileName})',
                style: const TextStyle(fontWeight: FontWeight.w700),
              ),
            ],
          ),
          const SizedBox(height: 8),
          Text('Benutzer: ${report.usersImported}'),
          Text('Songs: ${report.songsImported} (davon ${report.oscSongLinksExtracted} mit StagePlayer OSC-Link)'),
          Text(
            'Setlists: ${report.setlistsImported}'
            '${report.unnamedSetPlaceholdersAdded > 0 ? ' (${report.unnamedSetPlaceholdersAdded} Set-Platzhalter ergänzt)' : ''}',
          ),
          Text('MIDI-Geräte: ${report.midiDevicesImported} • MIDI/OSC-Presets: ${report.midiPresetsImported}'),
          Text(
            'Dokumente: ${report.documentsMatched}/${report.documentRecordsTotal} zugeordnet '
            '(${report.documentsMissing} fehlend/leer, ${report.documentsDeduplicated} dedupliziert, '
            '${report.formattedStoredMb} gespeichert)',
          ),
          Text('Persönliche Songtexte → Fuegi (Jörg): ${report.personalLyricsForFuegi} (inkl. Formatierung)'),
          if (report.personalLyricsForOtherUsers > 0)
            Text('Weitere persönliche Songtexte (z. B. Wolfi): ${report.personalLyricsForOtherUsers}'),
          Text('Persönliche Notizen → toni: ${report.personalNotesForToni}'),
          if (report.warnings.isNotEmpty) ...[
            const SizedBox(height: 6),
            ...report.warnings.map(
              (w) => Text(
                '⚠ $w',
                style: TextStyle(color: StageColors.amber, fontSize: 12),
              ),
            ),
          ],
        ],
      ),
    );
  }
}
