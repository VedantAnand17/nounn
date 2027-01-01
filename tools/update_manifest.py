#!/usr/bin/env python3
"""Build updates.json from a complete release, or verify it with --verify --public-key KEY.

Keys are PEM Ed25519. A release without --signing-key produces only updates.json.
"""

import argparse
import base64
import hashlib
import json
import re
import subprocess
import sys
import tempfile
from datetime import datetime
from pathlib import Path
from urllib.parse import urlsplit

# Use the Homebrew OpenSSL on Apple Silicon instead of the system LibreSSL.
BREW_OPENSSL = Path("/opt/homebrew/opt/openssl@3/bin/openssl")
OPENSSL = str(BREW_OPENSSL) if BREW_OPENSSL.exists() else "openssl"


def packages(version):
    return {
        f"nounn_{version}_amd64.deb": ("linux", "x64", "deb"),
        f"nounn-{version}-1.fc44.x86_64.rpm": ("linux", "x64", "rpm"),
        f"nounn-{version}-x86_64.AppImage": ("linux", "x64", "appimage"),
        f"nounn-{version}-macos-arm64.dmg": ("macos", "arm64", "dmg"),
        f"nounn-{version}-macos-arm64.zip": ("macos", "arm64", "zip"),
        f"nounn-{version}-windows-x64.zip": ("windows", "x64", "zip"),
        f"nounn-{version}-windows-x64-setup.exe": ("windows", "x64", "setup"),
    }


def canonical(folder, version, channel, sequence, published_at, expires_at, base_url):
    if not re.fullmatch(r"\d+\.\d+\.\d+", version, re.ASCII):
        raise ValueError("expected a numeric X.Y.Z version")
    if not re.fullmatch(r"[a-z][a-z0-9-]*", channel):
        raise ValueError("invalid channel")
    if type(sequence) is not int or sequence < 1:
        raise ValueError("expected a positive sequence")
    fmt = "%Y-%m-%dT%H:%M:%SZ"
    if datetime.strptime(published_at, fmt) >= datetime.strptime(expires_at, fmt):
        raise ValueError("expiry must follow publication")
    url = urlsplit(base_url)
    if (
        url.scheme != "https"
        or not url.hostname
        or url.username
        or url.query
        or url.fragment
    ):
        raise ValueError("expected an HTTPS release URL")
    assets = []
    for name, (system, arch, kind) in sorted(packages(version).items()):
        path = folder / name
        if path.is_symlink() or not path.is_file() or not path.stat().st_size:
            raise ValueError(f"missing or empty release asset: {name}")
        with path.open("rb") as stream:
            digest = hashlib.file_digest(stream, "sha256").hexdigest()
        assets.append(
            {
                "os": system,
                "arch": arch,
                "package_type": kind,
                "filename": name,
                "url": f"{base_url.rstrip('/')}/{name}",
                "size": path.stat().st_size,
                "sha256": digest,
            }
        )
    payload = {
        "schema_version": 1,
        "channel": channel,
        "version": version,
        "sequence": sequence,
        "published_at": published_at,
        "expires_at": expires_at,
        "assets": assets,
    }
    return json.dumps(
        payload, sort_keys=True, ensure_ascii=False, separators=(",", ":")
    ).encode("utf-8")


def openssl(*args):
    return subprocess.check_output(
        [OPENSSL, *args], stdin=subprocess.DEVNULL, stderr=subprocess.PIPE
    )


def verify(folder, public_key):
    manifest = folder / "updates.json"
    signature = base64.b64decode(
        (folder / "updates.json.sig").read_bytes(), validate=True
    )
    # RFC 8410 Ed25519 SubjectPublicKeyInfo prefix and 32-byte public key.
    spki = openssl("pkey", "-pubin", "-in", public_key, "-outform", "DER")
    if (
        len(signature) != 64
        or len(spki) != 44
        or spki[:-32] != bytes.fromhex("302a300506032b6570032100")
    ):
        raise ValueError("expected Ed25519 signature and public key")
    payload = manifest.read_bytes()
    with tempfile.TemporaryDirectory() as tmp:
        raw = Path(tmp) / "signature"
        raw.write_bytes(signature)
        # OpenSSL Ed25519 needs a seekable input. Verify exactly what we parse.
        signed = Path(tmp) / manifest.name
        signed.write_bytes(payload)
        openssl(
            "pkeyutl",
            "-verify",
            "-pubin",
            "-inkey",
            public_key,
            "-rawin",
            "-in",
            signed,
            "-sigfile",
            raw,
        )
    data = json.loads(payload)
    base_url = data["assets"][0]["url"].rsplit("/", 1)[0]
    expected = canonical(
        folder,
        data["version"],
        data["channel"],
        data["sequence"],
        data["published_at"],
        data["expires_at"],
        base_url,
    )
    if expected != payload:
        raise ValueError("manifest or asset digest mismatch")


def generate(folder, payload, signing_key):
    manifest = folder / "updates.json"
    signature = folder / "updates.json.sig"
    signature.unlink(missing_ok=True)
    manifest.write_bytes(payload)
    if signing_key is not None:
        with tempfile.TemporaryDirectory() as tmp:
            public_key = Path(tmp) / "public.pem"
            public_key.write_bytes(openssl("pkey", "-in", signing_key, "-pubout"))
            raw = openssl(
                "pkeyutl", "-sign", "-inkey", signing_key, "-rawin", "-in", manifest
            )
            signature.write_bytes(base64.b64encode(raw))
            verify(folder, public_key)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--verify", action="store_true")
    keys = parser.add_mutually_exclusive_group()
    keys.add_argument("--public-key", type=Path)
    keys.add_argument("--signing-key", type=Path)
    parser.add_argument("--version")
    parser.add_argument("--base-url")
    parser.add_argument("--channel", default="stable")
    parser.add_argument("--sequence", type=int)
    parser.add_argument("--published-at")
    parser.add_argument("--expires-at")
    args = parser.parse_args()
    if args.verify:
        if not args.public_key:
            parser.error("--verify requires --public-key")
        verify(args.folder, args.public_key)
    else:
        if args.public_key or None in (
            args.version,
            args.base_url,
            args.sequence,
            args.published_at,
            args.expires_at,
        ):
            parser.error(
                "generation requires --version, --base-url, --sequence, --published-at and --expires-at"
            )
        payload = canonical(
            args.folder,
            args.version,
            args.channel,
            args.sequence,
            args.published_at,
            args.expires_at,
            args.base_url,
        )
        generate(args.folder, payload, args.signing_key)


if __name__ == "__main__":
    try:
        main()
    except (
        OSError,
        ValueError,
        KeyError,
        TypeError,
        IndexError,
        subprocess.CalledProcessError,
    ) as error:
        sys.exit(f"updates: {error}")
