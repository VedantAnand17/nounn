#!/bin/sh
# Builds the demo into ui/web/dist, or into $1. NOUNN_DB picks the Blood store, as in tools/gate.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
out=${1:-$here/dist}
mkdir -p "$out"
out=$(cd "$out" && pwd)
cd "$here/../.."

# The browser host ships inside Blood's own packages. Take the exact copy package.lock pins.
pinned() {
    hash=$(awk -v want="\"$1\"" '$1 == "name:" { hit = $2 == want } hit && $1 == "hash:" { gsub(/"|blake3:/, "", $2); print $2 }' package.lock)
    dir=${BLOOD_PKG_CACHE:-$HOME/.cache/blood/v1/pkgs}/$hash
    if [ -z "$hash" ] || [ ! -d "$dir" ]; then
        echo "build.sh: package $1 is not locked and fetched. Run blood pkg lock, then blood pkg fetch." >&2
        exit 1
    fi
    echo "$dir"
}
web=$(pinned ui.web)
ui=$(pinned ui)

blood ${NOUNN_DB:+--db "$NOUNN_DB"} build nounn.ui.web --emit cdylib --opt z --target wasm32-unknown-unknown -o "$out/surface.wasm"
for file in abi editor host render trap window; do install -m 644 "$web/js/$file.js" "$out/"; done
install -m 644 "$ui/linux/shaders.wgsl.inc" "$out/ui.wgsl"
install -m 644 "$here/index.html" "$out/"
install -m 644 "$here"/../fonts/*.ttf "$here/../../branding/app-icon.svg" "$here/../../branding/logo-wordmark-light.svg" "$out/"
# The host has no way to register a font, so give its table the three slots of ui/app/fonts.blood.
awk '{ print } $0 == "const FACES = {" { print "  16: \"400 {s}px Familjen\", 17: \"600 {s}px Familjen\", 18: \"700 {s}px Familjen\"," }' "$web/js/render.js" > "$out/render.js"
grep -q '^  16: ' "$out/render.js" || { echo "build.sh: ui.web changed its font table" >&2; exit 1; }
echo "built $out"
