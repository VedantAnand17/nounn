#!/bin/sh
# Usage: build-deb.sh VERSION BIN_DIR OUT_DIR
# Run on the oldest Ubuntu release to support: dpkg-shlibdeps pins its library versions.
set -eu
[ $# -eq 3 ] || { sed -n '2,3p' "$0" >&2; exit 2; }
version=$1
here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
bins=$(CDPATH='' cd -- "$2" && pwd)
mkdir -p -- "$3"
out=$(CDPATH='' cd -- "$3" && pwd)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
trap 'exit 1' HUP INT TERM
root=$work/root

python3 "$here/stage.py" "$bins" "$root"

# Minimal Ubuntu images drop /usr/share/doc except this file.
mkdir -p "$root/usr/share/doc/nounn"
{
    echo "Nounn is distributed under the license below."
    echo "Bundled components are listed in /usr/share/licenses/nounn/THIRD_PARTY.md."
    echo
    cat "$here/../../LICENSE"
} > "$root/usr/share/doc/nounn/copyright"

# shlibdeps wants a source tree. The private wgpu library belongs to no package.
mkdir "$work/debian" "$root/DEBIAN"
printf 'Source: nounn\n\nPackage: nounn\nArchitecture: amd64\n' > "$work/debian/control"
libs=$(cd "$work" && dpkg-shlibdeps -O --ignore-missing-info -lroot/usr/lib/nounn \
    root/usr/bin/* root/usr/lib/nounn/libwgpu_native.so | sed -n 's/^shlibs:Depends=//p')
[ -n "$libs" ] || { echo "build-deb: dpkg-shlibdeps found no dependencies" >&2; exit 1; }

size=$(du -sk --apparent-size "$root/usr" | cut -f1)
(cd "$root" && find usr -type f -exec md5sum {} +) > "$root/DEBIAN/md5sums"
# miniaudio loads PulseAudio or ALSA at run time and wgpu loads Vulkan, so shlibdeps misses them.
# libsecret-tools has secret-tool, which keeps the polish key in the keyring.
cat > "$root/DEBIAN/control" <<EOF
Package: nounn
Version: $version
Architecture: amd64
Maintainer: Nounn packagers <packaging@nounn.invalid>
Installed-Size: $size
Depends: $libs, curl, wl-clipboard, libpulse0 | libasound2t64, libvulkan1
Recommends: mesa-vulkan-drivers | vulkan-icd, libsecret-tools, wtype, xclip | xsel, xdg-desktop-portal, ydotool
Section: utils
Priority: optional
Description: local push-to-talk dictation
 Hold a key, speak, and the text lands in the focused app.
 Speech recognition runs on this computer.
 Bare modifier shortcuts need keyboard and uinput access for nounn-keys.
EOF
find "$root/DEBIAN" "$root/usr/share/doc" -type d -exec chmod 755 {} +
find "$root/DEBIAN" "$root/usr/share/doc" -type f -exec chmod 644 {} +

dpkg-deb --root-owner-group --build "$root" "$out/nounn_${version}_amd64.deb"
