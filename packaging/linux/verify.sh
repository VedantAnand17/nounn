#!/bin/sh
# Usage: verify.sh PACKAGE VERSION
# Install a .deb, .rpm or .AppImage in a disposable container, check it and remove it again.
# Does not cover the `vox-ui --headless-render` comparison: its approved image is not in fixtures/ui yet.
set -eu

if [ "${1:-}" != --inside ]; then
    [ $# -eq 2 ] || { sed -n '2,3p' "$0" >&2; exit 2; }
    case $1 in
        *.deb) kind=deb image=ubuntu:26.04 ;;
        *.rpm) kind=rpm image=fedora:44 ;;
        *.AppImage) kind=appimage image=ubuntu:26.04 ;;
        *) echo "verify: unknown package type: $1" >&2; exit 2 ;;
    esac
    package=$(readlink -f -- "$1")
    root=$(CDPATH='' cd -- "$(dirname -- "$0")/../.." && pwd)
    exec docker run --rm \
        --mount "type=bind,source=$root,target=/src,readonly" \
        --mount "type=bind,source=$package,target=/package/$(basename -- "$package"),readonly" \
        "$image" sh /src/packaging/linux/verify.sh --inside "$kind" "$2"
fi

kind=$2 version=$3
prefix=''
failures=0
export DEBIAN_FRONTEND=noninteractive

ok() { echo "ok    $1"; }
fail() { echo "FAIL  $1"; failures=$((failures + 1)); }
check() { # DESCRIPTION COMMAND...
    what=$1
    shift
    if "$@"; then ok "$what"; else fail "$what"; fi
}
quiet() { "$@" > /tmp/log 2>&1 || { cat /tmp/log; exit 1; }; }
meta() { [ "$(stat -c '%U:%G %a' "$prefix$1")" = "root:root $2" ]; }
same() { cmp "/src/$1" "$prefix$2"; }
pinned() {
    hash=$(sha256sum < "$prefix$1" | cut -d' ' -f1)
    grep -qF "\"sha256\": \"$hash\"" /src/tools/native-pins.json
}
gone() { [ ! -e "$1" ] && [ ! -L "$1" ]; }

case $kind in
    deb)
        quiet apt-get update
        quiet apt-get install -y --no-install-recommends /package/*.deb
        dpkg -L vox > /tmp/files
        ;;
    rpm)
        quiet dnf install -y --setopt=install_weak_deps=False diffutils /package/*.rpm
        rpm -ql vox > /tmp/files
        ;;
    appimage)
        # The libraries the image expects from the host.
        quiet apt-get update
        quiet apt-get install -y --no-install-recommends curl wl-clipboard libarchive13t64 \
            libdbus-1-3 libsystemd0 libx11-6 libxtst6 libwayland-client0 libxkbcommon0 libxcb1 \
            libxcb-randr0 libharfbuzz0b libfontconfig1 libfreetype6 libvulkan1 libstdc++6
        cd /tmp
        quiet /package/*.AppImage --appimage-extract
        prefix=/tmp/squashfs-root
        ;;
esac

for name in vox vox-keys vox-asr vox-whisper vox-qwen-asr vox-ui; do
    check "$name is root:root 755" meta "/usr/bin/$name" 755
    if ldd "$prefix/usr/bin/$name" | grep 'not found'; then
        fail "$name libraries resolve"
    else
        ok "$name libraries resolve"
    fi
done

run=vox
[ "$kind" != appimage ] || run=$prefix/AppRun
if output=$(env -i PATH=/usr/bin:/bin timeout 10 "$run" --version 2>&1); then status=0; else status=$?; fi
case " $output " in
    *" $version "*) check "vox --version prints $version and exits 0" [ "$status" -eq 0 ] ;;
    *) fail "vox --version prints $version (exit $status, got: $output)" ;;
esac

check "Silero model matches its pin" pinned /usr/share/vox/silero_vad.onnx
check "models.json matches the source" same core/models/models.json /usr/share/vox/models.json
check "the window font matches the source" same ui/fonts/FamiljenGrotesk-Regular.ttf /usr/share/vox/fonts/FamiljenGrotesk-Regular.ttf
check "archive-policy.json matches the source" \
    same core/models/archive-policy.json /usr/share/vox/archive-policy.json
for name in 70-vox-evdev.rules 71-vox-uinput.rules; do
    check "$name matches the source" same "packaging/linux/$name" "/usr/share/vox/$name"
done
for name in silero_vad.onnx models.json archive-policy.json 70-vox-evdev.rules 71-vox-uinput.rules; do
    check "$name is root:root 644" meta "/usr/share/vox/$name" 644
done

licenses=/usr/share/licenses/vox
check "LICENSE matches the source" same LICENSE "$licenses/LICENSE"
check "THIRD_PARTY.md matches the source" same THIRD_PARTY.md "$licenses/THIRD_PARTY.md"
check "component licenses match the source" \
    diff -r /src/docs/licenses "$prefix$licenses/docs/licenses"
for name in blood/LICENSE blood/THIRD-PARTY-NOTICES.md blood/UNICODE-LICENSE.txt \
    onnxruntime/ThirdPartyNotices.txt; do
    check "$name is installed" [ -s "$prefix$licenses/$name" ]
done

if [ "$kind" = appimage ]; then
    check "vox-asr fallback path reaches the Silero model" \
        cmp "$prefix/usr/share/vox/fixtures/silero_vad.onnx" "$prefix/usr/share/vox/silero_vad.onnx"
    check "runtime license is bundled" [ -s "$prefix$licenses/appimage-runtime/LICENSE" ]
else
    active=$(find /etc/udev /usr/lib/udev/rules.d /etc/xdg/autostart /etc/systemd /usr/lib/systemd \
        -name '*vox*' ! -path /usr/lib/systemd/user/vox.service 2> /dev/null || true)
    check "udev rule, autostart and service are off ($active)" [ -z "$active" ]

    case $kind in
        deb) quiet apt-get purge -y vox ;;
        rpm) quiet dnf remove -y vox ;;
    esac
    left=$(while IFS= read -r path; do
        case $path in
            *vox*) gone "$path" || echo "$path" ;;
        esac
    done < /tmp/files)
    check "uninstall leaves nothing ($left)" [ -z "$left" ]
fi

[ "$failures" -eq 0 ] || { echo "verify: $failures check(s) failed" >&2; exit 1; }
echo "VERIFY OK ($kind)"
