#!/usr/bin/env python3
"""Stage the file tree shared by the .deb, .rpm and AppImage.

Usage: stage.py BIN_DIR OUT_ROOT

BIN_DIR holds a release build of every program in PROGRAMS.
Needs strip, patchelf and the inputs from `tools/fetch-native --ci-assets`.
"""

import hashlib
import json
import os
import re
import subprocess
import sys
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
PROGRAMS = (
    "nounn",
    "nounn-keys",
    "nounn-asr",
    "nounn-whisper",
    "nounn-ui",
)
BLOOD_NOTICES = ("LICENSE", "THIRD-PARTY-NOTICES.md", "UNICODE-LICENSE.txt")
WGPU_ZIP = "wgpu-linux-x86_64-release.zip"


def read(path):
    if not path.is_file():
        raise ValueError(f"missing {path}")
    return path.read_bytes()


def pinned(path, sha256):
    data = read(path)
    actual = hashlib.sha256(data).hexdigest()
    if actual != sha256:
        raise ValueError(f"{path}: SHA-256 is {actual}, expected {sha256}")
    return data


def notices(root):
    """Map every license and notice, also those for the macOS app, to its verified bytes."""
    native = root / "vendor/native"
    pins = json.loads(read(root / "tools/native-pins.json"))
    third_party = read(root / "THIRD_PARTY.md")
    onnx = "ThirdPartyNotices.txt"
    files = {
        "LICENSE": read(root / "LICENSE"),
        "THIRD_PARTY.md": third_party,
        f"onnxruntime/{onnx}": pinned(native / onnx, pins["ci"][onnx]["sha256"]),
    }
    for path in sorted((root / "docs/licenses").iterdir()):
        files[f"docs/licenses/{path.name}"] = read(path)
    for name in BLOOD_NOTICES:
        data = read(native / "blood" / name)
        row = f"| `{name}` | `{hashlib.sha256(data).hexdigest()}` |"
        if row.encode() not in third_party:
            raise ValueError(f"blood/{name} does not match its hash in THIRD_PARTY.md")
        files[f"blood/{name}"] = data
    return files


def assets(root):
    """Map every installed path except the programs to its verified bytes."""
    native = root / "vendor/native"
    pins = json.loads(read(root / "tools/native-pins.json"))
    zip_path = native / WGPU_ZIP
    pinned(zip_path, pins["ci"][WGPU_ZIP]["sha256"])
    with zipfile.ZipFile(zip_path) as archive:
        wgpu = archive.read("lib/libwgpu_native.so")

    silero = "fixtures/silero_vad.onnx"
    share = "usr/share/nounn"
    files = {
        "usr/lib/nounn/libwgpu_native.so": wgpu,
        f"{share}/silero_vad.onnx": pinned(
            root / silero, pins["files"][silero]["sha256"]
        ),
        f"{share}/models.json": read(root / "core/models/models.json"),
        f"{share}/archive-policy.json": read(root / "core/models/archive-policy.json"),
        f"{share}/70-nounn-evdev.rules": read(HERE / "70-nounn-evdev.rules"),
        f"{share}/71-nounn-uinput.rules": read(HERE / "71-nounn-uinput.rules"),
        f"{share}/autostart/nounn.desktop": read(HERE / "nounn-autostart.desktop"),
        "usr/share/applications/nounn.desktop": read(HERE / "nounn.desktop"),
        "usr/share/icons/hicolor/scalable/apps/nounn.svg": read(HERE / "nounn.svg"),
        "usr/lib/systemd/user/nounn.service": read(HERE / "nounn.service"),
    }
    for name, data in notices(root).items():
        files[f"usr/share/licenses/nounn/{name}"] = data
    for path in sorted((root / "ui/fonts").glob("*.ttf")):
        files[f"{share}/fonts/{path.name}"] = read(path)
    return files


def audit_elf(root):
    """Inspect dependencies, excluding versions a shared library defines itself."""
    for path in sorted(root.rglob("*")):
        if not path.is_file():
            continue
        with path.open("rb") as stream:
            if stream.read(4) != b"\x7fELF":
                continue
        report = subprocess.check_output(
            ["readelf", "--wide", "--version-info", path],
            env=dict(os.environ, LC_ALL="C"),
            text=True,
        )
        maxima = {"GLIBC": (), "GLIBCXX": ()}
        needs = False
        for line in report.splitlines():
            if line.startswith("Version "):
                needs = line.startswith("Version needs section")
            if needs and (
                match := re.search(r"Name: (GLIBC(?:XX)?)_(\d+(?:\.\d+)+)\b", line)
            ):
                lib, version = match.groups()
                maxima[lib] = max(maxima[lib], tuple(map(int, version.split("."))))
        print(
            path.relative_to(root),
            *(f"{k}_{'.'.join(map(str, v)) or 'none'}" for k, v in maxima.items()),
        )
        if maxima["GLIBC"] > (2, 39):
            raise ValueError(
                f"{path} requires GLIBC_{'.'.join(map(str, maxima['GLIBC']))} above 2.39"
            )


def stage(bins, out, root=ROOT):
    if out.exists() and any(out.iterdir()):
        raise ValueError(f"{out} is not empty")
    # Read and verify everything before the first write.
    files = assets(root)
    programs = {f"usr/bin/{name}": read(bins / name) for name in PROGRAMS}
    for name, data in (files | programs).items():
        path = out / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        path.chmod(0o755 if name in programs else 0o644)
    for path in [out, *out.rglob("*")]:
        if path.is_dir():
            path.chmod(0o755)
    # Strip first: stripping a patched ELF can corrupt it.
    subprocess.run(
        ["strip", "--strip-unneeded", *(out / p for p in programs)], check=True
    )
    # Blood's ui package links with /usr/local/lib. This works at any install prefix.
    rpath = ["patchelf", "--set-rpath", "$ORIGIN/../lib/nounn"]
    subprocess.run([*rpath, out / "usr/bin/nounn-ui"], check=True)
    audit_elf(out)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    try:
        stage(Path(sys.argv[1]), Path(sys.argv[2]))
    except (ValueError, KeyError, OSError, subprocess.CalledProcessError) as e:
        sys.exit(f"stage: {e}")
