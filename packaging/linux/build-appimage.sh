#!/bin/sh
# Usage: build-appimage.sh VERSION BIN_DIR OUT_DIR
# Needs curl and mksquashfs. The image uses the host's libarchive, D-Bus, X11, Wayland,
# font and Vulkan libraries plus curl and wl-clipboard, like the .deb and .rpm.
set -eu
[ $# -eq 3 ] || { sed -n '2,4p' "$0" >&2; exit 2; }
version=$1
here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
bins=$(CDPATH='' cd -- "$2" && pwd)
mkdir -p -- "$3"
out=$(CDPATH='' cd -- "$3" && pwd)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
trap 'exit 1' HUP INT TERM
app=$work/AppDir

fetch() { # URL SHA256 FILE
    curl -q --proto '=https' --proto-redir '=https' --max-time 120 -fsSL -o "$3" "$1"
    echo "$2  $3" | sha256sum -c --quiet -
}
fetch https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64 \
    2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d "$work/runtime"
fetch https://raw.githubusercontent.com/AppImage/type2-runtime/20251108/LICENSE \
    aa154fc9070614bbe7921f89db11efd1dba7a1f3a41685958110e2230f9c0ca1 "$work/runtime-license"

python3 "$here/stage.py" "$bins" "$app"

# These name /usr/bin/vox, so they only suit a system package. The udev examples stay: nothing else
# tells how to use a bare modifier on Wayland.
rm -r "$app/usr/lib/systemd" "$app/usr/share/vox/autostart"
install -Dm644 "$work/runtime-license" "$app/usr/share/licenses/vox/appimage-runtime/LICENSE"
install -m755 "$here/AppRun" "$app/AppRun"
mkdir "$app/usr/share/vox/fixtures"
ln -s ../silero_vad.onnx "$app/usr/share/vox/fixtures/silero_vad.onnx"
ln -s usr/share/applications/vox.desktop "$app/vox.desktop"
ln -s usr/share/icons/hicolor/scalable/apps/vox.svg "$app/vox.svg"
ln -s vox.svg "$app/.DirIcon"

# A type 2 AppImage is the runtime followed by a squashfs image.
mksquashfs "$app" "$work/squashfs" -root-owned -noappend -comp zstd -quiet -no-progress
image=$out/vox-$version-x86_64.AppImage
cat "$work/runtime" "$work/squashfs" > "$image"
chmod 755 "$image"
echo "built $image"
