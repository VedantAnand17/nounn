"""Usage: python packaging/windows/build-zip.py BIN_DIR OUT_DIR"""

import hashlib
import runpy
import sys
import tempfile
import zipfile
from pathlib import Path

from stage import ROOT, stage

VERSION = runpy.run_path(str(ROOT / "tools/version"))["version"]()


def build(bins, output):
    name = f"nounn-{VERSION}-windows-x64"
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as tmp:
        folder = Path(tmp) / name
        stage(bins, folder)
        path = Path(tmp) / f"{name}.zip"
        with zipfile.ZipFile(path, "w") as archive:
            for member in sorted(folder.rglob("*")):
                if member.is_file():
                    info = zipfile.ZipInfo(member.relative_to(tmp).as_posix())
                    archive.writestr(info, member.read_bytes(), zipfile.ZIP_DEFLATED, 9)
        with zipfile.ZipFile(path) as archive:
            if archive.testzip() is not None:
                raise ValueError("Windows archive failed its integrity check")
            for member in archive.namelist():
                print(member)
        digest = hashlib.sha256(path.read_bytes()).hexdigest()
        (output / "SHA256SUMS.txt").write_text(
            f"{digest}  {path.name}\n", encoding="ascii", newline="\n"
        )
        return path.replace(output / path.name)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    print(build(Path(sys.argv[1]), Path(sys.argv[2])))
