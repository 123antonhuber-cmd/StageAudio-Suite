import 'package:flutter/material.dart';
import 'package:uuid/uuid.dart';

import '../../models/stagebook_models.dart';
import '../../utils/scroll_anchor_logic.dart';
import '../theme/stage_theme.dart';

class ScrollAnchorsDialog extends StatefulWidget {
  const ScrollAnchorsDialog({
    super.key,
    required this.initialAnchors,
    required this.isPdf,
    this.currentStagePlayerPosSec,
    this.currentScrollRatio,
    this.currentPdfPage,
    this.totalPdfPages = 1,
  });

  final List<ScrollAnchor> initialAnchors;
  final bool isPdf;
  final double? currentStagePlayerPosSec;
  final double? currentScrollRatio;
  final int? currentPdfPage;
  final int totalPdfPages;

  @override
  State<ScrollAnchorsDialog> createState() => _ScrollAnchorsDialogState();
}

class _ScrollAnchorsDialogState extends State<ScrollAnchorsDialog> {
  final _uuid = const Uuid();
  late List<ScrollAnchor> _anchors;
  late final TextEditingController _timeCtrl;
  late final TextEditingController _valueCtrl;
  late final TextEditingController _labelCtrl;
  String? _errorText;

  @override
  void initState() {
    super.initState();
    _anchors = widget.initialAnchors.map((a) => a.copy()).toList()
      ..sort((a, b) => a.timeSec.compareTo(b.timeSec));
    _timeCtrl = TextEditingController(
      text: widget.currentStagePlayerPosSec != null &&
              widget.currentStagePlayerPosSec! > 0
          ? formatAnchorTime(widget.currentStagePlayerPosSec!)
          : '00:30',
    );
    _valueCtrl = TextEditingController(
      text: widget.isPdf
          ? (widget.currentPdfPage ?? 1).toString()
          : ((widget.currentScrollRatio ?? 0.5) * 100).round().toString(),
    );
    _labelCtrl = TextEditingController();
  }

  @override
  void dispose() {
    _timeCtrl.dispose();
    _valueCtrl.dispose();
    _labelCtrl.dispose();
    super.dispose();
  }

  void _addAnchor({
    required double timeSec,
    int? pageNumber,
    double? scrollRatio,
    String label = '',
  }) {
    setState(() {
      _errorText = null;
      _anchors.add(ScrollAnchor(
        id: 'anc_${_uuid.v4().substring(0, 8)}',
        timeSec: timeSec,
        pageNumber: pageNumber,
        scrollRatio: scrollRatio,
        label: label.trim(),
      ));
      _anchors.sort((a, b) => a.timeSec.compareTo(b.timeSec));
    });
  }

  void _addFromInputs() {
    final timeSec = parseAnchorTime(_timeCtrl.text);
    if (timeSec == null) {
      setState(() => _errorText = 'Bitte gültige Zeit (z. B. 01:15) eingeben.');
      return;
    }
    if (widget.isPdf) {
      final page = int.tryParse(_valueCtrl.text.trim());
      if (page == null || page < 1) {
        setState(() => _errorText = 'Bitte gültige Seitennummer (>= 1) eingeben.');
        return;
      }
      _addAnchor(
        timeSec: timeSec,
        pageNumber: page.clamp(1, widget.totalPdfPages > 0 ? widget.totalPdfPages : 999),
        label: _labelCtrl.text,
      );
    } else {
      final pct = double.tryParse(_valueCtrl.text.trim().replaceAll(',', '.'));
      if (pct == null || pct < 0 || pct > 100) {
        setState(() => _errorText = 'Bitte Position zwischen 0 und 100 % eingeben.');
        return;
      }
      _addAnchor(
        timeSec: timeSec,
        scrollRatio: (pct / 100.0).clamp(0.0, 1.0),
        label: _labelCtrl.text,
      );
    }
    _labelCtrl.clear();
  }

