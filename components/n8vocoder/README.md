# n8vocoder

Software-AMBE+2 (half-rate, DMR) aus **N8 Crosslink** (`third_party/n8schicht-vocoder`, Version siehe `VERSION`),
ein Fork des Codecs aus DroidStar (Doug McLain, AD8DP), GPL-3.0-or-later (`LICENSE`). Die Firmware nutzt nur den
Decoder: die SDR-App gibt damit DMR-Sprache über den Lautsprecher aus. Für Apps exportiert sind
`ambe2_decoder_new`, `ambe2_decoder_free`, `ambe2_decoder_set_option`, `ambe2_decode_packed`, `ambe2_unpack` und
`ambe2_version` (`src/ambe2.h`).

Aktualisieren: `src/` aus N8 Crosslink übernehmen, `VERSION` und `UPSTREAM_COMMIT` mitkopieren.
