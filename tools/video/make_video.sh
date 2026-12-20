#!/bin/sh
# Records a scripted session from the real firmware code and renders the
# how-to video to docs/media/how-to.mp4. Needs gcc, Python 3 with Pillow,
# ffmpeg and the Inter font (/usr/share/fonts/opentype/inter).
set -e
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
WORK=$(mktemp -d)
VERSION=V$(sed -n 's/.*EAR_TRAINING_VERSION "\(.*\)".*/\1/p' "$ROOT/app/version.h")
gcc -O2 -DFM1_HOST_TEST -I"$ROOT/sdk/include" -I"$ROOT/app" -I"$ROOT/app/timbre" \
    "$ROOT/tools/video/record.c" "$ROOT/host/fm1_stub.c" "$ROOT/app/screen.c" "$ROOT"/app/timbre/*.c -lm -o "$WORK/rec"
(cd "$WORK" && ./rec)
mkdir -p "$ROOT/docs/media"
python3 "$ROOT/tools/video/compose.py" "$WORK" "$ROOT/docs/media/how-to.mp4" "$VERSION"
rm -rf "$WORK"
echo "Video: $ROOT/docs/media/how-to.mp4 ($VERSION)"
