# HD-Canvas auf dem PC rendern

Baut die echten Dateien `components/gui/canvas.c`, `elements.c`, `hd_canvas/*` und einige GUI-Module mit
Platzhaltern für Furi auf dem PC und schreibt pro Screen das 128×64-Monobild (`*_mono.pbm`) und die
HD-Abdeckung (`*_hd.pgm`). `comp.py`/`sheet2.py` setzen daraus Vorher/Nachher-Bilder im Farbprofil T-Embed
zusammen; Embo-Farbbilder kommen aus `tools/embo/sprites.py`.

```sh
make && ./hdhost
python3 ../../embo/sprites.py sprites
SPRITES=sprites python3 sheet2.py vergleich.png
```
