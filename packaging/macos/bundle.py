#!/usr/bin/env python3
"""Build Nounn.app, a .dmg and a .zip on an Apple Silicon Mac.

Usage: bundle.py VERSION BIN_DIR OUT_DIR

BIN_DIR holds a release build of every program in PROGRAMS, and SHADERS from native/whisper/lib.
Needs the Xcode Command Line Tools and the inputs from `tools/fetch-native --ci-assets`.
Use credentials.sh to sign and notarize. Without credentials, builds are signed ad hoc.
"""

import argparse
import json
import plistlib
import re
import subprocess
import sys
import tempfile
from dataclasses import dataclass
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE.parent))
try:
    from linux.stage import notices, pinned, read
finally:
    sys.path.pop(0)

# The helpers first: the app's signature covers them.
PROGRAMS = ("nounn-ui", "nounn-asr", "nounn-whisper", "nounn")
SHADERS = "default.metallib"
MINIMUM = "15.0"
SYSTEM = ("/usr/lib/", "/System/Library/")


def info(version):
    return {
        "CFBundleDevelopmentRegion": "en",
        "CFBundleDisplayName": "Nounn",
        "CFBundleExecutable": "nounn",
        "CFBundleIconFile": "Nounn",
        "CFBundleIdentifier": "com.nounn.app",
        "CFBundleInfoDictionaryVersion": "6.0",
        "CFBundleName": "Nounn",
        "CFBundlePackageType": "APPL",
        "CFBundleShortVersionString": version,
        "CFBundleVersion": version,
        "LSApplicationCategoryType": "public.app-category.productivity",
        "LSMinimumSystemVersion": MINIMUM,
        "LSUIElement": True,
        "NSHighResolutionCapable": True,
        "NSMicrophoneUsageDescription": "Nounn records your voice while you hold the dictation key and turns it into text on this Mac.",
    }


def contents(version, bins, root=ROOT):
    """Map every path below Contents, except the icon, to its verified bytes."""
    silero = "fixtures/silero_vad.onnx"
    pins = json.loads(read(root / "tools/native-pins.json"))
    files = {
        "Info.plist": plistlib.dumps(info(version)),
        "Resources/silero_vad.onnx": pinned(
            root / silero, pins["files"][silero]["sha256"]
        ),
    }
    for name in ("models.json", "archive-policy.json"):
        files[f"Resources/{name}"] = read(root / "core/models" / name)
    for path in sorted((root / "ui/fonts").glob("*.ttf")):
        files[f"Resources/fonts/{path.name}"] = read(path)
    for name, data in notices(root).items():
        files[f"Resources/licenses/{name}"] = data
    for name in PROGRAMS:
        files[f"MacOS/{name}"] = read(bins / name)
    files[f"Resources/{SHADERS}"] = read(bins / SHADERS)
    if not files[f"Resources/{SHADERS}"].startswith(b"MTLB"):
        raise ValueError(f"{SHADERS} holds no compiled shaders")
    return files


def run(*command):
    return subprocess.run(
        [str(part) for part in command], check=True, text=True, stdout=subprocess.PIPE
    ).stdout


def check_program(path):
    """Refuse what would not start on another Mac."""
    libraries = [
        line.split(" (")[0].strip()
        for line in run("otool", "-L", path).splitlines()[1:]
    ]
    foreign = [lib for lib in libraries if not lib.startswith(SYSTEM)]
    if foreign or not libraries:
        raise ValueError(f"{path.name} links {foreign or 'nothing'}")
    if any("libarchive" in lib for lib in libraries):
        raise ValueError(f"{path.name} links the private libarchive of macOS")
    if run("lipo", "-archs", path).split() != ["arm64"]:
        raise ValueError(f"{path.name} is not an arm64 program")
    minimum = re.search(r"\bminos (\d+)\.(\d+)", run("otool", "-l", path))
    if not minimum or tuple(map(int, minimum.groups())) > tuple(
        map(int, MINIMUM.split("."))
    ):
        raise ValueError(f"{path.name} needs more than macOS {MINIMUM}")


