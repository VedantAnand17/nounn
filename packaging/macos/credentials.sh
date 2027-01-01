#!/bin/bash
# Usage: credentials.sh VERSION BIN_DIR OUT_DIR
# Keep the keychain and the App Store Connect key alive only while bundling.
set +x
set -euo pipefail
bundle="$(dirname "$0")/bundle.py"
count=0
for name in APPLE_CERTIFICATE_P12_BASE64 APPLE_CERTIFICATE_PASSWORD APPLE_API_KEY_BASE64 APPLE_API_KEY_ID APPLE_API_ISSUER_ID; do
    if [[ -n ${!name:-} ]]; then count=$((count + 1)); fi
done
if [[ $count == 0 ]]; then
    exec python3 "$bundle" "$@"
elif [[ $count != 5 ]]; then
    echo "Developer ID certificate, password, API key, key ID and issuer ID must all be supplied" >&2
    exit 1
fi

umask 077
# On macOS, bare mktemp -d can prefer the Darwin user temp directory over TMPDIR.
tmp=$(mktemp -d "${TMPDIR:-/tmp}/nounn.XXXXXXXXXX")
chain="$tmp/nounn.keychain-db"
key="$tmp/AuthKey.p8"
cleanup() {
    security delete-keychain "$chain" >/dev/null 2>&1 || true
    rm -rf "$tmp"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM
printf '%s' "$APPLE_CERTIFICATE_P12_BASE64" | base64 --decode > "$tmp/id.p12"
printf '%s' "$APPLE_API_KEY_BASE64" | base64 --decode > "$key"
unset APPLE_CERTIFICATE_P12_BASE64 APPLE_API_KEY_BASE64
password=$(openssl rand -hex 32)
security create-keychain -p "$password" "$chain"
security set-keychain-settings -lut 14400 "$chain"
security unlock-keychain -p "$password" "$chain"
security import "$tmp/id.p12" -k "$chain" -P "$APPLE_CERTIFICATE_PASSWORD" -T /usr/bin/codesign
unset APPLE_CERTIFICATE_PASSWORD
rm "$tmp/id.p12"
security set-key-partition-list -S apple-tool:,apple:,codesign: -s -k "$password" "$chain" >/dev/null
identity=$(security find-identity -v -p codesigning "$chain" | awk '/"Developer ID Application: / {print $2}')
[[ $identity =~ ^[[:xdigit:]]{40}$ ]] || { echo "Expected exactly one Developer ID Application identity" >&2; exit 1; }
umask 022
python3 "$bundle" "$@" --identity "$identity" --keychain "$chain" \
    --key "$key" --key-id "$APPLE_API_KEY_ID" --issuer "$APPLE_API_ISSUER_ID"
if [[ -n ${GITHUB_OUTPUT:-} ]]; then echo 'verify=--signed' >> "$GITHUB_OUTPUT"; fi
