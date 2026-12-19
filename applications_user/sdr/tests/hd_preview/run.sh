#!/bin/sh
# Render the SDR app's HD screens (spectrum, protocol scanner, decoders) on the PC with the
# real drawing code: ./run.sh [outdir]  -> *.ppm (320x170) + *.png at 2x + sdr_sheet.png (needs Pillow)
set -e
HERE=$(cd "$(dirname "$0")" && pwd); R=$(cd "$HERE/../../../.." && pwd); S=$R/applications_user/sdr
OUT=${1:-/tmp/sdr_hd_preview}; mkdir -p "$OUT"
INC="-I$HERE/st -I$S -I$R/components/gui/hd_canvas -I$R/components/gui/native_ui -I$R/components -I$R/components/gui -I$R/components/assets -I$R/tools/native_ui/hd_host/stub"
LIB="$HERE/host_app.c $HERE/icons.c $R/components/gui/native_ui/nui.c $R/components/gui/native_ui/nui_assets.c $R/components/gui/hd_canvas/hdc_app_fonts.c $R/components/gui/hd_canvas/hdc_statusbar.c"
gcc -O1 -w -std=gnu11 $INC -o "$OUT/prev" "$HERE/main.c" "$S/spectrum_hd.c" "$S/scanner_hd.c" $LIB -lm
gcc -O1 -w -std=gnu11 $INC -o "$OUT/prev_dec" "$HERE/decoder_main.c" "$S/decoder_hd.c" $LIB -lm
cd "$OUT" && ./prev && ./prev_dec
python3 - <<'PY' || true
from PIL import Image
import glob
fs = sorted(glob.glob('*.ppm'))
for f in fs:
    Image.open(f).resize((640, 340), Image.NEAREST).save(f[:-4] + '.png')
cols = 3
rows = (len(fs) + cols - 1) // cols
sheet = Image.new('RGB', (cols * 650 - 10, rows * 350 - 10), (24, 22, 20))
for i, f in enumerate(fs):
    sheet.paste(Image.open(f).resize((640, 340), Image.NEAREST), ((i % cols) * 650, (i // cols) * 350))
sheet.save('sdr_sheet.png')
PY
echo "Bilder in $OUT"