  @override
  Widget build(BuildContext context) {
    final canCaptureLive = widget.currentStagePlayerPosSec != null &&
        widget.currentStagePlayerPosSec! > 0;
    final filtered = widget.isPdf
        ? _anchors.where((a) => a.pageNumber != null).toList()
        : _anchors.where((a) => a.scrollRatio != null).toList();

    return AlertDialog(
      title: Row(
        children: [
          Icon(Icons.push_pin_outlined, color: StageColors.cyan),
          const SizedBox(width: 8),
          Flexible(
            child: Text(
              widget.isPdf
                  ? 'PDF-Seiten-Anker (StagePlayer-Sync)'
                  : 'AutoScroll-Anker (StagePlayer-Sync)',
              overflow: TextOverflow.ellipsis,
            ),
          ),
        ],
      ),
      content: SizedBox(
        width: (MediaQuery.sizeOf(context).width * 0.86).clamp(320.0, 520.0),
        child: SingleChildScrollView(
          child: Column(
            mainAxisSize: MainAxisSize.min,
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              Text(
                widget.isPdf
                    ? 'Springt bei aktiver StagePlayer-Wiedergabe exakt zur eingestellten Zeit auf die jeweilige PDF-Seite.'
                    : 'Steuert die Text-Scrollposition punktgenau anhand von Zeitmarken (linear dazwischen interpoliert).',
                style: TextStyle(fontSize: 12, color: StageColors.textMuted),
              ),
              if (canCaptureLive) ...[
                const SizedBox(height: 10),
                FilledButton.tonalIcon(
                  onPressed: () {
                    final pos = widget.currentStagePlayerPosSec!;
                    if (widget.isPdf) {
                      final pg = widget.currentPdfPage ?? 1;
                      _addAnchor(
                        timeSec: pos,
                        pageNumber: pg,
                        label: 'Seite $pg',
                      );
                    } else {
                      final ratio = (widget.currentScrollRatio ?? 0.0).clamp(0.0, 1.0);
                      _addAnchor(
                        timeSec: pos,
                        scrollRatio: ratio,
                        label: '${(ratio * 100).round()} %',
                      );
                    }
                  },
                  icon: const Icon(Icons.my_location, size: 16),
                  label: Text(
                    widget.isPdf
                        ? 'Aktuelle Position setzen (${formatAnchorTime(widget.currentStagePlayerPosSec!)} → Seite ${widget.currentPdfPage ?? 1})'
                        : 'Aktuelle Position setzen (${formatAnchorTime(widget.currentStagePlayerPosSec!)} → ${((widget.currentScrollRatio ?? 0) * 100).round()} %)',
                  ),
                ),
              ],
              const SizedBox(height: 12),
              Row(
                children: [
                  Expanded(
                    flex: 2,
                    child: TextField(
                      controller: _timeCtrl,
                      decoration: const InputDecoration(
                        labelText: 'Zeit (MM:SS)',
                        hintText: '01:15',
                      ),
                    ),
                  ),
                  const SizedBox(width: 8),
                  Expanded(
                    flex: 2,
                    child: TextField(
                      controller: _valueCtrl,
                      keyboardType: TextInputType.number,
                      decoration: InputDecoration(
                        labelText: widget.isPdf ? 'Seite' : 'Position (%)',
                        hintText: widget.isPdf ? '2' : '50',
                      ),
                    ),
                  ),
                  const SizedBox(width: 8),
                  Expanded(
                    flex: 3,
                    child: TextField(
                      controller: _labelCtrl,
                      decoration: const InputDecoration(
                        labelText: 'Label (opt.)',
                        hintText: 'Refrain / Solo',
                      ),
                    ),
                  ),
                  const SizedBox(width: 6),
                  IconButton.filled(
                    tooltip: 'Anker hinzufügen',
                    onPressed: _addFromInputs,
                    icon: const Icon(Icons.add),
                  ),
                ],
              ),
              if (_errorText != null) ...[
                const SizedBox(height: 6),
                Text(
                  _errorText!,
                  style: TextStyle(fontSize: 12, color: StageColors.red),
                ),
              ],
              const SizedBox(height: 12),
              if (filtered.isEmpty)
                Padding(
                  padding: const EdgeInsets.symmetric(vertical: 14),
                  child: Text(
                    'Noch keine Anker angelegt.',
                    textAlign: TextAlign.center,
                    style: TextStyle(color: StageColors.textMuted),
                  ),
                )
              else
                ...filtered.map(
                  (a) => Container(
                    margin: const EdgeInsets.only(bottom: 6),
                    padding: const EdgeInsets.symmetric(
                      horizontal: 10,
                      vertical: 6,
                    ),
                    decoration: BoxDecoration(
                      color: StageColors.bgMain,
                      borderRadius: BorderRadius.circular(8),
                      border: Border.all(color: StageColors.border),
                    ),
                    child: Row(
                      children: [
                        Container(
                          padding: const EdgeInsets.symmetric(
                            horizontal: 7,
                            vertical: 3,
                          ),
                          decoration: BoxDecoration(
                            color: StageColors.cyan.withValues(alpha: 0.16),
                            borderRadius: BorderRadius.circular(6),
                          ),
                          child: Text(
                            formatAnchorTime(a.timeSec),
                            style: TextStyle(
                              fontWeight: FontWeight.w800,
                              fontSize: 12,
                              color: StageColors.cyan,
                              fontFeatures: const [FontFeature.tabularFigures()],
                            ),
                          ),
                        ),
                        const SizedBox(width: 8),
                        Expanded(
                          child: Text(
                            [
                              if (widget.isPdf)
                                'Seite ${a.pageNumber}'
                              else
                                '${((a.scrollRatio ?? 0) * 100).round()} %',
                              if (a.label.isNotEmpty) a.label,
                            ].join(' • '),
                            overflow: TextOverflow.ellipsis,
                            style: const TextStyle(fontSize: 13),
                          ),
                        ),
                        IconButton(
                          tooltip: 'Anker löschen',
                          visualDensity: VisualDensity.compact,
                          icon: Icon(Icons.delete_outline,
                              size: 18, color: StageColors.red),
                          onPressed: () {
                            setState(() {
                              _anchors.removeWhere((x) => x.id == a.id);
                            });
                          },
                        ),
                      ],
                    ),
                  ),
                ),
            ],
          ),
        ),
      ),
      actions: [
        TextButton(
          onPressed: () => Navigator.pop(context),
          child: const Text('Abbrechen'),
        ),
        FilledButton(
          onPressed: () => Navigator.pop(context, _anchors),
          child: const Text('Übernehmen'),
        ),
      ],
    );
  }
}
