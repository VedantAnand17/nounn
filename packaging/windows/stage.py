"""Usage: python packaging/windows/stage.py BIN_DIR OUT_DIR"""

import hashlib
import json
import os
import sys
from pathlib import Path

from icon import icon

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
PROGRAMS = ("nounn", "nounn-ui", "nounn-asr", "nounn-whisper", "nounn-qwen-asr")
# `audit.py` fails a release that needs a Visual C++ library beyond these.
RUNTIME = ("msvcp140.dll", "msvcp140_1.dll", "vcruntime140.dll", "vcruntime140_1.dll")
BLOOD_NOTICES = ("LICENSE", "THIRD-PARTY-NOTICES.md", "UNICODE-LICENSE.txt")


def pinned(path, pin):
    data = path.read_bytes()
    if len(data) != pin["bytes"] or hashlib.sha256(data).hexdigest() != pin["sha256"]:
        raise ValueError(f"invalid size or SHA-256 for {path}")
    return data


def runtime():
    """The redistributable copies that belong to the compiler in this MSVC prompt."""
    (folder,) = Path(os.environ["VCToolsRedistDir"], "x64").glob("Microsoft.VC*.CRT")
    files = {name: (folder / name).read_bytes() for name in RUNTIME}
    # Microsoft's own list of what may be shipped, and under which terms.
    terms = Path(os.environ["VCToolsRedistDir"]).parents[3] / "Licenses/1033/Redist.txt"
    files["licenses/msvc-redist.txt"] = terms.read_bytes()
    return files


def assets(root):
    native = root / "vendor/native"
    pins = json.loads((root / "tools/native-pins.json").read_bytes())
    silero = "fixtures/silero_vad.onnx"
    notices = "ThirdPartyNotices.txt"
    files = {
        "silero_vad.onnx": pinned(root / silero, pins["files"][silero]),
        "models.json": (root / "core/models/models.json").read_bytes(),
        "archive-policy.json": (root / "core/models/archive-policy.json").read_bytes(),
        "README-WINDOWS.txt": (HERE / "README-WINDOWS.txt").read_bytes(),
        "licenses/msvc-runtime.txt": (HERE / "msvc-runtime.txt").read_bytes(),
        "nounn.ico": icon(root / "branding/app-icon.svg"),
        "licenses/LICENSE": (root / "LICENSE").read_bytes(),
        "licenses/THIRD_PARTY.md": (root / "THIRD_PARTY.md").read_bytes(),
        f"licenses/onnxruntime/{notices}": pinned(
            native / notices, pins["ci"][notices]
        ),
        "licenses/LICENSE.whisper.cpp": (
            root / "native/whisper/lib/LICENSE.whisper.cpp"
        ).read_bytes(),
    }
    for path in sorted((root / "docs/licenses").iterdir()):
        files[f"licenses/docs/licenses/{path.name}"] = path.read_bytes()
    for weight in ("Regular", "SemiBold", "Bold"):
        name = f"FamiljenGrotesk-{weight}.ttf"
        files[f"fonts/{name}"] = (root / "ui/fonts" / name).read_bytes()
    for name in BLOOD_NOTICES:
        data = (native / "blood" / name).read_bytes()
        row = f"| `{name}` | `{hashlib.sha256(data).hexdigest()}` |"
        if row.encode() not in files["licenses/THIRD_PARTY.md"]:
            raise ValueError(f"unexpected Blood notice {name}")
        files[f"licenses/blood/{name}"] = data
    return files


def stage(bins, out, root=ROOT):
    if out.exists() and any(out.iterdir()):
        raise ValueError(f"{out} is not empty")
    files = {f"{name}.exe": (bins / f"{name}.exe").read_bytes() for name in PROGRAMS}
    files.update(runtime())
    files.update(assets(root))
    for name, data in files.items():
        target = out / name
        target.parent.mkdir(parents=True, exist_ok=True)
        with target.open("xb") as stream:
            stream.write(data)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    stage(Path(sys.argv[1]), Path(sys.argv[2]))
