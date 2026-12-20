#!/bin/sh
# EAR TRAINING debug bundle: builds, disassembles and packs everything into
# ear-training-debug.tar.gz, for diagnosing a crash.
# Usage, from the project folder:  sh linux/debug-bundle.sh

cd "$(dirname "$0")/.." || exit 1
[ -f linux/build.py ] || { echo "Run from the EAR TRAINING project folder"; exit 1; }

# Toolchain: $JIELI_TOOLCHAIN, ~/.jieli/toolchain, or the newest ~/.jieli/jieli-linux-toolchains-*
T=""
for d in "$JIELI_TOOLCHAIN" "$HOME/.jieli/toolchain" $(ls -d "$HOME"/.jieli/jieli-linux-toolchains-* 2>/dev/null | sort -r); do
    [ -n "$d" ] && [ -x "$d/pi32v2/bin/clang" ] && { T="$d/pi32v2/bin"; break; }
done
[ -n "$T" ] || { echo "JieLi toolchain not found; set JIELI_TOOLCHAIN"; exit 1; }
mkdir -p build

echo "== Building =="
python3 linux/build.py --updater > build/build.log 2>&1
echo "build exit code: $?" >> build/build.log
tail -5 build/build.log

D=""
for t in llvm-objdump objdump; do [ -x "$T/$t" ] && { D="$T/$t"; break; }; done
echo "objdump: ${D:-none found}" | tee build/tools.txt
ls "$T" >> build/tools.txt

if [ -n "$D" ]; then
    echo "== Disassembling =="
    SYN=$(ls build/dx7/obj/*synth.c.obj 2>/dev/null | head -1)
    [ -n "$SYN" ] && "$D" -d "$SYN" > build/synth.dis 2>&1
    [ -f build/dx7/sdk.elf ] && "$D" -d build/dx7/sdk.elf > build/sdk.dis 2>&1
    [ -f build/dx7/sdk.elf ] && "$D" -h build/dx7/sdk.elf > build/sections.txt 2>&1
fi

FILES=""
for f in build/build.log build/tools.txt build/synth.dis build/sdk.dis build/sections.txt build/dx7/sdk.map build/dx7/sdk.elf; do
    [ -f "$f" ] && FILES="$FILES $f"
done
tar czf ear-training-debug.tar.gz $FILES
echo
echo "Done: $(pwd)/ear-training-debug.tar.gz ($(du -h ear-training-debug.tar.gz | cut -f1))"
