import 'dart:math' as math;

import 'package:flutter/material.dart';
import 'package:uuid/uuid.dart';

import '../../models/stagebook_models.dart';

double _distanceToSegment(Offset p, Offset a, Offset b) {
  final ab = b - a;
  final abLenSq = ab.dx * ab.dx + ab.dy * ab.dy;
  if (abLenSq <= 1e-10) return (p - a).distance;
  final t = (((p.dx - a.dx) * ab.dx) + ((p.dy - a.dy) * ab.dy)) / abLenSq;
  final clamped = t.clamp(0.0, 1.0);
  final proj = Offset(a.dx + ab.dx * clamped, a.dy + ab.dy * clamped);
  return (p - proj).distance;
}

/// Finds the topmost annotation item hit by [normalizedPoint] (`0..1`),
/// or `-1` if nothing is within [threshold].
int findHitAnnotationIndex(
  List<VectorAnnotationItem> items,
  Offset normalizedPoint, {
  double threshold = 0.035,
}) {
  for (var i = items.length - 1; i >= 0; i--) {
    final item = items[i];
    if (item.type == 'text') {
      final hitRadius = math.max(threshold, item.fontScale * 2.4);
      final dx = (normalizedPoint.dx - item.x).abs();
      final dy = (normalizedPoint.dy - item.y).abs();
      if (dx <= hitRadius * 2.2 && dy <= hitRadius * 0.9) {
        return i;
      }
      continue;
    }

    final pts = item.points;
    if (pts.isEmpty) continue;
    final strokeTol = math.max(threshold, item.width * 1.4);
    if (pts.length == 1) {
      final p = Offset(pts[0][0], pts[0][1]);
      if ((normalizedPoint - p).distance <= strokeTol) return i;
      continue;
    }
    for (var j = 0; j < pts.length - 1; j++) {
      final a = Offset(pts[j][0], pts[j][1]);
      final b = Offset(pts[j + 1][0], pts[j + 1][1]);
      if (_distanceToSegment(normalizedPoint, a, b) <= strokeTol) {
        return i;
      }
    }
  }
  return -1;
}

class VectorAnnotationPainter extends CustomPainter {
  const VectorAnnotationPainter({
    required this.items,
    this.activeStroke,
  });

  final List<VectorAnnotationItem> items;
  final VectorAnnotationItem? activeStroke;

  void _paintItem(Canvas canvas, Size size, VectorAnnotationItem item) {
    final baseColor = Color(item.colorValue).withValues(
      alpha: item.opacity.clamp(0.05, 1.0),
    );
    if (item.type == 'text') {
      if (item.text.trim().isEmpty) return;
      final fontSize = (item.fontScale * size.shortestSide).clamp(11.0, 44.0);
      final tp = TextPainter(
        text: TextSpan(
          text: item.text,
          style: TextStyle(
            color: Color(item.colorValue),
            fontSize: fontSize,
            fontWeight: FontWeight.w700,
            height: 1.2,
          ),
        ),
        textDirection: TextDirection.ltr,
      )..layout(maxWidth: math.max(80.0, size.width * 0.72));

      final dx = (item.x * size.width).clamp(4.0, math.max(4.0, size.width - tp.width - 10));
      final dy = (item.y * size.height).clamp(4.0, math.max(4.0, size.height - tp.height - 8));
      final rect = RRect.fromRectAndRadius(
        Rect.fromLTWH(dx - 5, dy - 3, tp.width + 10, tp.height + 6),
        const Radius.circular(6),
      );
      canvas.drawRRect(
        rect,
        Paint()..color = const Color(0xCC10141C),
      );
      canvas.drawRRect(
        rect,
        Paint()
          ..color = Color(item.colorValue).withValues(alpha: 0.7)
          ..style = PaintingStyle.stroke
          ..strokeWidth = 1.2,
      );
      tp.paint(canvas, Offset(dx.toDouble(), dy.toDouble()));
      return;
    }

    final pts = item.points;
    if (pts.isEmpty) return;
    final strokeW = (item.width * size.shortestSide).clamp(1.5, 40.0);
    final paint = Paint()
      ..color = baseColor
      ..style = PaintingStyle.stroke
      ..strokeWidth = strokeW
      ..strokeCap = StrokeCap.round
      ..strokeJoin = StrokeJoin.round;

    if (pts.length == 1) {
      final dot = Offset(pts[0][0] * size.width, pts[0][1] * size.height);
      canvas.drawCircle(dot, strokeW / 2, Paint()..color = baseColor);
      return;
    }

    final path = Path()
      ..moveTo(pts[0][0] * size.width, pts[0][1] * size.height);
    for (var i = 1; i < pts.length; i++) {
      path.lineTo(pts[i][0] * size.width, pts[i][1] * size.height);
    }
    canvas.drawPath(path, paint);
  }

  @override
  void paint(Canvas canvas, Size size) {
    for (final item in items) {
      _paintItem(canvas, size, item);
    }
    if (activeStroke != null) {
      _paintItem(canvas, size, activeStroke!);
    }
  }

  @override
  bool shouldRepaint(covariant VectorAnnotationPainter oldDelegate) {
    return oldDelegate.items != items || oldDelegate.activeStroke != activeStroke;
  }
}

class VectorAnnotationCanvas extends StatefulWidget {
  const VectorAnnotationCanvas({
    super.key,
    required this.items,
    required this.editEnabled,
    required this.activeTool,
    required this.activeColor,
    required this.activeStrokeWidth,
    required this.onChanged,
    this.onRequestText,
  });

