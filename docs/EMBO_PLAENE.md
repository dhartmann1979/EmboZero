# Embo: Pläne für künftige Funktionen

Stand 20.12.2026 (nach 3.1.0). Ideensammlung, noch nichts davon zugesagt.

## Umgebung erweitern
| Idee | Was Embo damit macht | Aufwand |
| --- | --- | --- |
| BLE-Nachbarschaft | Zählt Bluetooth-Geräte in der Nähe („viel los“ / „ruhig“), zweites Merkmal für Orte | mittel |
| Funkwetter (Sub-GHz) | Kurzer Pegel-Scan 433/868 MHz als Karte, typische Pegel je Ort | mittel |
| Ortsbilder | Symbol je Ort (Haus, Arbeit, Café, unterwegs), am Gerät und im Studio wählbar | klein |
| Wochenmuster | Erkennt Routinen und sagt die Ankunft voraus | mittel |
| Ortswechsel-Gruß | Begrüßung und LED-Gruß am Drehrad beim Wiedererkennen | klein |
| Mehr Speicher | 32 Orte, Verlauf 7 Tage (PSRAM) | klein |

## Persönlichkeit und Alltag
- Ortsabhängige Laune mit eigenen Animationen (zu Hause entspannt, neu = neugierig).
- Tag-Nacht-Rhythmus: schläft nachts, wacht mit dem Wecker auf.
- Erlebnisse aus der Gerätenutzung: Sub-GHz-, NFC- oder IR-Funde machen ihn satt oder neugierig.
- Erfolge/Abzeichen, Mini-Spiele am Drehrad, Wachstumsstufen.

## Studio
- Wochen-/Monatsansicht, Heatmap Wochentag × Stunde, Scan-Archiv, Orte zusammenführen.
- PC-Benachrichtigungen (Hunger, neuer Ort), Sicherung und Umzug auf ein anderes Gerät, Erfolge-Wand.

## Später
- Embo-Freunde (zwei Geräte erkennen sich), Mesh-Besuche über Meshtastic/MeshCore, FRN-Status,
  Embo-Seite in der Android-App, Skins passend zum Theme.

## Leitplanken
- Nur Prüfsummen der Netzadressen, kein Standort, nichts ins Netz.
- Funk nie extra einschalten außer auf Wunsch; kein Scan während eine App läuft.
- Kurzlebige Threads, große Puffer im PSRAM, unter 16 KB auf der SD.

## Vorschlag Reihenfolge
1. 3.2: Ortsbilder, Ortswechsel-Gruß, Tag-Nacht-Rhythmus, mehr Speicher
2. 3.3: BLE-Nachbarschaft, ortsabhängige Laune, Heatmap/Wochenansicht
3. 3.4: Funkwetter, Erlebnisse aus der Nutzung, Erfolge
4. 3.5: Mini-Spiele, Wachstum, Sicherung/Umzug
5. Danach: Embo-Freunde, Mesh-Besuche, FRN
