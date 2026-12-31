"""Offline packaging tests with stub programs: python3 packaging/macos/test_packaging.py"""

import plistlib
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import bundle

VERSION = "0.2.1"
EXPECTED = {
    "Info.plist",
    "MacOS/nounn",
    "MacOS/nounn-asr",
    "MacOS/nounn-qwen-asr",
    "MacOS/nounn-ui",
    "MacOS/nounn-whisper",
    "Resources/archive-policy.json",
    "Resources/default.metallib",
    "Resources/fonts/FamiljenGrotesk-Bold.ttf",
    "Resources/fonts/FamiljenGrotesk-Regular.ttf",
    "Resources/fonts/FamiljenGrotesk-SemiBold.ttf",
    "Resources/licenses/LICENSE",
    "Resources/licenses/THIRD_PARTY.md",
    "Resources/licenses/blood/LICENSE",
    "Resources/licenses/blood/THIRD-PARTY-NOTICES.md",
    "Resources/licenses/blood/UNICODE-LICENSE.txt",
    "Resources/licenses/docs/licenses/Apache-2.0.txt",
    "Resources/licenses/docs/licenses/bzip2.txt",
    "Resources/licenses/docs/licenses/familjen-grotesk.txt",
    "Resources/licenses/docs/licenses/kissfft.txt",
    "Resources/licenses/docs/licenses/libarchive.txt",
    "Resources/licenses/docs/licenses/spirv-headers.txt",
    "Resources/licenses/docs/licenses/utf8proc.md",
    "Resources/licenses/onnxruntime/ThirdPartyNotices.txt",
    "Resources/models.json",
    "Resources/silero_vad.onnx",
}


class Packaging(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.tmp = Path(folder.name)
        self.bins = self.tmp / "bins"
        self.bins.mkdir()
        (self.bins / bundle.SHADERS).write_bytes(b"MTLB")

    def stubs(self, *flags):
        for name in bundle.PROGRAMS:
            subprocess.run(
                ["cc", *flags, "-x", "c", "-", "-o", self.bins / name],
                input="int main(void) { return 0; }\n",
                text=True,
                check=True,
            )

    def test_contents(self):
        for name in bundle.PROGRAMS:
            (self.bins / name).write_bytes(b"program")
        files = bundle.contents(VERSION, self.bins)
        self.assertEqual(set(files), EXPECTED)
        info = plistlib.loads(files["Info.plist"])
        self.assertEqual(info["CFBundleIdentifier"], "com.nounn.app")
        self.assertEqual(info["CFBundleShortVersionString"], VERSION)
        self.assertIs(info["LSUIElement"], True)
        self.assertTrue(info["NSMicrophoneUsageDescription"])

    def test_needs_compiled_shaders(self):
        for name in bundle.PROGRAMS:
            (self.bins / name).write_bytes(b"program")
        shaders = self.bins / bundle.SHADERS
        shaders.write_bytes(b"kernel void f() {}")
        with self.assertRaisesRegex(ValueError, "no compiled shaders"):
            bundle.contents(VERSION, self.bins)
        shaders.unlink()
        with self.assertRaisesRegex(ValueError, "missing .*default.metallib"):
            bundle.contents(VERSION, self.bins)

    def test_rejects_a_missing_program_before_writing(self):
        out = self.tmp / "out"
        with self.assertRaisesRegex(ValueError, "missing .*nounn-ui"):
            bundle.bundle(VERSION, self.bins, out)
        self.assertFalse(out.exists())

    @unittest.skipUnless(sys.platform == "darwin", "needs macOS")
    def test_images(self):
        self.stubs("-mmacosx-version-min=15.0")
        out = self.tmp / "out"
        bundle.bundle(VERSION, self.bins, out)
        name = f"nounn-{VERSION}-macos-arm64"
        self.assertEqual(
            {p.name for p in out.iterdir()},
            {"Nounn.app", f"{name}.dmg", f"{name}.zip"},
        )
        app = out / "Nounn.app/Contents"
        files = {str(p.relative_to(app)) for p in app.rglob("*") if p.is_file()}
        self.assertEqual(
            files, EXPECTED | {"Resources/Nounn.icns", "_CodeSignature/CodeResources"}
        )
        self.assertEqual((app / "Resources/Nounn.icns").read_bytes()[:4], b"icns")

    @unittest.skipUnless(sys.platform == "darwin", "needs macOS")
    def test_rejects_programs_that_need_this_mac(self):
        library = self.tmp / "libforeign.dylib"
        subprocess.run(
            ["cc", "-dynamiclib", "-x", "c", "/dev/null", "-o", library], check=True
        )
        self.stubs("-mmacosx-version-min=15.0", f"-Wl,-needed_library,{library}")
        with self.assertRaisesRegex(ValueError, "links .*libforeign"):
            bundle.check_program(self.bins / "nounn")
        self.stubs("-mmacosx-version-min=15.4")
        with self.assertRaisesRegex(ValueError, "needs more than macOS"):
            bundle.check_program(self.bins / "nounn")


if __name__ == "__main__":
    unittest.main()
