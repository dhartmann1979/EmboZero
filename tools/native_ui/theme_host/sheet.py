"""PPM shots -> 2x PNG for the handbook, plus an overview sheet.
python3 sheet.py <ppm dir> <out dir>"""
import sys, glob, os
from PIL import Image
src, dst = sys.argv[1], sys.argv[2]
os.makedirs(dst, exist_ok=True)
for f in sorted(glob.glob(os.path.join(src, '*.ppm'))):
    im = Image.open(f).convert('RGB').resize((640, 340), Image.NEAREST)
    im.save(os.path.join(dst, os.path.basename(f)[:-4] + '.png'), optimize=True)
