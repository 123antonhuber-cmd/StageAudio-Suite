import '../models/stagebook_models.dart';

/// Formats seconds as `MM:SS`.
String formatAnchorTime(double seconds) {
  final safe = seconds.isFinite && seconds > 0 ? seconds.floor() : 0;
  final m = safe ~/ 60;
  final s = safe % 60;
  return '${m.toString().padLeft(2, '0')}:${s.toString().padLeft(2, '0')}';
}

/// Parses `MM:SS` or raw seconds into a non-negative double, or `null` if invalid.
double? parseAnchorTime(String raw) {
  final t = raw.trim();
  if (t.isEmpty) return null;
  if (t.contains(':')) {
    final parts = t.split(':');
    if (parts.length != 2) return null;
    final m = int.tryParse(parts[0].trim());
    final s = double.tryParse(parts[1].trim().replaceAll(',', '.'));
    if (m == null || s == null || m < 0 || s < 0) return null;
    return m * 60.0 + s;
  }
  final val = double.tryParse(t.replaceAll(',', '.'));
  if (val == null || val < 0) return null;
  return val;
}

/// Computes normalized scroll ratio (`0.0..1.0`) for reflow text autoscroll.
/// Uses piecewise linear interpolation through sorted `scrollRatio` anchors
/// (from `(delaySec, 0.0)` to `(totalDurationSec, 1.0)`), or standard linear
/// fallback when no scroll anchors are defined.
double computeAnchoredScrollRatio({
  required double currentTimeSec,
  required double totalDurationSec,
  required double delaySec,
  required List<ScrollAnchor> anchors,
}) {
  final safeTotal = totalDurationSec > 1.0 ? totalDurationSec : 1.0;
  final safeDelay = delaySec.clamp(0.0, safeTotal - 0.5);

  final points = anchors
      .where((a) => a.scrollRatio != null)
      .map((a) => (
            t: a.timeSec.clamp(0.0, safeTotal),
            r: a.scrollRatio!.clamp(0.0, 1.0),
          ))
      .toList()
    ..sort((a, b) => a.t.compareTo(b.t));

  if (points.isEmpty) {
    final effectivePos = (currentTimeSec - safeDelay).clamp(0.0, safeTotal);
    final effectiveSpan = (safeTotal - safeDelay).clamp(1.0, safeTotal);
    return (effectivePos / effectiveSpan).clamp(0.0, 1.0);
  }

  final curve = <({double t, double r})>[
    (t: safeDelay, r: 0.0),
    ...points.where((p) => p.t > safeDelay && p.t < safeTotal),
    (t: safeTotal, r: 1.0),
  ];

  // If the user explicitly placed an anchor at or before safeDelay, honor it.
  if (points.first.t <= safeDelay && currentTimeSec <= points.first.t) {
    return points.first.r;
  }

  if (currentTimeSec <= curve.first.t) return curve.first.r;
  if (currentTimeSec >= curve.last.t) return curve.last.r;

  for (var i = 0; i < curve.length - 1; i++) {
    final a = curve[i];
    final b = curve[i + 1];
    if (currentTimeSec >= a.t && currentTimeSec <= b.t) {
      final span = b.t - a.t;
      if (span <= 0.0001) return b.r;
      final frac = (currentTimeSec - a.t) / span;
      return (a.r + (b.r - a.r) * frac).clamp(0.0, 1.0);
    }
  }
  return curve.last.r;
}

/// Returns the target 1-based PDF page from the last `ScrollAnchor` whose
/// `timeSec <= currentTimeSec`, or `null` if no PDF page anchor has been reached.
int? computeAnchoredPdfPage({
  required double currentTimeSec,
  required List<ScrollAnchor> anchors,
}) {
  final pageAnchors = anchors
      .where((a) => a.pageNumber != null && a.pageNumber! >= 1)
      .toList()
    ..sort((a, b) => a.timeSec.compareTo(b.timeSec));
  if (pageAnchors.isEmpty) return null;

  int? matched;
  for (final a in pageAnchors) {
    if (a.timeSec <= currentTimeSec) {
      matched = a.pageNumber;
    } else {
      break;
    }
  }
  return matched;
}
