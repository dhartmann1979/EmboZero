#!/bin/sh
# Host tests of the FRN app (gcc, python3): codec, protocol against a test server, audio DSP, PMR FM path + gateway,
# codeplug, N8 CPS service.
set -e
HERE=$(cd "$(dirname "$0")" && pwd); A=$HERE/..
O=${TMPDIR:-/tmp}/frn_tests; mkdir -p "$O"
SAN="-fsanitize=address,undefined -fno-sanitize-recover=undefined"
CF="-O1 -g -Wall -Wno-unused-function -Wno-format-truncation -I$A -I$A/lib/gsm -I$A/lib/cjson"
# libgsm (TU Berlin) shifts negative values on purpose: build it without UBSan
gcc -O2 -w -c -I$A/lib/gsm $A/lib/gsm/*.c && ar rcs $O/libgsm.a *.o && rm -f *.o
gcc -O2 -w -I$A/lib/gsm -o $O/test_gsm $HERE/test_gsm.c $O/libgsm.a -lm && $O/test_gsm
gcc $CF $SAN -o $O/test_audio $HERE/test_audio.c $A/frn_dsp.c -lm && $O/test_audio
gcc $CF $SAN -o $O/test_fm $HERE/test_fm.c $A/frn_fm.c -lm && $O/test_fm
gcc $CF $SAN -o $O/test_config $HERE/test_config.c $A/frn_config.c $A/lib/cjson/cJSON.c $HERE/port_host.c -lpthread -lm && $O/test_config
gcc $CF $SAN -o $O/test_cps $HERE/test_cps.c $A/frn_cps.c $A/lib/cjson/cJSON.c $HERE/port_host.c -lpthread -lm && $O/test_cps $HERE
gcc $CF $SAN -o $O/test_client $HERE/test_client.c $A/frn_client.c $HERE/port_host.c $O/libgsm.a -lpthread -lm
PORT=$((20000 + $$ % 20000))
python3 $HERE/fake_server.py $PORT $O/server.log & SP=$!
sleep 0.5
$O/test_client $PORT
wait $SP || true
grep -q "LOGIN CT:<VX>2014003</VX><EA>a@b.c</EA><PW>pwx</PW><ON>DO1ADN, Daniel</ON><CL>2</CL>" $O/server.log && echo "login line: ok"
grep -q "CMD TX0" $O/server.log && grep -q "TX1 total 4" $O/server.log && grep -q "CMD RX0" $O/server.log && echo "tx sequence: ok"
echo "alle FRN-Tests grün"
