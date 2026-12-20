// Farbbild des T-Embed-Displays aus dem HD-Live-Bild der Firmware.
//
// Mit hdFormat = 1 schickt die Firmware statt 128x64 mono Teilbilder:
// "EHD1", dann x, y, w, h (je u16 little endian), dann w*h Pixel RGB565
// (big endian). Ein Teilbild hat höchstens 64 KB (Grenze der Firmware-Protobuf-Felder), das ganze Display
// kommt deshalb in Streifen; vollständig ist das Bild, sobald jede Zeile einmal ganz kam.

import 'dart:typed_data';

class HdScreen {
  static const width = 320, height = 170;

  /// Steht in `frame` statt eines Mono-Bildes, solange das Farbbild läuft.
  static final marker = Uint8List.fromList(const [0x45, 0x48, 0x44, 0x31]);

  final rgba = Uint8List(width * height * 4);
  final _rows = List<bool>.filled(height, false);
  int _rowsSeen = 0;
  bool get complete => _rowsSeen == height;

  static bool isHd(Uint8List f) => f.length >= 4 && f[0] == 0x45 && f[1] == 0x48 && f[2] == 0x44 && f[3] == 0x31;

  /// Teilbild einarbeiten. false bei kaputten Daten.
  bool apply(Uint8List f) {
    if (!isHd(f) || f.length < 12) return false;
    final x = f[4] | f[5] << 8, y = f[6] | f[7] << 8, w = f[8] | f[9] << 8, h = f[10] | f[11] << 8;
    if (w == 0 || h == 0 || x + w > width || y + h > height || f.length < 12 + w * h * 2) return false;
    var src = 12;
    for (var row = 0; row < h; row++) {
      var dst = ((y + row) * width + x) * 4;
      for (var col = 0; col < w; col++) {
        final v = f[src] << 8 | f[src + 1];
        src += 2;
        final r = v >> 11 & 0x1f, g = v >> 5 & 0x3f, b = v & 0x1f;
        rgba[dst] = r << 3 | r >> 2;
        rgba[dst + 1] = g << 2 | g >> 4;
        rgba[dst + 2] = b << 3 | b >> 2;
        rgba[dst + 3] = 255;
        dst += 4;
      }
    }
    if (x == 0 && w == width) {
      for (var r = y; r < y + h; r++) {
        if (!_rows[r]) {
          _rows[r] = true;
          _rowsSeen++;
        }
      }
    }
    return true;
  }
}
