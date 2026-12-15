#!/usr/bin/env bash
# Baut die FAP-Apps der SD-Karte gegen die gerade gebaute Firmware neu und
# ersetzt die vorgebauten Dateien unter sdcard/apps/ – damit jedes Release Apps
# enthält, die zur API seiner Firmware passen.
#
#   ./tools/rebuild_sd_apps.sh [build_dir]      (Standard: build_t_embed)
#
# Voraussetzungen: ESP-IDF v5.4.1 aktiv (export.sh), Firmware in <build_dir>
# gebaut, Pillow installiert.
#
# Sicherheitsnetz: Eine App wird nur ersetzt, wenn der Build klappt UND alle
# importierten Symbole in der API-Tabelle der Firmware stehen
# (tools/check_fap_symbols.py). Sonst bleibt die bisherige .fap liegen.
# Apps, die gegen ein Sonderprofil gebaut werden (Native-Tools-Build mit
# sdkconfig.wifite, BW16 I2C …, siehe BUILD-NATIVE-TOOLS.sh und
# tools/build_t_embed_profiles.py), werden NICHT angefasst.
#
# Ergebnis: Bericht in sdcard_apps_report.md (für die Release-Notizen).
set -uo pipefail
cd "$(dirname "$0")/.."

BUILD_DIR="${1:-build_t_embed}"
API_FILE=components/flipper_application/flipper_application/firmware_api.c
REPORT=sdcard_apps_report.md

# Gegen Sonderprofile gebaut oder ohne SD-Ziel → nicht neu bauen.
SKIP=" bw16_r4tkn bw16_r4tkn_i2c wardriver wardriver_plus_i2c wdgwars_map protopirate rtl433 wifite walkie_talkie FindMyFlipper flipper-zero_authenticator "

if [ ! -d "$BUILD_DIR/config" ]; then
  echo "Firmware nicht gebaut ($BUILD_DIR/config fehlt)" >&2
  exit 1
fi

ok=() kept=() skipped=()
for dir in applications_user/*/; do
  dir="${dir%/}" # ohne Schrägstrich am Ende, sonst findet buildFap.sh Quellen doppelt (//lib)
  name="$(basename "$dir")"
  fam="$dir/application.fam"
  [ -f "$fam" ] || continue
  if [[ "$SKIP" == *" $name "* ]]; then
    skipped+=("$name")
    continue
  fi
  appid="$(sed -n 's/.*appid="\([^"]*\)".*/\1/p' "$fam" | head -1)"
  [ -n "$appid" ] || appid="$name"
  target="$(find sdcard/apps -name "$appid.fap" | head -1)"
  if [ -z "$target" ]; then
    skipped+=("$name (nicht auf der SD-Karte)")
    continue
  fi

  log="$BUILD_DIR/fap/.rebuild_${appid}.log"
  mkdir -p "$BUILD_DIR/fap"
  echo "::group::$appid"
  if FAP_FW_BUILD_DIR="$BUILD_DIR" bash buildFap.sh "$dir" >"$log" 2>&1 \
     && [ -s "$BUILD_DIR/fap/$appid.fap" ] \
     && python3 tools/check_fap_symbols.py "$API_FILE" "$BUILD_DIR/fap/objects_$appid.fap/undef_syms.txt" >>"$log" 2>&1; then
    cp "$BUILD_DIR/fap/$appid.fap" "$target"
    # Mitgelieferte Plugins (.fal) ebenfalls aktualisieren
    if [ -d "$BUILD_DIR/fap/${appid}_assets" ]; then
      mkdir -p "sdcard/apps_assets/$appid"
      cp -r "$BUILD_DIR/fap/${appid}_assets/." "sdcard/apps_assets/$appid/"
    fi
    ok+=("$appid")
    echo "neu gebaut: $target"
  else
    kept+=("$appid")
    echo "Build oder Symbolprüfung fehlgeschlagen – vorhandene $target bleibt:"
    tail -n 25 "$log"
  fi
  echo "::endgroup::"
done

{
  echo "### Apps auf der SD-Karte"
  echo
  echo "- Gegen diese Firmware neu gebaut (${#ok[@]}): ${ok[*]:-–}"
  [ ${#kept[@]} -gt 0 ] && echo "- Vorgebaute Version behalten, Build fehlgeschlagen (${#kept[@]}): ${kept[*]}"
  echo "- Unverändert übernommen (Sonderprofil oder nicht auf der Karte): ${#skipped[@]}"
} > "$REPORT"
cat "$REPORT"
exit 0
