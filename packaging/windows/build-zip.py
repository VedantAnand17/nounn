"""Usage: python packaging/windows/build-zip.py BIN_DIR OUT_DIR"""

import hashlib
import re
import sys
import tempfile
import zipfile
from pathlib import Path

from stage import ROOT, stage


def build(bins, output):
    shell = (ROOT / "app/shell/start.blood").read_text(encoding="utf-8")
    (version,) = re.findall(r'^const VERSION: str = "([0-9.]+)"$', shell, re.MULTILINE)
    name = f"nounn-{version}-windows-x64"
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
