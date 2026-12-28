"""Build tiny, deterministic adversarial tarballs without extracting anything."""

import io
import sys
import tarfile
from pathlib import Path


def build(root: Path, scenario: str) -> None:
    payload = b"abc"
    mode = "w" if scenario == "plain" else "w:bz2"
    with tarfile.open(root / scenario, mode=mode) as archive:
        for name in ("root/", "root/extra/"):
            directory = tarfile.TarInfo(name)
            directory.type = tarfile.DIRTYPE
            archive.addfile(directory)
        expected = tarfile.TarInfo("root/model")
        expected.size = len(payload)
        expected.mode = 0o777
        archive.addfile(expected, io.BytesIO(payload))
        extra = tarfile.TarInfo("root/extra/readme")
        extra.size = len(payload)
        archive.addfile(extra, io.BytesIO(payload))
        if scenario in {"good", "plain"}:
            return
        if scenario == "duplicate":
            archive.addfile(expected, io.BytesIO(payload))
            return
        entry = tarfile.TarInfo("root/link")
        if scenario in {"hard", "symlink"}:
            entry.type = tarfile.LNKTYPE if scenario == "hard" else tarfile.SYMTYPE
            entry.linkname = "../outside"
        elif scenario == "device":
            entry.type = tarfile.CHRTYPE
        elif scenario == "pax":
            entry.pax_headers = {"path": "root/../outside"}
        else:
            entry.name = {
                "traversal": "root/../outside",
                "absolute": "/root/model",
                "backslash": r"root/..\outside",
                "unknown": "root/file",
                "drive": "C:/root/file",
                "dot": "root/./model",
                "empty": "root//model",
            }[scenario]
        archive.addfile(entry)


if __name__ == "__main__":
    for case in sys.argv[2:]:
        build(Path(sys.argv[1]), case)
