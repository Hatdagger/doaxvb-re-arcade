#!/bin/sh
# Builds the arcade overlay preview: recomp-runtime/arcade_ui.c and its
# helpers compiled to WebAssembly and embedded into preview.html, a single
# file that opens in any browser. Needs clang with the wasm32 target and
# wasm-ld. Usage: tools/arcade-ui-preview/build.sh [output.html]
set -eu
here=$(cd "$(dirname "$0")" && pwd)
runtime="$here/../../recomp-runtime"
out=${1:-"$here/preview.html"}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
clang --target=wasm32 -std=c11 -O2 -ffreestanding -nostdlib -fvisibility=hidden \
    -Wall -Wextra -I"$here/include" -I"$runtime" \
    -Wl,--no-entry -Wl,--export-dynamic -Wl,--strip-all \
    -o "$work/arcade_ui.wasm" \
    "$here/preview.c" "$runtime/arcade_ui.c" "$runtime/overlay_canvas.c" "$runtime/arcade_model.c"
python3 - "$here/page.html" "$work/arcade_ui.wasm" "$out" <<'PY'
import base64, sys
page, wasm, out = sys.argv[1:]
html = open(page, encoding="utf-8").read()
data = base64.b64encode(open(wasm, "rb").read()).decode("ascii")
open(out, "w", encoding="utf-8").write(html.replace("@@WASM_BASE64@@", data))
PY
echo "wrote $out"
