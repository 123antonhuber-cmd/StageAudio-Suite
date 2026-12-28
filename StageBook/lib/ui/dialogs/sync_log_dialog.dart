import 'package:flutter/material.dart';

import '../../services/cloud_sync_service.dart';
import '../theme/stage_theme.dart';

class SyncLogDialog extends StatelessWidget {
  const SyncLogDialog({
    super.key,
    required this.cloudSyncService,
  });

  final CloudSyncService cloudSyncService;

  String _formatDateTime(DateTime dt) {
    final l = dt.toLocal();
    return '${l.day.toString().padLeft(2, '0')}.${l.month.toString().padLeft(2, '0')}.${l.year} '
        '${l.hour.toString().padLeft(2, '0')}:${l.minute.toString().padLeft(2, '0')}:${l.second.toString().padLeft(2, '0')}';
  }

  Widget _buildProgressCard(SyncProgress progress) {
    final pct = progress.fraction != null
        ? '${(progress.fraction!.clamp(0.0, 1.0) * 100).round()} %'
        : null;
    return Container(
      margin: const EdgeInsets.only(bottom: 12),
      padding: const EdgeInsets.all(12),
      decoration: BoxDecoration(
        color: StageColors.bgMain,
        borderRadius: BorderRadius.circular(10),
        border: Border.all(color: StageColors.cyan.withValues(alpha: 0.6)),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Row(
            children: [
              SizedBox(
                width: 15,
                height: 15,
                child: CircularProgressIndicator(
                  strokeWidth: 2,
                  color: StageColors.cyan,
                ),
              ),
              const SizedBox(width: 8),
              Expanded(
                child: Text(
                  progress.phase,
                  style: TextStyle(
                    fontWeight: FontWeight.w700,
                    fontSize: 13,
                    color: StageColors.cyan,
                  ),
                ),
              ),
              if (pct != null)
                Text(
                  pct,
                  style: TextStyle(
                    fontWeight: FontWeight.w800,
                    fontSize: 12.5,
                    color: StageColors.cyan,
                    fontFeatures: const [FontFeature.tabularFigures()],
                  ),
                ),
            ],
          ),
          const SizedBox(height: 8),
          ClipRRect(
            borderRadius: BorderRadius.circular(6),
            child: LinearProgressIndicator(
              value: progress.fraction,
              minHeight: 7,
              backgroundColor: StageColors.bgElevated,
              valueColor: AlwaysStoppedAnimation<Color>(StageColors.cyan),
            ),
          ),
          if (progress.total > 0 || progress.detail.isNotEmpty) ...[
            const SizedBox(height: 6),
            Text(
              [
                if (progress.total > 0) '${progress.current}/${progress.total}',
                if (progress.detail.isNotEmpty) progress.detail,
              ].join(' • '),
              maxLines: 1,
              overflow: TextOverflow.ellipsis,
              style: TextStyle(fontSize: 11.5, color: StageColors.textMuted),
            ),
          ],
        ],
      ),
    );
  }

  Widget _buildBadge(String label, Color color) {
    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 6, vertical: 2),
      decoration: BoxDecoration(
        color: color.withValues(alpha: 0.16),
        borderRadius: BorderRadius.circular(6),
        border: Border.all(color: color.withValues(alpha: 0.4)),
      ),
      child: Text(
        label,
        style: TextStyle(
          fontSize: 10,
          fontWeight: FontWeight.w800,
          color: color,
        ),
      ),
    );
  }

  Widget _buildEntryTile(BuildContext context, SyncLogEntry entry) {
    final isLan = entry.source == 'lan';
    final statusColor = entry.success ? StageColors.green : StageColors.red;
    final hasCounts = entry.pulledRecords > 0 ||
        entry.pushedRecords > 0 ||
        entry.downloadedAssets > 0 ||
        entry.uploadedAssets > 0 ||
        entry.conflictsCreated > 0;

    final header = Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Row(
          children: [
            Icon(
              entry.success ? Icons.check_circle_outline : Icons.error_outline,
              size: 16,
              color: statusColor,
            ),
            const SizedBox(width: 6),
            _buildBadge(
              isLan ? 'WLAN' : 'CLOUD',
              isLan ? StageColors.amber : StageColors.cyan,
            ),
            const SizedBox(width: 8),
            Expanded(
              child: Text(
                _formatDateTime(entry.timestamp),
                style: TextStyle(
                  fontSize: 11.5,
                  color: StageColors.textMuted,
                  fontFeatures: const [FontFeature.tabularFigures()],
                ),
              ),
            ),
          ],
        ),
        const SizedBox(height: 5),
        Text(
          entry.summary,
          style: TextStyle(
            fontSize: 12.5,
            fontWeight: FontWeight.w600,
            color: StageColors.textPrimary,
          ),
        ),
        if (hasCounts) ...[
          const SizedBox(height: 5),
          Wrap(
            spacing: 6,
            runSpacing: 4,
            children: [
              if (entry.pulledRecords > 0)
                _buildBadge('↓ ${entry.pulledRecords} Einträge', StageColors.cyan),
              if (entry.pushedRecords > 0)
                _buildBadge('↑ ${entry.pushedRecords} Einträge', StageColors.green),
              if (entry.downloadedAssets > 0)
                _buildBadge('↓ ${entry.downloadedAssets} Dateien', StageColors.cyan),
              if (entry.uploadedAssets > 0)
                _buildBadge('↑ ${entry.uploadedAssets} Dateien', StageColors.green),
              if (entry.conflictsCreated > 0)
                _buildBadge(
                  '${entry.conflictsCreated} Konflikt(e)',
                  StageColors.amber,
                ),
            ],
          ),
        ],
      ],
    );

    if (entry.details.isEmpty) {
      return Container(
        margin: const EdgeInsets.only(bottom: 8),
        padding: const EdgeInsets.all(10),
        decoration: BoxDecoration(
          color: StageColors.bgMain,
          borderRadius: BorderRadius.circular(8),
          border: Border.all(
            color: entry.success
                ? StageColors.border
                : StageColors.red.withValues(alpha: 0.55),
          ),
        ),
        child: header,
      );
    }

    return Container(
      margin: const EdgeInsets.only(bottom: 8),
      decoration: BoxDecoration(
        color: StageColors.bgMain,
        borderRadius: BorderRadius.circular(8),
        border: Border.all(
          color: entry.success
              ? StageColors.border
              : StageColors.red.withValues(alpha: 0.55),
        ),
      ),
      child: Theme(
        data: Theme.of(context).copyWith(dividerColor: Colors.transparent),
        child: ExpansionTile(
          tilePadding: const EdgeInsets.symmetric(horizontal: 10, vertical: 4),
          childrenPadding: const EdgeInsets.fromLTRB(12, 0, 12, 10),
          title: header,
          subtitle: Padding(
            padding: const EdgeInsets.only(top: 4),
            child: Text(
              '${entry.details.length} Detail(s) anzeigen',
              style: TextStyle(fontSize: 11, color: StageColors.textMuted),
            ),
          ),
          children: [
            Container(
              width: double.infinity,
              padding: const EdgeInsets.all(8),
              decoration: BoxDecoration(
                color: StageColors.bgSurface,
                borderRadius: BorderRadius.circular(6),
                border: Border.all(color: StageColors.border),
              ),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: entry.details
                    .map(
                      (line) => Padding(
                        padding: const EdgeInsets.symmetric(vertical: 1.5),
                        child: Text(
                          '• $line',
                          style: TextStyle(
                            fontSize: 11.5,
                            color: line.startsWith('Fehler') ||
                                    line.startsWith('Warnung')
                                ? StageColors.amber
                                : StageColors.textPrimary,
                          ),
                        ),
                      ),
                    )
                    .toList(),
              ),
            ),
          ],
        ),
      ),
    );
  }

  Future<void> _confirmClear(BuildContext context) async {
    final ok = await showDialog<bool>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: const Text('Änderungsprotokoll leeren?'),
        content: const Text(
          'Alle gespeicherten Sync-Protokolleinträge auf diesem Gerät werden entfernt.',
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.pop(ctx, false),
            child: const Text('Abbrechen'),
          ),
          FilledButton(
            onPressed: () => Navigator.pop(ctx, true),
            style: FilledButton.styleFrom(backgroundColor: StageColors.red),
            child: const Text('Leeren'),
          ),
        ],
      ),
    );
    if (ok == true) {
      await cloudSyncService.clearHistory();
    }
  }

  @override
  Widget build(BuildContext context) {
    final size = MediaQuery.sizeOf(context);
    return ListenableBuilder(
      listenable: cloudSyncService,
      builder: (context, _) {
        final history = cloudSyncService.history;
        final progress = cloudSyncService.progress;

        return AlertDialog(
          title: Row(
            children: [
              Icon(Icons.history, color: StageColors.cyan),
              const SizedBox(width: 8),
              Flexible(
                child: Text(
                  'Sync-Änderungsprotokoll (${history.length})',
                  overflow: TextOverflow.ellipsis,
                ),
              ),
            ],
          ),
          content: SizedBox(
            width: (size.width * 0.88).clamp(340.0, 680.0),
            height: (size.height * 0.70).clamp(320.0, 560.0),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                if (cloudSyncService.isSyncing && progress != null)
                  _buildProgressCard(progress),
                Expanded(
                  child: history.isEmpty
                      ? Center(
                          child: Column(
                            mainAxisSize: MainAxisSize.min,
                            children: [
                              Icon(
                                Icons.sync_disabled,
                                size: 46,
                                color: StageColors.textMuted,
                              ),
                              const SizedBox(height: 10),
                              Text(
                                'Noch keine Sync-Einträge vorhanden.',
                                style: TextStyle(color: StageColors.textMuted),
                              ),
                            ],
                          ),
                        )
                      : ListView.builder(
                          itemCount: history.length,
                          itemBuilder: (ctx, i) =>
                              _buildEntryTile(ctx, history[i]),
                        ),
                ),
              ],
            ),
          ),
          actions: [
            if (history.isNotEmpty)
              TextButton.icon(
                onPressed: () => _confirmClear(context),
                icon: Icon(Icons.delete_sweep_outlined,
                    size: 17, color: StageColors.red),
                label: Text(
                  'Protokoll leeren',
                  style: TextStyle(color: StageColors.red),
                ),
              ),
            FilledButton(
              onPressed: () => Navigator.pop(context),
              child: const Text('Schließen'),
            ),
          ],
        );
      },
    );
  }
}
