// Bausteine im Look des LilyGo T-Embed: Gehäuse mit Display, Drehrad mit LED-Ring, LED-Ring-Anzeige.

import 'dart:math' as math;

import 'package:flutter/gestures.dart';
import 'package:material_ui/material_ui.dart';

import '../../theme/n8_theme.dart';

/// Ring aus den 8 LEDs (wie der WS2812-Ring um das Drehrad). [value] 0…1, null = läuft (dreht sich).
class LedRing extends StatefulWidget {
  final double? value;
  final double size;
  final String label, sub;
  final int leds;
  final Color? color;
  const LedRing({super.key, this.value, this.size = 120, this.label = '', this.sub = '', this.leds = 8, this.color});
  @override
  State<LedRing> createState() => _LedRingState();
}

class _LedRingState extends State<LedRing> with SingleTickerProviderStateMixin {
  late final AnimationController _spin = AnimationController(vsync: this, duration: const Duration(milliseconds: 1400));

  @override
  void initState() {
    super.initState();
    if (widget.value == null) _spin.repeat();
  }

  @override
  void didUpdateWidget(LedRing old) {
    super.didUpdateWidget(old);
    if (widget.value == null && !_spin.isAnimating) _spin.repeat();
    if (widget.value != null && _spin.isAnimating) _spin.stop();
  }

  @override
  void dispose() {
    _spin.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final l = N8Scope.of(context);
    final s = widget.size;
    return SizedBox(
      width: s,
      height: s,
      child: AnimatedBuilder(
        animation: _spin,
        builder: (_, _) => CustomPaint(
          painter: _RingPainter(
            widget.value,
            _spin.value,
            widget.leds,
            widget.color ?? l.accent,
            l.light ? Colors.black.withValues(alpha: .08) : Colors.white.withValues(alpha: .07),
          ),
          child: Center(
            child: Column(
              mainAxisSize: MainAxisSize.min,
              children: [
                if (widget.label.isNotEmpty)
                  Text(
                    widget.label,
                    style: TextStyle(color: l.text, fontWeight: FontWeight.w700, fontSize: s / 5.4, height: 1.05),
                  ),
                if (widget.sub.isNotEmpty)
                  Text(
                    widget.sub,
                    style: TextStyle(
                      color: l.textDim,
                      fontFamily: n8Mono,
                      fontSize: math.max(9, s / 12.5),
                      letterSpacing: 1,
                    ),
                  ),
              ],
            ),
          ),
        ),
      ),
    );
  }
}

class _RingPainter extends CustomPainter {
  final double? value;
  final double phase;
  final int n;
  final Color on, off;
  _RingPainter(this.value, this.phase, this.n, this.on, this.off);

  @override
  void paint(Canvas canvas, Size size) {
    final c = size.center(Offset.zero);
    final dot = size.width / (n <= 8 ? 20 : 30) + 1.5;
    final r = size.width / 2 - dot - 2;
    final glow = Paint()..maskFilter = const MaskFilter.blur(BlurStyle.normal, 4);
    for (var i = 0; i < n; i++) {
      final a = i / n * 2 * math.pi - math.pi / 2;
      final p = c + Offset(math.cos(a), math.sin(a)) * r;
      double level; // 0…1 Helligkeit
      final v = value;
      if (v == null) {
        final d = ((i / n) - phase) % 1.0;
        level = d < .35 ? 1 - d / .35 : 0;
      } else {
        level = (v.clamp(0.0, 1.0) * n - i).clamp(0.0, 1.0).toDouble(); // letzte LED gedimmt = Zwischenwert
      }
      if (level > 0) {
        canvas.drawCircle(p, dot * 1.6, glow..color = on.withValues(alpha: .45 * level));
        canvas.drawCircle(p, dot, Paint()..color = Color.lerp(off, on, level)!);
      } else {
        canvas.drawCircle(p, dot, Paint()..color = off);
      }
    }
  }

  @override
  bool shouldRepaint(_RingPainter o) => o.value != value || o.phase != phase || o.on != on || o.off != off;
}

