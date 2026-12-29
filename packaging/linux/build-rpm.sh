#!/bin/sh
# Usage: build-rpm.sh VERSION BIN_DIR OUT_DIR
set -eu
[ $# -eq 3 ] || { sed -n '2p' "$0" >&2; exit 2; }
version=$1
here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
bins=$(CDPATH='' cd -- "$2" && pwd)
mkdir -p -- "$3"
out=$(CDPATH='' cd -- "$3" && pwd)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
trap 'exit 1' HUP INT TERM

rpmbuild -bb --target x86_64 \
    --define "_topdir $work" \
    --define "_rpmdir $out" \
    --define "_build_name_fmt %%{NAME}-%%{VERSION}-%%{RELEASE}.%%{ARCH}.rpm" \
    --define "nounn_version $version" \
    --define "nounn_bins $bins" \
    --define "nounn_packaging $here" \
    "$here/nounn.spec"