  final List<VectorAnnotationItem> items;
  final bool editEnabled;
  final AnnotationTool activeTool;
  final Color activeColor;
  final double activeStrokeWidth;
  final ValueChanged<List<VectorAnnotationItem>> onChanged;
  final Future<String?> Function(String? initialText)? onRequestText;

  @override
  State<VectorAnnotationCanvas> createState() => _VectorAnnotationCanvasState();
}

class _VectorAnnotationCanvasState extends State<VectorAnnotationCanvas> {
  final _uuid = const Uuid();
  VectorAnnotationItem? _activeStroke;
  List<VectorAnnotationItem>? _pendingErasedItems;

  Offset _normalize(Offset local, Size size) {
    final nx = (local.dx / math.max(1.0, size.width)).clamp(0.0, 1.0);
    final ny = (local.dy / math.max(1.0, size.height)).clamp(0.0, 1.0);
    return Offset(nx, ny);
  }

  void _eraseAt(Offset norm, {bool emitImmediately = true}) {
    final base = _pendingErasedItems ?? widget.items;
    final hit = findHitAnnotationIndex(base, norm);
    if (hit < 0) return;
    final updated = base.map((e) => e.copy()).toList()..removeAt(hit);
    _pendingErasedItems = updated;
    if (emitImmediately) {
      widget.onChanged(updated);
    } else {
      setState(() {});
    }
  }

  @override
  Widget build(BuildContext context) {
    final painted = CustomPaint(
      painter: VectorAnnotationPainter(
        items: _pendingErasedItems ?? widget.items,
        activeStroke: _activeStroke,
      ),
      child: const SizedBox.expand(),
    );

    if (!widget.editEnabled) {
      return IgnorePointer(child: painted);
    }

    return LayoutBuilder(
      builder: (ctx, constraints) {
        final size = Size(constraints.maxWidth, constraints.maxHeight);
        return GestureDetector(
          behavior: HitTestBehavior.opaque,
          onTapUp: (details) async {
            final norm = _normalize(details.localPosition, size);
            if (widget.activeTool == AnnotationTool.eraser) {
              _eraseAt(norm, emitImmediately: true);
              _pendingErasedItems = null;
              return;
            }
            if (widget.activeTool == AnnotationTool.text) {
              final hit = findHitAnnotationIndex(widget.items, norm);
              if (hit >= 0 && widget.items[hit].type == 'text') {
                final existing = widget.items[hit];
                final edited = await widget.onRequestText?.call(existing.text);
                if (edited == null) return;
                final updated = widget.items.map((e) => e.copy()).toList();
                if (edited.trim().isEmpty) {
                  updated.removeAt(hit);
                } else {
                  updated[hit].text = edited.trim();
                }
                widget.onChanged(updated);
              } else {
                final text = await widget.onRequestText?.call(null);
                if (text == null || text.trim().isEmpty) return;
                final updated = [
                  ...widget.items.map((e) => e.copy()),
                  VectorAnnotationItem(
                    id: 'ann_${_uuid.v4().substring(0, 8)}',
                    type: 'text',
                    tool: 'text',
                    colorValue: widget.activeColor.toARGB32(),
                    opacity: 1.0,
                    x: norm.dx,
                    y: norm.dy,
                    text: text.trim(),
                  ),
                ];
                widget.onChanged(updated);
              }
            }
          },
          onPanStart: (details) {
            final norm = _normalize(details.localPosition, size);
            if (widget.activeTool == AnnotationTool.eraser) {
              _pendingErasedItems = widget.items.map((e) => e.copy()).toList();
              _eraseAt(norm, emitImmediately: false);
              return;
            }
            if (widget.activeTool == AnnotationTool.text) return;

            final isHighlighter =
                widget.activeTool == AnnotationTool.highlighter;
            setState(() {
              _activeStroke = VectorAnnotationItem(
                id: 'ann_${_uuid.v4().substring(0, 8)}',
                type: 'stroke',
                tool: isHighlighter ? 'highlighter' : 'pen',
                colorValue: widget.activeColor.toARGB32(),
                opacity: isHighlighter ? 0.38 : 1.0,
                width: isHighlighter ? 0.024 : widget.activeStrokeWidth,
                points: [
                  [norm.dx, norm.dy],
                ],
              );
            });
          },
          onPanUpdate: (details) {
            final norm = _normalize(details.localPosition, size);
            if (widget.activeTool == AnnotationTool.eraser) {
              _eraseAt(norm, emitImmediately: false);
              return;
            }
            final active = _activeStroke;
            if (active == null) return;
            final last = active.points.last;
            final dist = (Offset(last[0], last[1]) - norm).distance;
            if (dist < 0.0025) return;
            setState(() {
              active.points.add([norm.dx, norm.dy]);
            });
          },
          onPanEnd: (_) {
            if (widget.activeTool == AnnotationTool.eraser) {
              final next = _pendingErasedItems;
              _pendingErasedItems = null;
              if (next != null && next.length != widget.items.length) {
                widget.onChanged(next);
              }
              return;
            }
            final finished = _activeStroke;
            if (finished == null) return;
            setState(() => _activeStroke = null);
            final updated = [
              ...widget.items.map((e) => e.copy()),
              finished,
            ];
            widget.onChanged(updated);
          },
          child: painted,
        );
      },
    );
  }
}