/// Gebürstete Gehäuse-Oberfläche (dunkles Aluminium) – Grundlage für Karten und Leisten.
BoxDecoration brushed(N8Look l, {double radius = 18}) => BoxDecoration(
  borderRadius: BorderRadius.circular(radius),
  gradient: LinearGradient(
    begin: Alignment.topCenter,
    end: Alignment.bottomCenter,
    colors: l.light
        ? [Colors.white.withValues(alpha: .86), Colors.white.withValues(alpha: .70)]
        : [l.surface(.085), l.surface(.045)],
  ),
  border: Border.all(color: l.light ? const Color(0x1A000000) : l.surface(.16)),
  boxShadow: [
    BoxShadow(
      color: Colors.black.withValues(alpha: l.light ? .06 : .45),
      blurRadius: 28,
      offset: const Offset(0, 10),
    ),
  ],
);

/// Der T-Embed als Gehäuse: links das Display ([screen], 2:1), rechts das Drehrad mit LED-Ring.
/// Drehrad: Mausrad/Wischen = hoch/runter, Tippen = OK, lange drücken = langes OK.
/// Live-Bild groß mit dem Drehrad daneben (ohne gezeichnetes Gehäuse: das Bild selbst steht im Mittelpunkt).
class TEmbedBody extends StatefulWidget {
  final Widget screen;
  final void Function(String key, {bool long})? onKey;
  final double width;
  /// Farbe des echten LED-Rings (aus dem Gerät gelesen). null = unbekannt (Akzentfarben),
  /// voll transparent = Ring am Gerät aus.
  final Color? ledColor;
  const TEmbedBody({super.key, required this.screen, this.onKey, this.width = 560, this.ledColor});
  @override
  State<TEmbedBody> createState() => _TEmbedBodyState();
}

class _TEmbedBodyState extends State<TEmbedBody> {
  double _angle = 0;
  double _drag = 0;
  bool _pressed = false;

  void _turn(int dir) {
    setState(() => _angle += dir * math.pi / 10);
    widget.onKey?.call(dir > 0 ? 'down' : 'up', long: false);
  }

  @override
  Widget build(BuildContext context) {
    final l = N8Scope.of(context);
    final w = widget.width;
    final knob = (w * .24).clamp(86.0, 140.0);
    return SizedBox(
      width: w,
      child: Row(
        crossAxisAlignment: CrossAxisAlignment.center,
        children: [
          Expanded(
            child: Container(
              padding: const EdgeInsets.all(6),
              decoration: BoxDecoration(
                color: const Color(0xFF050505),
                borderRadius: BorderRadius.circular(12),
                border: Border.all(color: l.glassBorder),
                boxShadow: [BoxShadow(color: l.accent.withValues(alpha: .22), blurRadius: 34)],
              ),
              child: ClipRRect(borderRadius: BorderRadius.circular(6), child: widget.screen),
            ),
          ),
          SizedBox(width: (w * .05).clamp(14.0, 28.0)),
          // Drehrad
          Listener(
            onPointerSignal: (e) {
              if (e is PointerScrollEvent && e.scrollDelta.dy != 0) _turn(e.scrollDelta.dy > 0 ? 1 : -1);
            },
            child: GestureDetector(
              onTapDown: (_) => setState(() => _pressed = true),
              onTapCancel: () => setState(() => _pressed = false),
              onTapUp: (_) {
                setState(() => _pressed = false);
                widget.onKey?.call('ok', long: false);
              },
              onLongPress: () => widget.onKey?.call('ok', long: true),
              onVerticalDragUpdate: (d) {
                _drag += d.delta.dy;
                if (_drag.abs() > 18) {
                  _turn(_drag > 0 ? 1 : -1);
                  _drag = 0;
                }
              },
              child: MouseRegion(
                cursor: SystemMouseCursors.click,
                child: AnimatedScale(
                  scale: _pressed ? .95 : 1,
                  duration: const Duration(milliseconds: 90),
                  child: CustomPaint(
                    // Der echte T-Embed hat 8 RGB-LEDs (WS2812) im Ring ums Drehrad – genau die zeigen wir.
                    painter: _KnobLedsPainter(
                      _angle,
                      widget.ledColor ?? l.accent,
                      widget.ledColor ?? l.accent2,
                      off: widget.ledColor != null && widget.ledColor!.a == 0,
                    ),
                    child: Container(
                    width: knob,
                    height: knob,
                    padding: EdgeInsets.all(knob * .13),
                    child: Transform.rotate(
                      angle: _angle,
                      child: Container(
                        decoration: const BoxDecoration(
                          shape: BoxShape.circle,
                          gradient: SweepGradient(
                            colors: [
                              Color(0xFF1C1916),
                              Color(0xFF0E0C0B),
                              Color(0xFF1C1916),
                              Color(0xFF0E0C0B),
                              Color(0xFF1C1916),
                            ],
                          ),
                        ),
                        child: Stack(
                          alignment: Alignment.center,
                          children: [
                            // Markierung zeigt die Drehung
                            Align(
                              alignment: const Alignment(0, -.82),
                              child: Container(
                                width: 4,
                                height: knob * .1,
                                decoration: BoxDecoration(
                                  color: l.accent2.withValues(alpha: .8),
                                  borderRadius: BorderRadius.circular(2),
                                ),
                              ),
                            ),
                            Container(
                              width: knob * .52,
                              height: knob * .52,
                              decoration: BoxDecoration(
                                shape: BoxShape.circle,
                                gradient: const RadialGradient(
                                  center: Alignment(-.3, -.4),
                                  colors: [Color(0xFF3A332D), Color(0xFF0F0D0C)],
                                ),
                                border: Border.all(color: const Color(0xFF3A2F26)),
                              ),
                              alignment: Alignment.center,
                              child: Transform.rotate(
                                angle: -_angle,
                                child: Text(
                                  'OK',
                                  style: TextStyle(color: l.accent2, fontWeight: FontWeight.w700, fontSize: knob * .13),
                                ),
                              ),
                            ),
                          ],
                        ),
                      ),
                    ),
                  ),
                  ),
                ),
              ),
            ),
          ),
        ],
      ),
    );
  }
}

