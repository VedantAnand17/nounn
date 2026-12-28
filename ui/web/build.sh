#!/bin/sh
# Builds the demo into ui/web/dist, or into $1. VOX_DB picks the Blood store, as in tools/gate.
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

blood ${VOX_DB:+--db "$VOX_DB"} build vox.ui.web --emit cdylib --opt z --target wasm32-unknown-unknown -o "$out/surface.wasm"
for file in abi editor host render trap window; do install -m 644 "$web/js/$file.js" "$out/"; done
install -m 644 "$ui/linux/shaders.wgsl.inc" "$out/ui.wgsl"
install -m 644 "$here/index.html" "$out/"
echo "built $out"
