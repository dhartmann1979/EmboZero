#pragma once

/* Schreibt nach einem Absturz (panic, Watchdog, Brownout) eine Zeile mit Zeit, Neustartgrund und Absturztext
 * nach /ext/embo/crash.log. So geht der Grund auch dann nicht verloren, wenn beim Absturz kein Studio verbunden
 * war: das Studio zeigt die Datei unter Statistik. Läuft einmal pro Start in einem kurzen eigenen Thread, der
 * auf die SD-Karte wartet. */
void crash_log_write_async(void);
