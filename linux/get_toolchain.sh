#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
# Download JieLi's Linux toolchain (PI32v2 clang 4.0.1) into ~/.jieli and link
# it as ~/.jieli/toolchain, the folder linux/build.py looks in by default.
#   linux/get_toolchain.sh [DEST]      (default ~/.jieli)
set -e
DEST="${1:-$HOME/.jieli}"
mkdir -p "$DEST"
echo "Downloading the JieLi Linux toolchain (about 100 MB)..."
curl -fL --retry 3 https://pkgman.jieliapp.com/s/linux-toolchain | tar -xJ -C "$DEST"
TC="$(ls -d "$DEST"/jieli-linux-toolchains-* | sort | tail -1)"
ln -sfn "$(basename "$TC")" "$DEST/toolchain"
echo "Toolchain: $DEST/toolchain -> $(basename "$TC")"
"$DEST/toolchain/pi32v2/bin/clang" --version | head -1
