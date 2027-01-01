"""Run after fetching the native inputs and copying the verified Blood notices."""

import hashlib
import runpy
import struct
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

import audit
import stage

build = runpy.run_path(str(stage.HERE / "build-zip.py"))["build"]


class StageTests(unittest.TestCase):
    @unittest.skipUnless(sys.platform == "win32", "needs the Visual C++ runtime")
    def test_complete_release(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for name in stage.PROGRAMS:
                (root / f"{name}.exe").write_bytes(name.encode())
            target = build(root, root)
            self.assertEqual(
                (root / "SHA256SUMS.txt").read_text(),
                f"{hashlib.sha256(target.read_bytes()).hexdigest()}  {target.name}\n",
            )
            with zipfile.ZipFile(target) as archive:
                paths = {n.removeprefix(f"{target.stem}/") for n in archive.namelist()}
                self.assertEqual(
                    {f"{n}.exe" for n in stage.PROGRAMS},
                    {n for n in paths if n.endswith(".exe")},
                )
                self.assertEqual(
                    set(stage.RUNTIME), {n for n in paths if n.endswith(".dll")}
                )
                self.assertEqual(sum(n.endswith(".ttf") for n in paths), 3)
                for name in (
                    "models.json",
                    "archive-policy.json",
                    "silero_vad.onnx",
                    "README-WINDOWS.txt",
                    "licenses/LICENSE",
                    "licenses/THIRD_PARTY.md",
                    "licenses/msvc-runtime.txt",
                    "licenses/msvc-redist.txt",
                    "licenses/onnxruntime/ThirdPartyNotices.txt",
                    "licenses/docs/licenses/bzip2.txt",
                    "licenses/docs/licenses/libarchive.txt",
                ):
                    self.assertIn(name, paths)
                for name in stage.BLOOD_NOTICES:
                    self.assertIn(f"licenses/blood/{name}", paths)
                icon = archive.read(f"{target.stem}/nounn.ico")
                self.assertEqual(struct.unpack_from("<HHH", icon), (0, 1, 4))
                for i, size in enumerate((16, 32, 48, 256)):
                    offset = struct.unpack_from("<I", icon, 18 + i * 16)[0]
                    self.assertEqual(
                        struct.unpack_from(">II", icon, offset + 16), (size, size)
                    )

    def test_authenticode_uses_windows_system_library(self):
        self.assertIsNotNone(audit.SYSTEM.fullmatch("WINTRUST.dll"))
        self.assertIsNone(audit.SYSTEM.fullmatch("wintrust-extra.dll"))

    def test_embedded_icon_resource_types(self):
        data = bytearray(1024)
        pe = 64
        header = pe + 24
        struct.pack_into("<I", data, 0x3C, pe)
        struct.pack_into("<4sHH", data, pe, b"PE\0\0", 0x8664, 1)
        struct.pack_into("<H", data, pe + 20, 240)
        struct.pack_into("<H", data, header, 0x20B)
        struct.pack_into("<H", data, header + 68, audit.WINDOWS_GUI)
        struct.pack_into("<II", data, header + 128, 0x1020, 128)
        struct.pack_into("<III", data, header + 240 + 12, 0x1000, 512, 512)
        root = 512 + 32
        struct.pack_into("<H", data, root + 14, 2)
        for child in (32, 56):
            struct.pack_into("<H", data, root + child + 14, 1)
        with tempfile.TemporaryDirectory() as tmp:
            program = Path(tmp) / "nounn.exe"
            for first, second in ((3, 14), (3, 16), (14, 16)):
                struct.pack_into(
                    "<IIII", data, root + 16, first, 0x80000020, second, 0x80000038
                )
                program.write_bytes(data)
                self.assertEqual(audit.subsystem(program), audit.WINDOWS_GUI)
                if second == 14:
                    audit.check_icon(program)
                else:
                    with self.assertRaisesRegex(ValueError, "RT_ICON"):
                        audit.check_icon(program)

    def test_no_partial_release(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for name in stage.PROGRAMS[1:]:
                (root / f"{name}.exe").write_bytes(name.encode())
            with self.assertRaises(FileNotFoundError):
                build(root, root)
            self.assertFalse(list(root.glob("*.zip")))
