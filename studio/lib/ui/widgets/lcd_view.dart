// Live-Bild des Geräts: 128×64 mono im Stil des T-Embed-Displays (Pixel auf Bernstein)
// oder, mit HD-Firmware, das Farbbild des Displays (320×170).

import 'dart:ui' as ui;

import 'package:flutter/foundation.dart';
import 'package:material_ui/material_ui.dart';

import '../../device/device.dart';
import '../../device/hd_screen.dart';
import '../../theme/n8_theme.dart';

const lcdOn = Color(0xFF1A0E02);

class LcdPainter extends CustomPainter {
  final Uint8List? frame;
  final Color bg, fg;
  LcdPainter(this.frame, this.bg, this.fg);

  @override
  void paint(Canvas canvas, Size size) {
    canvas.drawRect(Offset.zero & size, Paint()..color = bg);
    final f = frame;
    if (f == null || HdScreen.isHd(f)) return;
    final px = size.width / 128, py = size.height / 64;
    final paint = Paint()..color = fg;
    final rows = frameToRows(f);
    for (var y = 0; y < 64; y++) {
      final r = rows[y];
      var x = 0;
      while (x < 128) {
        if (!r[x]) {
          x++;
          continue;
        }
        final start = x;
        while (x < 128 && r[x]) {
          x++;
        }
        canvas.drawRect(Rect.fromLTWH(start * px, y * py, (x - start) * px + .25, py + .25), paint);
      }
    }
  }

  @override
  bool shouldRepaint(LcdPainter old) => old.frame != frame || old.bg != bg || old.fg != fg;
}

class LcdView extends StatelessWidget {
  final ValueListenable<Uint8List?> frame;
  /// Farbbild des Displays; ist es da, wird es statt des Mono-Bildes gezeigt.
  final ValueListenable<ui.Image?>? hd;
  final String? placeholder;
  /// Ohne eigenen Rahmen (z. B. im gezeichneten Gehäuse).
  final bool bare;
  const LcdView({super.key, required this.frame, this.hd, this.placeholder, this.bare = false});

  Widget _screen(Uint8List? f, Color bg) {
    final mono = CustomPaint(painter: LcdPainter(f, bg, lcdOn));
    final h = hd;
    if (h == null) return mono;
    return ValueListenableBuilder<ui.Image?>(
      valueListenable: h,
      builder: (_, img, _) => img == null
          ? mono
          : ColoredBox(
              color: Colors.black,
              child: RawImage(image: img, fit: BoxFit.contain, filterQuality: FilterQuality.medium),
            ),
    );
  }

  @override
  Widget build(BuildContext context) {
    final l = N8Scope.of(context);
    final bg = l.accent;
    final lcd = AspectRatio(
      aspectRatio: 2,
      child: ValueListenableBuilder<Uint8List?>(
        valueListenable: frame,
        builder: (_, f, _) => Stack(
          fit: StackFit.expand,
          children: [
            _screen(f, bg),
            if (f == null && placeholder != null)
              Center(
                child: Text(
                  placeholder!,
                  textAlign: TextAlign.center,
                  style: const TextStyle(color: lcdOn, fontFamily: n8Mono, fontWeight: FontWeight.w700, fontSize: 14),
                ),
              ),
          ],
        ),
      ),
    );
    if (bare) return lcd;
    return Container(
      padding: const EdgeInsets.all(10),
      decoration: BoxDecoration(
        color: const Color(0xFF111111),
        borderRadius: BorderRadius.circular(16),
        border: Border.all(color: l.glassBorder),
        boxShadow: [BoxShadow(color: bg.withValues(alpha: .28), blurRadius: 30)],
      ),
      child: AspectRatio(
        aspectRatio: 2,
        child: ClipRRect(
          borderRadius: BorderRadius.circular(4),
          child: ValueListenableBuilder<Uint8List?>(
            valueListenable: frame,
            builder: (_, f, _) => Stack(
              fit: StackFit.expand,
              children: [
                _screen(f, bg),
                if (f == null && placeholder != null)
                  Center(
                    child: Text(
                      placeholder!,
                      textAlign: TextAlign.center,
                      style: const TextStyle(color: lcdOn, fontFamily: n8Mono, fontWeight: FontWeight.w700, fontSize: 14),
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

/// Bildschirmfoto des Farbbildes als PNG (doppelte Größe, ohne Glättung).
Future<Uint8List> hdPng(ui.Image img, {int scale = 2}) async {
  final rec = ui.PictureRecorder();
  final w = img.width * scale, h = img.height * scale;
  Canvas(rec).drawImageRect(
    img,
    Rect.fromLTWH(0, 0, img.width.toDouble(), img.height.toDouble()),
    Rect.fromLTWH(0, 0, w.toDouble(), h.toDouble()),
    Paint()..filterQuality = FilterQuality.none,
  );
  final out = await rec.endRecording().toImage(w, h);
  final data = await out.toByteData(format: ui.ImageByteFormat.png);
  return data!.buffer.asUint8List();
}

/// Bildschirmfoto als PNG (vergrößert, ohne Glättung).
Future<Uint8List> lcdPng(Uint8List frame, Color bg, {int scale = 4}) async {
  final rec = ui.PictureRecorder();
  final size = Size(128.0 * scale, 64.0 * scale);
  LcdPainter(frame, bg, lcdOn).paint(Canvas(rec), size);
  final img = await rec.endRecording().toImage(size.width.toInt(), size.height.toInt());
  final data = await img.toByteData(format: ui.ImageByteFormat.png);
  return data!.buffer.asUint8List();
}
