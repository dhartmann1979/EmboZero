#!/bin/sh
# Render the FRN app's HD screens on the PC with the real drawing code: ./run.sh [outdir] -> *.png (2x) + frn_sheet.png
set -e
HERE=$(cd "$(dirname "$0")" && pwd); R=$(cd "$HERE/../../../.." && pwd); A=$R/applications_user/frn
OUT=${1:-/tmp/frn_hd_preview}; mkdir -p "$OUT"
INC="-I$HERE/st -I$A -I$R/components/gui/hd_canvas -I$R/components/gui/native_ui -I$R/components -I$R/components/gui -I$R/components/assets -I$R/tools/native_ui/hd_host/stub"
LIB="$HERE/host_app.c $HERE/icons.c $R/components/gui/native_ui/nui.c $R/components/gui/native_ui/nui_assets.c $R/components/gui/hd_canvas/hdc_app_fonts.c $R/components/gui/hd_canvas/hdc_statusbar.c"
gcc -O1 -w -std=gnu11 $INC -o "$OUT/prev" "$HERE/main.c" "$A/frn_view.c" $LIB -lm
cd "$OUT" && ./prev
python3 - <<'PY'
from PIL import Image
import glob
fs = sorted(glob.glob('*.ppm'))
for f in fs:
    Image.open(f).resize((640, 340), Image.NEAREST).save(f[:-4] + '.png')
cols = 2
rows = (len(fs) + cols - 1) // cols
sheet = Image.new('RGB', (cols * 650 - 10, rows * 350 - 10), (7, 11, 23))
for i, f in enumerate(fs):
    sheet.paste(Image.open(f).resize((640, 340), Image.NEAREST), ((i % cols) * 650, (i // cols) * 350))
sheet.save('frn_sheet.png')
PY
echo "Bilder in $OUT"
