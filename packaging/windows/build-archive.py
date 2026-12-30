"""Build static libarchive with only the bzip2 dependency from an x64 MSVC prompt."""

import os
import runpy
import shutil
import subprocess
import tarfile
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
NATIVE = ROOT / "vendor/native"
FETCH = runpy.run_path(str(ROOT / "tools/fetch-native"))["fetch"]
ARCHIVE = {
    "url": "https://www.libarchive.org/downloads/libarchive-3.8.5.tar.gz",
    "bytes": 8523373,
    "sha256": "8a60f3a7bfd59c54ce82ae805a93dba65defd04148c3333b7eaa2102f03b7ffd",
}
BZIP = {
    "url": "https://sourceware.org/pub/bzip2/bzip2-1.0.8.tar.gz",
    "bytes": 810029,
    "sha256": "ab5a03176ee106d3f0fa90e381da478ddae405918153cca248e682cd0c4a2269",
}


def source(work, pin):
    path = NATIVE / pin["url"].split("/")[-1]
    FETCH(path, pin)
    with tarfile.open(path) as tar:
        tar.extractall(work, filter="data")
    return work / path.name.removesuffix(".tar.gz")


def build(work):
    bzip = source(work, BZIP)
    archive = source(work, ARCHIVE)
    static = NATIVE / "archive"
    static.mkdir(exist_ok=True)
    files = [
        "blocksort",
        "huffman",
        "crctable",
        "randtable",
        "compress",
        "decompress",
        "bzlib",
    ]
    subprocess.run(
        ["cl", "/nologo", "/O2", "/MD", "/c", *(bzip / f"{s}.c" for s in files)],
        check=True,
        cwd=work,
    )
    lib = static / "bz2.lib"
    subprocess.run(
        ["lib.exe", "/NOLOGO", f"/OUT:{lib}", *work.glob("*.obj")], check=True
    )
    disabled = [
        "OPENSSL",
        "LIBB2",
        "LZ4",
        "LZMA",
        "ZSTD",
        "ZLIB",
        "LIBXML2",
        "EXPAT",
        "WIN32_XMLLITE",
        "PCREPOSIX",
        "PCRE2POSIX",
        "CNG",
        "TAR",
        "CPIO",
        "CAT",
        "UNZIP",
        "ICONV",
        "TEST",
    ]
    out = work / "build"
    subprocess.run(
        [
            "cmake",
            "-S",
            archive,
            "-B",
            out,
            "-G",
            "Ninja",
            "-DCMAKE_BUILD_TYPE=Release",
            "-DBUILD_SHARED_LIBS=OFF",
            f"-DBZIP2_INCLUDE_DIR={bzip}",
            f"-DBZIP2_LIBRARY_RELEASE={lib}",
            *(f"-DENABLE_{key}=OFF" for key in disabled),
        ],
        check=True,
    )
    subprocess.run(["cmake", "--build", out, "--target", "archive_static"], check=True)
    shutil.copyfile(out / "libarchive/archive.lib", static / "archive.lib")
    for header in ("archive.h", "archive_entry.h"):
        shutil.copyfile(archive / "libarchive" / header, static / header)
    if "GITHUB_ENV" in os.environ:
        with open(os.environ["GITHUB_ENV"], "a", encoding="utf-8") as env:
            for key in ("INCLUDE", "LIB"):
                print(f"{key}={static};{os.environ[key]}", file=env)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        build(Path(directory))
