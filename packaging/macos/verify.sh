#!/bin/sh
# Usage: verify.sh PACKAGE VERSION [--signed]
# Install Nounn.app from a .dmg or .zip into a temporary folder, check it, start it and quit it again.
# Does not cover the microphone, the shortcut and pasting: they need permissions that only a person can give.
set -eu

[ $# -eq 2 ] || { [ $# -eq 3 ] && [ "$3" = --signed ]; } || { sed -n '2,3p' "$0" >&2; exit 2; }
package=$1 version=$2
# A socket path holds 103 bytes at most, too few for the usual $TMPDIR.
work=$(mktemp -d /tmp/nounn.XXXXXX)
pid=''
cleanup() {
    [ -z "$pid" ] || kill "$pid" 2> /dev/null || true
    hdiutil detach -quiet "$work/volume" 2> /dev/null || true
    rm -rf "$work"
}
trap cleanup EXIT

fail() { echo "FAIL  $1" >&2; exit 1; }
same() { # DESCRIPTION EXPECTED ACTUAL
    [ "$2" = "$3" ] || fail "$1: expected '$2', got '$3'"
    echo "ok    $1"
}

developer_id() {
    details=$(codesign --display --verbose=4 "$1" 2>&1) || fail "signature details for $1"
    echo "$details" | grep -q '^Authority=Developer ID Application: ' || fail "Developer ID for $1"
    if [ "$2" = executable ]; then
        echo "$details" | grep -Eq 'flags=.*[(,]runtime[,)]' || fail "hardened runtime for $1"
    fi
}

case $package in
    *.dmg)
        if [ "${3:-}" = --signed ]; then
            codesign --verify --strict "$package"
            developer_id "$package" image
            xcrun stapler validate "$package"
            spctl --assess --type open --context context:primary-signature --verbose "$package"
        fi
        hdiutil attach -quiet -nobrowse -readonly -mountpoint "$work/volume" "$package"
        same "the image offers Applications" /Applications "$(readlink "$work/volume/Applications")"
        ditto "$work/volume/Nounn.app" "$work/Nounn.app"
        ;;
    *.zip) ditto -x -k "$package" "$work" ;;
    *) echo "verify: unknown package type: $package" >&2; exit 2 ;;
esac

app=$work/Nounn.app
programs=$app/Contents/MacOS
codesign --verify --deep --strict "$app" || fail "signature"
if [ "${3:-}" = --signed ]; then
    developer_id "$app" executable
    for program in "$programs"/*; do
        developer_id "$program" executable
    done
    xcrun stapler validate "$app"
    spctl --assess --type execute --verbose "$app"
fi
echo "ok    signature"
same "bundle version" "$version" \
    "$(plutil -extract CFBundleShortVersionString raw "$app/Contents/Info.plist")"
same "nounn --version" "nounn $version" "$("$programs/nounn" --version)"
same "nounn-ui draws the pill" "pill 220x40 pen 118x32" "$("$programs/nounn-ui" --headless-pill)"

# An empty model makes the worker set up the GPU, load the shaders and then give up.
mkdir "$work/model" "$work/alone"
: > "$work/model/empty.bin"
setup() { # PROGRAM: prints its errors about Metal
    "$1" --warmup "$work/model" 2>&1 | grep -i metal || true
}
[ -s "$app/Contents/Resources/default.metallib" ] || fail "no compiled Metal shaders"
begin=$(date +%s)
errors=$(setup "$programs/nounn-whisper")
seconds=$(($(date +%s) - begin))
[ -z "$errors" ] || { echo "$errors" >&2; fail "nounn-whisper cannot load its shaders"; }
# Compiling them takes 20 s here.
[ "$seconds" -lt 10 ] || fail "nounn-whisper took $seconds s to load its shaders"
# The same program outside the app has no shaders and must say so, or the check above proves nothing.
cp "$programs/nounn-whisper" "$work/alone"
[ -n "$(setup "$work/alone/nounn-whisper")" ] || fail "nounn-whisper does not miss absent shaders"
echo "ok    nounn-whisper loads its compiled shaders ($seconds s)"

# Its own HOME keeps this away from an installed Nounn and its data.
mkdir "$work/home"
socket="$work/home/Library/Application Support/Nounn/nounn.sock"
listening() {
    tries=0
    until [ -S "$socket" ]; do
        [ -z "$pid" ] || kill -0 "$pid" 2> /dev/null || { cat "$work/log" >&2; fail "nounn left while starting"; }
        tries=$((tries + 1))
        [ "$tries" -lt 100 ] || { cat "$work/log" >&2; fail "nounn opened no socket"; }
        sleep 0.2
    done
}

HOME=$work/home "$programs/nounn" 2> "$work/log" &
pid=$!
listening
echo "ok    nounn starts"
! grep -q 'missing or damaged' "$work/log" || fail "nounn does not find its speech detector"
HOME=$work/home "$programs/nounn" --quit || { cat "$work/log" >&2; fail "nounn --quit"; }
status=0
wait "$pid" || status=$?
pid=''
same "nounn quits when asked" 0 "$status"

# The way Finder starts it, which also needs a valid Info.plist and signature.
rm -f "$socket"
open -n --env "HOME=$work/home" --stderr "$work/log" "$app"
listening
HOME=$work/home "$programs/nounn" --quit || { cat "$work/log" >&2; fail "nounn --quit after open"; }
echo "ok    open starts it"
echo "VERIFY OK ($(basename "$package"))"
