# Theme, Schnellmenü und Embo-Pflege am PC

Baut den echten Code von *Settings → Theme* (`applications/settings/theme_settings`, mit `variable_item_list.c`)
und die Desktop-Screens Schnellmenü, Embo-Pflege und USB-Speicher mit kleinen Platzhaltern für Furi.

```sh
./build.sh                 # mit AddressSanitizer + UBSan
./theme                    # Zufallstest: 60.000 Eingaben auf allen Theme-Screens
./theme /tmp/shots         # Bilder: Liste, Galerie (alle Profile), Farbwähler
./desk_shots /tmp/shots    # Bilder: Schnellmenü, Embo, USB-Speicher, Hauptmenü mit Embo, Fernbedienung (button_menu)
python3 sheet.py /tmp/shots /tmp/png   # 2x PNG
```