def icon(target):
    """Render every size from the vector, instead of scaling one picture."""
    source = read(ROOT / "branding/app-icon.svg").decode()
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp) / "Nounn.iconset"
        folder.mkdir()
        for points in (16, 32, 128, 256, 512):
            for scale, suffix in ((1, ""), (2, "@2x")):
                size = f'width="{points * scale}" height="{points * scale}"'
                sized, count = re.subn(r'width="512" height="512"', size, source)
                if count != 1:
                    raise ValueError("branding/app-icon.svg has another size")
                svg = Path(tmp) / "icon.svg"
                svg.write_text(sized)
                png = folder / f"icon_{points}x{points}{suffix}.png"
                run("sips", "-s", "format", "png", svg, "--out", png)
        run("iconutil", "--convert", "icns", "--output", target, folder)


@dataclass(frozen=True)
class Signing:
    identity: str
    keychain: str
    key: str
    key_id: str
    issuer: str

    def __post_init__(self):
        if not all(vars(self).values()) or self.identity == "-":
            raise ValueError("incomplete Developer ID or notary credentials")

    def notarize(self, archive, target):
        report = json.loads(
            run(
                "xcrun",
                "notarytool",
                "submit",
                archive,
                "--key",
                self.key,
                "--key-id",
                self.key_id,
                "--issuer",
                self.issuer,
                "--wait",
                "--output-format",
                "json",
            )
        )
        if report.get("status") != "Accepted":
            raise ValueError(
                f"notary submission {report.get('id')} for {archive.name}: {report.get('status')}"
            )
        run("xcrun", "stapler", "staple", target)
        run("xcrun", "stapler", "validate", target)


def distribute(app, base, signing):
    command = ["codesign", "--force"]
    if signing:
        command.extend(
            [
                "--options",
                "runtime",
                "--timestamp",
                "--keychain",
                signing.keychain,
                "--sign",
                signing.identity,
            ]
        )
    else:
        command.extend(["--sign", "-"])
    for name in PROGRAMS[:-1]:
        run(*command, app / "Contents/MacOS" / name)
    run(*command, "--entitlements", HERE / "nounn.entitlements", app)
    run("codesign", "--verify", "--deep", "--strict", app)

    archive = ("ditto", "-c", "-k", "--sequesterRsrc", "--keepParent", app)
    if signing:
        with tempfile.TemporaryDirectory() as tmp:
            submission = Path(tmp) / "submission.zip"
            run(*archive, submission)
            signing.notarize(submission, app)
    run(*archive, base.parent / f"{base.name}.zip")
    dmg = base.parent / f"{base.name}.dmg"
    with tempfile.TemporaryDirectory() as tmp:
        run("ditto", app, Path(tmp) / app.name)
        (Path(tmp) / "Applications").symlink_to("/Applications")
        run(
            "hdiutil",
            "create",
            "-volname",
            "Nounn",
            "-srcfolder",
            tmp,
            "-fs",
            "APFS",
            "-format",
            "ULFO",
            dmg,
        )
    if signing:
        run(
            "codesign",
            "--force",
            "--timestamp",
            "--keychain",
            signing.keychain,
            "--sign",
            signing.identity,
            dmg,
        )
        signing.notarize(dmg, dmg)


def bundle(version, bins, out, signing=None):
    app = out / "Nounn.app"
    if out.exists() and any(out.iterdir()):
        raise ValueError(f"{out} is not empty")
    # Read and verify everything before the first write.
    files = contents(version, bins)
    for name, data in files.items():
        path = app / "Contents" / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        path.chmod(0o755 if name.startswith("MacOS/") else 0o644)
    for path in [app, *app.rglob("*")]:
        if path.is_dir():
            path.chmod(0o755)
    icon(app / "Contents/Resources/Nounn.icns")
    for name in PROGRAMS:
        run("strip", app / "Contents/MacOS" / name)
        check_program(app / "Contents/MacOS" / name)
    distribute(app, out / f"nounn-{version}-macos-arm64", signing)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("version")
    parser.add_argument("bins", type=Path)
    parser.add_argument("out", type=Path)
    for option in ("--identity", "--keychain", "--key", "--key-id", "--issuer"):
        parser.add_argument(option)
    args = parser.parse_args()
    try:
        credentials = (args.identity, args.keychain, args.key, args.key_id, args.issuer)
        signing = (
            Signing(*credentials) if any(c is not None for c in credentials) else None
        )
        bundle(args.version, args.bins, args.out, signing)
    except (ValueError, KeyError, OSError, subprocess.CalledProcessError) as e:
        sys.exit(f"bundle: {e}")
