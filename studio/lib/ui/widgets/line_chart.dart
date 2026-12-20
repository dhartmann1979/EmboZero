// Schlanker Liniengraph für die Hardware-Statistik: eine y-Achse, dünne Linien, dezentes Raster,
// Fadenkreuz mit Werten beim Überfahren, Legende ab zwei Reihen.

import 'dart:math' as math;

import 'package:material_ui/material_ui.dart';

import '../../theme/n8_theme.dart';

class ChartSeries {
  final String name;
  final Color color;
  final List<double?> values;
  const ChartSeries(this.name, this.color, this.values);
}

class LineChart extends StatefulWidget {
  final List<ChartSeries> series;
  /// Feste Skala (z. B. 0–100 %); null = aus den Daten.
  final double? min, max;
  final String unit;
  final int decimals;
  /// Sekunden zwischen zwei Punkten (für die Zeitachse).
  final double step;
  final double height;
  /// Kleinste dargestellte Spanne bei automatischer Skala (z. B. 2 °C), damit Rauschen nicht riesig wirkt.
  final double minSpan;
  const LineChart({
    super.key,
    required this.series,
    this.min,
    this.max,
    this.unit = '',
    this.decimals = 0,
    this.step = 1,
    this.height = 150,
    this.minSpan = 0,
  });
  @override
  State<LineChart> createState() => _LineChartState();
}

class _LineChartState extends State<LineChart> {
  double? _hoverX;

  @override
  Widget build(BuildContext context) {
    final l = N8Scope.of(context);
    final multi = widget.series.length > 1;
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        if (multi)
          Padding(
            padding: const EdgeInsets.only(bottom: 8),
            child: Wrap(
              spacing: 14,
              children: [
                for (final s in widget.series)
                  Row(
                    mainAxisSize: MainAxisSize.min,
                    children: [
                      Container(width: 14, height: 3, decoration: BoxDecoration(color: s.color, borderRadius: BorderRadius.circular(2))),
                      const SizedBox(width: 6),
                      Text(s.name, style: TextStyle(color: l.textDim, fontSize: 12)),
                    ],
                  ),
              ],
            ),
          ),
        SizedBox(
          height: widget.height,
          child: MouseRegion(
            onHover: (e) => setState(() => _hoverX = e.localPosition.dx),
            onExit: (_) => setState(() => _hoverX = null),
            child: GestureDetector(
              onHorizontalDragUpdate: (e) => setState(() => _hoverX = e.localPosition.dx),
              onHorizontalDragEnd: (_) => setState(() => _hoverX = null),
              child: CustomPaint(
                size: Size.infinite,
                painter: _ChartPainter(widget, l, _hoverX),
              ),
            ),
          ),
        ),
      ],
    );
  }
}

class _ChartPainter extends CustomPainter {
  final LineChart w;
  final N8Look l;
  final double? hoverX;
  _ChartPainter(this.w, this.l, this.hoverX);

  static const _left = 44.0, _bottom = 18.0, _top = 6.0, _right = 8.0;

  String _fmt(double v) => '${v.toStringAsFixed(w.decimals)}${w.unit}';

  TextPainter _text(String s, Color c, {double size = 10.5, FontWeight weight = FontWeight.w500}) =>
      TextPainter(text: TextSpan(text: s, style: TextStyle(color: c, fontSize: size, fontFamily: n8Mono, fontWeight: weight)),
          textDirection: TextDirection.ltr)
        ..layout();

