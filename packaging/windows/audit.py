"""Fail the release if a program could not start, or would open a console, on a fresh Windows."""

import re
import runpy
import struct
import subprocess
import sys
from pathlib import Path

from stage import ROOT

VERSION = runpy.run_path(str(ROOT / "tools/version"))["version"]()

# Windows system libraries and the Universal CRT. Everything else has to be in the folder.
SYSTEM = re.compile(
    r"(?:advapi32|bcrypt|cfgmgr32|comctl32|comdlg32|crypt32|d3d12|dbghelp|dcomp|"
    r"dwrite|dwmapi|dxgi|gdi32|imm32|iphlpapi|kernel32|ntdll|ole32|oleaut32|"
    r"powrprof|psapi|rpcrt4|secur32|setupapi|shell32|shlwapi|user32|userenv|"
    r"version|winmm|wintrust|ws2_32|wtsapi32|avrt|ucrtbase|msvcrt|normaliz|"
    r"api-ms-win-(?:core|crt)-[a-z0-9-]+)\.dll",
    re.IGNORECASE,
)
# Comes with the graphics driver, so only a delayed import may name it.
VULKAN = "vulkan-1.dll"
WINDOWS_GUI, WINDOWS_CUI = 2, 3
# Explorer opens a console for any other program.
WINDOWED = ("nounn.exe", "nounn-ui.exe")


def subsystem(program):
    data = program.read_bytes()
    (pe,) = struct.unpack_from("<I", data, 0x3C)
    if data[pe : pe + 4] != b"PE\0\0":
        raise ValueError(f"{program} is not a Windows program")
    return struct.unpack_from("<H", data, pe + 24 + 68)[0]


def check_icon(program):
    """Locate RT_ICON and RT_GROUP_ICON in the PE32+ resource directory."""
    data = program.read_bytes()
    try:
        pe = struct.unpack_from("<I", data, 0x3C)[0]
        header = pe + 24
        if struct.unpack_from("<H", data, header)[0] != 0x20B:
            raise ValueError(f"{program.name} is not PE32+")
        count = struct.unpack_from("<H", data, pe + 6)[0]
        sections = header + struct.unpack_from("<H", data, pe + 20)[0]
        # Data directory #2 is addressed by RVA, even for a renamed section.
        rva, size = struct.unpack_from("<II", data, header + 112 + 2 * 8)
        for index in range(count):
            address, length, offset = struct.unpack_from(
                "<III", data, sections + 40 * index + 12
            )
            if not (address <= rva and rva + size <= address + length):
                continue
            root = offset + rva - address
            named, numbered = struct.unpack_from("<HH", data, root + 12)
            if 16 + 8 * (named + numbered) > size or root + size > len(data):
                break
            types = set()
            for i in range(named, named + numbered):
                kind, child = struct.unpack_from("<II", data, root + 16 + 8 * i)
                subdir = child & 0x7FFFFFFF
                if (
                    child & 0x80000000
                    and subdir + 16 <= size
                    and any(struct.unpack_from("<HH", data, root + subdir + 12))
                ):
                    types.add(kind)
            if {3, 14} <= types:
                return
            break
    except struct.error as error:
        raise ValueError(f"{program.name} has a malformed PE header") from error
    raise ValueError(
        f"{program.name} needs embedded RT_ICON and RT_GROUP_ICON resources"
    )


def product(program):
    """The name and version that SignPath compares before it signs."""
    data = program.read_bytes()
    found = []
    for key in ("ProductName", "ProductVersion"):
        _, mark, rest = data.partition(f"{key}\0".encode("utf-16-le"))
        if not mark:
            raise ValueError(f"{program.name} has no {key}")
        # Zeros align the value to four bytes, then a zero ends it.
        text = rest[:512].decode("utf-16-le", "replace").lstrip("\0")
        found.append(text.partition("\0")[0])
    return tuple(found)


def imports(binary):
    """The libraries needed to start, and those that load on first use."""
    output = subprocess.check_output(["dumpbin", "/dependents", binary], text=True)
    start, _, later = output.partition("delay load dependencies")
    return [
        [
            n.lower()
            for n in re.findall(
                r"^\s*(\S+\.dll)\s*$", part, re.IGNORECASE | re.MULTILINE
            )
        ]
        for part in (start, later)
    ]


def audit(folder):
    shipped = {p.name.lower() for p in folder.glob("*.dll")}
    programs = sorted(folder.glob("*.exe"))
    if not programs:
        raise ValueError(f"no programs in {folder}")
    for binary in [*programs, *sorted(folder.glob("*.dll"))]:
        start, later = imports(binary)
        print(f"{binary.name} imports {', '.join(start)}; later {', '.join(later)}")
        missing = [n for n in start if n not in shipped and not SYSTEM.fullmatch(n)]
        if not start or missing:
            raise ValueError(f"{binary.name} needs {missing or 'nothing at all'}")
        if (VULKAN in later) != (binary.name == "nounn-whisper.exe"):
            raise ValueError(f"unexpected Vulkan import in {binary.name}")
    for program in programs:
        kind = subsystem(program)
        print(f"{program.name} has PE subsystem {kind}", flush=True)
        if kind != (WINDOWS_GUI if program.name in WINDOWED else WINDOWS_CUI):
            raise ValueError(f"{program.name} has the wrong PE subsystem {kind}")
        if program.name in WINDOWED:
            check_icon(program)
        if (found := product(program)) != ("Nounn", VERSION):
            raise ValueError(f"{program.name} calls itself {found}")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: audit.py UNPACKED_RELEASE")
    audit(Path(sys.argv[1]))
