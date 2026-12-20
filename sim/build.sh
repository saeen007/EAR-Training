#!/bin/sh
# Builds the browser simulator: needs clang with the wasm32 target and wasm-ld.
set -e
clang --target=wasm32 -O2 -std=gnu11 -ffreestanding -nostdlib -DFM1_HOST_TEST \
  -I../sdk/include -I../app -I../app/timbre -Wno-unknown-pragmas \
  -Wl,--no-entry -Wl,--initial-memory=2097152 -Wl,-z,stack-size=131072 \
  -o timbre.wasm wasm_glue.c ../app/screen.c ../app/timbre/*.c
python3 - <<'PY'
import base64
page = open('page.html').read()
wasm = base64.b64encode(open('timbre.wasm', 'rb').read()).decode()
open('index.html', 'w').write(page.replace('__WASM_B64__', wasm))
PY
echo "sim/index.html is ready: open it in Chrome, Edge, Firefox or Safari"
