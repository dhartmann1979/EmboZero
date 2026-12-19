# HD-Oberfläche im N8schicht-Design auf dem PC rendern

Baut den echten Code der nativen Oberfläche (`components/gui/native_ui/*`, `hd_canvas/hdc_statusbar.c`) und die
HD-Zeichenfunktionen von `number_input.c` und `date_time_input.c` für den PC und schreibt jeden Screen als
320×170-Bild (wie das Panel des T-Embed). Daraus entstehen die Bilder im Handbuch (`docs/handbuch/bilder`).

```sh
make
./n8shots /tmp/n8            # Profil N8 Night (Standard)
./n8shots /tmp/n8t tembed    # andere Profile: tembed, violet, ember, daylight
python3 sheet.py /tmp/n8 ../../../docs/handbuch/bilder
```