/// Ring mit den 8 RGB-LEDs um das Drehrad. Die LED in Drehrichtung leuchtet am hellsten.
class _KnobLedsPainter extends CustomPainter {
  final double angle;
  final Color a, b;
  final bool off;
  _KnobLedsPainter(this.angle, this.a, this.b, {this.off = false});

  static const leds = 8;

  @override
  void paint(Canvas canvas, Size size) {
    final c = size.center(Offset.zero);
    final r = size.shortestSide / 2;
    // dunkler Lichtleiter-Ring
    canvas.drawCircle(c, r * .94, Paint()..color = const Color(0xFF0C0B0A));
    canvas.drawCircle(
      c,
      r * .94,
      Paint()
        ..style = PaintingStyle.stroke
        ..strokeWidth = 1
        ..color = const Color(0xFF2A2622),
    );
    final lr = r * .08;
    final pos = ((angle / (2 * math.pi)) * leds) % leds;
    for (var i = 0; i < leds; i++) {
      final t = -math.pi / 2 + i * 2 * math.pi / leds;
      final p = c + Offset(math.cos(t), math.sin(t)) * (r * .8);
      if (off) {
        // Ring am Gerät aus: nur die dunklen LEDs
        canvas.drawCircle(p, lr, Paint()..color = const Color(0xFF2A2622));
        continue;
      }
      var d = (i - pos).abs();
      d = math.min(d, leds - d);
      final k = (1 - d / 2.5).clamp(0.0, 1.0);
      final col = Color.lerp(a, b, i / (leds - 1))!;
      final lit = Color.lerp(col.withValues(alpha: .35), Colors.white, k * .35)!.withValues(alpha: .45 + .55 * k);
      canvas.drawCircle(p, lr * 2.6, Paint()
        ..color = col.withValues(alpha: .10 + .30 * k)
        ..maskFilter = MaskFilter.blur(BlurStyle.normal, lr * 1.6));
      canvas.drawCircle(p, lr, Paint()..color = lit);
    }
  }

  @override
  bool shouldRepaint(_KnobLedsPainter o) => o.angle != angle || o.a != a || o.b != b || o.off != off;
}
