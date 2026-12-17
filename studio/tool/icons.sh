#!/usr/bin/env bash
# Erzeugt alle App-Symbole aus assets/brand/studio-icon.svg (16–32 px aus studio-icon-small.svg):
#   – Linux: freedesktop „hicolor“ (16–512 px, HiDPI @2, scalable, symbolic) für GNOME, KDE Plasma, XFCE, Cinnamon,
#     MATE, LXQt und Fenstermanager wie i3/sway (über das Fenstersymbol des Programms)
#   – Windows: windows/runner/resources/app_icon.ico (16–256 px)
#   – macOS: macos/Runner/Assets.xcassets/AppIcon.appiconset (16–1024 px)
#   – Android: android/app/src/main/res/mipmap-*/ic_launcher.png
# Benötigt rsvg-convert (librsvg2-bin) und Python 3 mit Pillow; optipng optional.
set -euo pipefail
cd "$(dirname "$0")/.."
ID=de.dien8schicht.port_studio
SRC=assets/brand/studio-icon.svg
SMALL=assets/brand/studio-icon-small.svg   # vereinfachte Form für 16–32 px
src_for() { [ "$1" -le 32 ] && echo "$SMALL" || echo "$SRC"; }
OUT=packaging/linux/icons/hicolor
rm -rf "$OUT"
for s in 16 22 24 32 48 64 96 128 192 256 512; do
  mkdir -p "$OUT/${s}x${s}/apps"
  rsvg-convert -w $s -h $s "$(src_for $s)" -o "$OUT/${s}x${s}/apps/$ID.png"
done
for s in 16 22 24 32 48 64 128 256; do
  mkdir -p "$OUT/${s}x${s}@2/apps"
  rsvg-convert -w $((s*2)) -h $((s*2)) "$(src_for $((s*2)))" -o "$OUT/${s}x${s}@2/apps/$ID.png"
done
mkdir -p "$OUT/scalable/apps" "$OUT/symbolic/apps"
rsvg-convert -f svg "$SRC" -o "$OUT/scalable/apps/$ID.svg"
cp packaging/linux/symbolic.svg "$OUT/symbolic/apps/$ID-symbolic.svg"
rsvg-convert -w 256 -h 256 "$SRC" -o assets/brand/studio-256.png

# macOS
MAC=macos/Runner/Assets.xcassets/AppIcon.appiconset
for s in 16 32 64 128 256 512 1024; do
  rsvg-convert -w $s -h $s "$(src_for $s)" -o "$MAC/app_icon_$s.png"
done

# Android (Launcher-Symbole)
for d in mdpi:48 hdpi:72 xhdpi:96 xxhdpi:144 xxxhdpi:192; do
  rsvg-convert -w ${d#*:} -h ${d#*:} "$SRC" -o "android/app/src/main/res/mipmap-${d%%:*}/ic_launcher.png"
done

# Windows (.ico mit mehreren Größen)
TMP=$(mktemp -d)
for s in 16 24 32 48 64 128 256; do rsvg-convert -w $s -h $s "$(src_for $s)" -o "$TMP/$s.png"; done
python3 - "$TMP" windows/runner/resources/app_icon.ico <<'PY'
import sys
from PIL import Image
d, out = sys.argv[1], sys.argv[2]
sizes = [16, 24, 32, 48, 64, 128, 256]
imgs = [Image.open(f"{d}/{s}.png").convert("RGBA") for s in sizes]
imgs[-1].save(out, format="ICO", sizes=[(s, s) for s in sizes], append_images=imgs[:-1])
PY
rm -rf "$TMP"

command -v optipng >/dev/null && optipng -quiet -o2 $(find "$OUT" "$MAC" android/app/src/main/res -name '*.png') assets/brand/studio-256.png || true
echo "Symbole erzeugt: $(find "$OUT" -type f | wc -l) Linux-Dateien, macOS-Iconset, Windows-ICO"
