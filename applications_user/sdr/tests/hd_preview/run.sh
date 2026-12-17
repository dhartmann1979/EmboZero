#!/bin/sh
# Render the SDR app's HD screens (spectrum, protocol scanner) on the PC with the
# real drawing code: ./run.sh [outdir]  -> *.ppm (320x170) + sdr_sheet.png (needs Pillow)
set -e
HERE=$(cd "$(dirname "$0")" && pwd); R=$(cd "$HERE/../../../.." && pwd); S=$R/applications_user/sdr
OUT=${1:-/tmp/sdr_hd_preview}; mkdir -p "$OUT"
gcc -O1 -w -std=gnu11 -I"$HERE/st" -I"$S" -I"$R/components/gui/hd_canvas" -I"$R/components/gui/native_ui" -I"$R/components" -I"$R/components/gui" -I"$R/components/assets" -I"$R/tools/native_ui/hd_host/stub" \
  -o "$OUT/prev" "$HERE/main.c" "$HERE/host_app.c" "$HERE/icons.c" "$S/spectrum_hd.c" "$S/scanner_hd.c" \
  "$R/components/gui/native_ui/nui.c" "$R/components/gui/native_ui/nui_assets.c" "$R/components/gui/hd_canvas/hdc_app_fonts.c" "$R/components/gui/hd_canvas/hdc_statusbar.c" -lm
cd "$OUT" && ./prev && echo "Bilder in $OUT"
