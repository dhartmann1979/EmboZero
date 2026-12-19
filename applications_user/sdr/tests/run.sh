#!/usr/bin/env bash
# Host tests of the SDR decoders (POCSAG, Meshtastic, MeshCore, DMR, dPMR, BLE, nRF24/ESB).
set -euo pipefail
cd "$(dirname "$0")"
out="${TMPDIR:-/tmp}/sdr_tests"
mkdir -p "$out"
flags=(-O1 -g -Wall -Wextra -Wno-format-truncation -fsanitize=address,undefined)
gcc "${flags[@]}" -o "$out/test_pocsag" test_pocsag.c ../pocsag.c
gcc "${flags[@]}" -o "$out/test_mesh" test_mesh.c ../mesh_proto.c
gcc "${flags[@]}" -o "$out/test_dmr" test_dmr.c ../dmr.c
gcc "${flags[@]}" -o "$out/test_dpmr" test_dpmr.c ../dpmr.c ../dmr.c
gcc "${flags[@]}" -o "$out/test_ble" test_ble.c ../ble_proto.c
gcc "${flags[@]}" -o "$out/test_esb" test_esb.c ../esb.c
gcc "${flags[@]}" -o "$out/replay" replay.c ../dmr.c ../dpmr.c
"$out/test_pocsag"
"$out/test_mesh" >/dev/null
"$out/test_dmr" >/dev/null
"$out/test_dpmr" >/dev/null
"$out/test_ble" >/dev/null
"$out/test_esb" >/dev/null
echo "sdr: all host tests passed"