  @override
  void paint(Canvas canvas, Size size) {
    final n = w.series.fold<int>(0, (m, s) => math.max(m, s.values.length));
    final vals = [for (final s in w.series) ...s.values.whereType<double>()];
    var lo = w.min ?? (vals.isEmpty ? 0 : vals.reduce(math.min));
    var hi = w.max ?? (vals.isEmpty ? 1 : vals.reduce(math.max));
    if (hi - lo < w.minSpan) {
      final mid = (hi + lo) / 2;
      lo = w.min ?? mid - w.minSpan / 2;
      hi = w.max ?? mid + w.minSpan / 2;
    }
    if (w.min == null || w.max == null) {
      final pad = (hi - lo).abs() < 1e-9 ? (hi.abs() * .1 + 1) : (hi - lo) * .15;
      if (w.min == null) lo -= pad;
      if (w.max == null) hi += pad;
    }
    final plot = Rect.fromLTRB(_left, _top, size.width - _right, size.height - _bottom);
    final grid = Paint()
      ..color = l.textDim.withValues(alpha: .14)
      ..strokeWidth = 1;
    for (var g = 0; g <= 3; g++) {
      final y = plot.bottom - plot.height * g / 3;
      canvas.drawLine(Offset(plot.left, y), Offset(plot.right, y), grid);
      final tp = _text(_fmt(lo + (hi - lo) * g / 3), l.textFaint);
      tp.paint(canvas, Offset(plot.left - tp.width - 6, y - tp.height / 2));
    }
    // Zeitachse: Dauer des sichtbaren Verlaufs
    final span = (math.max(n - 1, 1) * w.step).round();
    final left = _text(span >= 60 ? '−${(span / 60).toStringAsFixed(span % 60 == 0 ? 0 : 1)} min' : '−$span s', l.textFaint);
    left.paint(canvas, Offset(plot.left, plot.bottom + 4));
    final now = _text('jetzt', l.textFaint);
    now.paint(canvas, Offset(plot.right - now.width, plot.bottom + 4));
    if (n == 0) {
      final tp = _text('Noch keine Werte', l.textDim, size: 12);
      tp.paint(canvas, plot.center - Offset(tp.width / 2, tp.height / 2));
      return;
    }

    double xOf(int i) => n <= 1 ? plot.right : plot.left + plot.width * i / (n - 1);
    double yOf(double v) => plot.bottom - plot.height * ((v - lo) / (hi - lo)).clamp(0.0, 1.0);

    for (final s in w.series) {
      final off = n - s.values.length;
      final path = Path();
      var open = false;
      for (var i = 0; i < s.values.length; i++) {
        final v = s.values[i];
        if (v == null) {
          open = false;
          continue;
        }
        final p = Offset(xOf(i + off), yOf(v));
        open ? path.lineTo(p.dx, p.dy) : path.moveTo(p.dx, p.dy);
        open = true;
      }
      if (w.series.length == 1) {
        // leichte Fläche unter einer einzelnen Linie
        final fill = Path.from(path)
          ..lineTo(plot.right, plot.bottom)
          ..lineTo(xOf(off + s.values.indexWhere((v) => v != null).clamp(0, s.values.length)), plot.bottom)
          ..close();
        canvas.drawPath(
          fill,
          Paint()
            ..shader = LinearGradient(
              begin: Alignment.topCenter,
              end: Alignment.bottomCenter,
              colors: [s.color.withValues(alpha: .22), s.color.withValues(alpha: 0)],
            ).createShader(plot),
        );
      }
      canvas.drawPath(
        path,
        Paint()
          ..color = s.color
          ..strokeWidth = 2
          ..style = PaintingStyle.stroke
          ..strokeJoin = StrokeJoin.round
          ..strokeCap = StrokeCap.round,
      );
    }

    // Fadenkreuz mit Werten
    final hx = hoverX;
    if (hx != null && hx >= plot.left && hx <= plot.right) {
      final i = n <= 1 ? 0 : ((hx - plot.left) / plot.width * (n - 1)).round().clamp(0, n - 1);
      final x = xOf(i);
      canvas.drawLine(Offset(x, plot.top), Offset(x, plot.bottom), Paint()..color = l.textDim.withValues(alpha: .5));
      final lines = <(Color, String)>[];
      for (final s in w.series) {
        final j = i - (n - s.values.length);
        final v = j >= 0 && j < s.values.length ? s.values[j] : null;
        if (v == null) continue;
        canvas.drawCircle(Offset(x, yOf(v)), 4.5, Paint()..color = l.preset.background);
        canvas.drawCircle(Offset(x, yOf(v)), 3.5, Paint()..color = s.color);
        lines.add((s.color, '${w.series.length > 1 ? '${s.name} ' : ''}${_fmt(v)}'));
      }
      final ago = ((n - 1 - i) * w.step).round();
      lines.insert(0, (l.textDim, ago == 0 ? 'jetzt' : 'vor $ago s'));
      final tps = [for (final (c, t) in lines) _text(t, c == l.textDim ? l.textDim : l.text, size: 11.5, weight: FontWeight.w600)];
      final bw = tps.fold<double>(0, (m, t) => math.max(m, t.width)) + 26;
      final bh = tps.fold<double>(0, (m, t) => m + t.height + 2) + 10;
      var bx = x + 10;
      if (bx + bw > size.width) bx = x - 10 - bw;
      final box = RRect.fromRectAndRadius(Rect.fromLTWH(bx, plot.top + 2, bw, bh), const Radius.circular(8));
      canvas.drawRRect(box, Paint()..color = l.popupBg);
      canvas.drawRRect(box, Paint()
        ..color = l.glassBorder
        ..style = PaintingStyle.stroke);
      var ty = plot.top + 7;
      for (var k = 0; k < tps.length; k++) {
        if (k > 0) canvas.drawCircle(Offset(bx + 10, ty + tps[k].height / 2), 3.5, Paint()..color = lines[k].$1);
        tps[k].paint(canvas, Offset(bx + (k > 0 ? 18 : 8), ty));
        ty += tps[k].height + 2;
      }
    }
  }

  @override
  bool shouldRepaint(_ChartPainter old) => true;
}
