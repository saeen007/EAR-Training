#!/bin/sh
# Desktop tests for TIMBRE. Needs gcc. Works from any folder.
set -e
cd "$(dirname "$0")"
mkdir -p ../out/shots
INC="-DFM1_HOST_TEST -I../sdk/include -I../app -I../app/timbre"
SRC="../app/timbre/synth.c ../app/timbre/params.c ../app/timbre/lessons.c ../app/timbre/match.c ../app/timbre/crumb.c"
gcc -O2 -I../app/timbre test_math.c -lm -o test_math
./test_math
gcc -O2 $INC test_synth.c $SRC -lm -o test_synth
./test_synth
gcc -O2 $INC test_lessons.c $SRC -lm -o test_lessons
./test_lessons > ../out/lessons.txt
tail -1 ../out/lessons.txt
gcc -O1 $INC test_ui.c fm1_stub.c ../app/screen.c ../app/timbre/*.c -lm -o test_ui
./test_ui
echo "All tests passed. Sounds in out/, screenshots in out/shots/"
