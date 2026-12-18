#!/usr/bin/env bash
# Host tests of the SDR decoders (POCSAG, Meshtastic, MeshCore, DMR).
set -euo pipefail
cd "$(dirname "$0")"
out="${TMPDIR:-/tmp}/sdr_tests"
mkdir -p "$out"
flags=(-O1 -g -Wall -Wextra -Wno-format-truncation -fsanitize=address,undefined)
gcc "${flags[@]}" -o "$out/test_pocsag" test_pocsag.c ../pocsag.c
gcc "${flags[@]}" -o "$out/test_mesh" test_mesh.c ../mesh_proto.c
gcc "${flags[@]}" -o "$out/test_dmr" test_dmr.c ../dmr.c
"$out/test_pocsag"
"$out/test_mesh" >/dev/null
"$out/test_dmr" >/dev/null
echo "sdr: all host tests passed"
