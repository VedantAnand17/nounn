#!/bin/sh
# Usage: verify.sh PACKAGE VERSION
# Install a .deb, .rpm or .AppImage in a disposable container, check it and remove it again.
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
libraries() {
    report=$(LC_ALL=C ldd "$1" 2>&1) || { echo "$report" >&2; return 1; }
    case $report in
        *"not found"*) echo "$report" >&2; return 1 ;;
    esac
}
render() {
    set -- /usr/share/vulkan/icd.d/lvp_icd*.json
    [ -f "$1" ] || { echo "verify: missing Lavapipe Vulkan driver" >&2; return 1; }
    runtime=$(mktemp -d) || return 1
    png=$runtime/listening.png
    # listening.png shows the cancel button after Blood's input script, which 0.0.28 made optional.
    BLOOD_UI_HEADLESS_SCRIPT=1 XDG_RUNTIME_DIR=$runtime VK_DRIVER_FILES=$1 timeout 60 \
        "$prefix/usr/bin/nounn-ui" --headless-render "$png" --frames 2 || return 1
    python3 - /src/fixtures/ui/pill/listening.png "$png" <<'PY'
import sys
from PIL import Image, ImageChops

with Image.open(sys.argv[1]) as expected, Image.open(sys.argv[2]) as actual:
    if actual.size != expected.size or actual.mode != expected.mode:
        sys.exit(f"unexpected pill format: {actual.size} {actual.mode}")
    # Lavapipe rounds color blends up to two levels differently from the GPU.
    delta = [high for low, high in ImageChops.difference(expected, actual).getextrema()]
    if max(delta[:3]) > 2 or delta[3] != 0:
        sys.exit(f"pill differs from listening.png: maximum RGBA differences {delta}")
PY
}

case $kind in
    deb)
        quiet apt-get update
        quiet apt-get install -y --no-install-recommends /package/*.deb
        dpkg -L nounn > /tmp/files
        ;;
    rpm)
        quiet dnf install -y --setopt=install_weak_deps=False diffutils /package/*.rpm
        rpm -ql nounn > /tmp/files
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

for name in nounn nounn-keys nounn-asr nounn-whisper nounn-qwen-asr nounn-ui; do
    check "$name is root:root 755" meta "/usr/bin/$name" 755
    check "$name libraries resolve" libraries "$prefix/usr/bin/$name"
done

run=nounn
[ "$kind" != appimage ] || run=$prefix/AppRun
if output=$(env -i PATH=/usr/bin:/bin timeout 10 "$run" --version 2>&1); then status=0; else status=$?; fi
case " $output " in
    *" $version "*) check "nounn --version prints $version and exits 0" [ "$status" -eq 0 ] ;;
    *) fail "nounn --version prints $version (exit $status, got: $output)" ;;
esac

check "Silero model matches its pin" pinned /usr/share/nounn/silero_vad.onnx
check "models.json matches the source" same core/models/models.json /usr/share/nounn/models.json
for weight in Regular SemiBold Bold; do
    font=FamiljenGrotesk-$weight.ttf
    check "$font matches the source" same "ui/fonts/$font" "/usr/share/nounn/fonts/$font"
done
check "archive-policy.json matches the source" \
    same core/models/archive-policy.json /usr/share/nounn/archive-policy.json
for name in 70-nounn-evdev.rules 71-nounn-uinput.rules; do
    check "$name matches the source" same "packaging/linux/$name" "/usr/share/nounn/$name"
done
for name in silero_vad.onnx models.json archive-policy.json 70-nounn-evdev.rules 71-nounn-uinput.rules; do
    check "$name is root:root 644" meta "/usr/share/nounn/$name" 644
done

licenses=/usr/share/licenses/nounn
check "LICENSE matches the source" same LICENSE "$licenses/LICENSE"
check "THIRD_PARTY.md matches the source" same THIRD_PARTY.md "$licenses/THIRD_PARTY.md"
check "component licenses match the source" \
    diff -r /src/docs/licenses "$prefix$licenses/docs/licenses"
for name in blood/LICENSE blood/THIRD-PARTY-NOTICES.md blood/UNICODE-LICENSE.txt \
    onnxruntime/ThirdPartyNotices.txt; do
    check "$name is installed" [ -s "$prefix$licenses/$name" ]
done

# Install test-only dependencies after ldd so they cannot mask a missing library.
case $kind in
    rpm) quiet dnf install -y --setopt=install_weak_deps=False mesa-vulkan-drivers \
        google-noto-sans-fonts dejavu-sans-fonts python3-pillow ;;
    *) quiet apt-get install -y --no-install-recommends mesa-vulkan-drivers \
        fonts-noto-core fonts-dejavu-core python3-pil ;;
esac
check "nounn-ui headless render matches listening.png" render

if [ "$kind" = appimage ]; then
    check "nounn-asr fallback path reaches the Silero model" \
        cmp "$prefix/usr/share/nounn/fixtures/silero_vad.onnx" "$prefix/usr/share/nounn/silero_vad.onnx"
    check "runtime license is bundled" [ -s "$prefix$licenses/appimage-runtime/LICENSE" ]
else
    active=$(find /etc/udev /usr/lib/udev/rules.d /etc/xdg/autostart /etc/systemd /usr/lib/systemd \
        -name '*nounn*' ! -path /usr/lib/systemd/user/nounn.service 2> /dev/null || true)
    check "udev rule, autostart and service are off ($active)" [ -z "$active" ]

    case $kind in
        deb) quiet apt-get purge -y nounn ;;
        rpm) quiet dnf remove -y nounn ;;
    esac
    left=$(while IFS= read -r path; do
        case $path in
            *nounn*) gone "$path" || echo "$path" ;;
        esac
    done < /tmp/files)
    check "uninstall leaves nothing ($left)" [ -z "$left" ]
fi

[ "$failures" -eq 0 ] || { echo "verify: $failures check(s) failed" >&2; exit 1; }
echo "VERIFY OK ($kind)"
