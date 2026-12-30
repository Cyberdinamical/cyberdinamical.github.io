#!/usr/bin/env bash
# Rebuild the WebAssembly module that the browser demo loads.
#
# Needs CMake, Ninja and an activated Emscripten SDK (https://emscripten.org/docs/getting_started/downloads.html):
#   source /path/to/emsdk/emsdk_env.sh
#   ./build-web.sh
#
# Output: ../web/sim.js and ../web/sim.wasm. Commit both, because the site is
# served as plain files with no build step.
set -euo pipefail
cd "$(dirname "$0")"

BUILD_DIR="${BUILD_DIR:-build/web}"
emcmake cmake -S . -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD_DIR"
cp "$BUILD_DIR/sim.js" "$BUILD_DIR/sim.wasm" ../web/
node tests/wasm_smoke.mjs
