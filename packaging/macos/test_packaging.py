"""Offline packaging tests with stub programs: python3 packaging/macos/test_packaging.py"""

import os
import plistlib
import subprocess
import sys
import tempfile
import unittest
from base64 import b64encode
from pathlib import Path
from textwrap import dedent
from unittest.mock import patch

import bundle

VERSION = "0.2.1"
EXPECTED = {
    "Info.plist",
    "MacOS/nounn",
    "MacOS/nounn-asr",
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

    def test_partial_credentials_fail_before_packaging(self):
        with self.assertRaisesRegex(ValueError, "incomplete"):
            bundle.Signing("Developer ID", "chain", "key", "", "issuer")
        result = subprocess.run(
            [bundle.HERE / "credentials.sh", VERSION, self.bins, self.tmp / "out"],
            env={"PATH": os.environ["PATH"], "APPLE_API_KEY_ID": "partial"},
            check=False,
            capture_output=True,
            text=True,
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("must all be supplied", result.stderr)
        self.assertFalse((self.tmp / "out").exists())

    def test_import_failure_cleans_up_credentials(self):
        private = self.tmp / "private"
        private.mkdir()
        security = self.bins / "security"
        security.write_text(
            dedent("""\
                #!/usr/bin/env python3
                import os, stat, sys
                from pathlib import Path

                with open(os.environ["LOG"], "a") as log:
                    print(sys.argv[1], file=log)
                    if sys.argv[1] == "import":
                        cert = Path(sys.argv[2])
                        key = cert.with_name("AuthKey.p8")
                        if cert.parent.parent != Path(os.environ["TMPDIR"]):
                            sys.exit("credentials outside TMPDIR")
                        for path, expected in ((cert, b"certificate"), (key, b"api")):
                            if stat.S_IMODE(path.stat().st_mode) != 0o600:
                                sys.exit(f"expected mode 0600 for {path}")
                            if path.read_bytes() != expected:
                                sys.exit(f"incorrectly decoded {path}")
                        sys.exit(42)
            """)
        )
        security.chmod(0o755)
        log = self.tmp / "log"
        result = subprocess.run(
            [bundle.HERE / "credentials.sh", VERSION, self.bins, self.tmp / "out"],
            env={
                "PATH": f"{self.bins}:{os.environ['PATH']}",
                "TMPDIR": str(private),
                "LOG": str(log),
                "APPLE_CERTIFICATE_P12_BASE64": b64encode(b"certificate").decode(),
                "APPLE_CERTIFICATE_PASSWORD": "password",
                "APPLE_API_KEY_BASE64": b64encode(b"api").decode(),
                "APPLE_API_KEY_ID": "id",
                "APPLE_API_ISSUER_ID": "issuer",
            },
            check=False,
        )
        self.assertEqual(result.returncode, 42)
        self.assertEqual(
            log.read_text().splitlines()[-2:], ["import", "delete-keychain"]
        )
        self.assertEqual(list(private.iterdir()), [])

    def test_signing_order_and_stapled_release(self):
        app = self.tmp / "Nounn.app"
        signing = bundle.Signing("identity", "chain", "key", "id", "issuer")
        with patch.object(bundle, "run", return_value='{"status":"Accepted"}') as run:
            bundle.distribute(app, self.tmp / "release", signing)
        calls = [call.args for call in run.call_args_list]
        signed = [c for c in calls if c[:2] == ("codesign", "--force")]
        dmg = self.tmp / "release.dmg"
        self.assertEqual(
            [c[-1] for c in signed],
            [
                *(app / "Contents/MacOS" / name for name in bundle.PROGRAMS[:-1]),
                app,
                dmg,
            ],
        )
        for command in signed:
            self.assertIn("--timestamp", command)
            self.assertIn("identity", command)
        for command in signed[:-1]:
            self.assertIn("runtime", command)
        self.assertIn(bundle.HERE / "nounn.entitlements", signed[-2])
        submissions = [c for c in calls if c[:3] == ("xcrun", "notarytool", "submit")]
        self.assertEqual(
            [c[3].name for c in submissions], ["submission.zip", "release.dmg"]
        )
        for command in submissions:
            self.assertIn("--wait", command)
        archives = [c for c in calls if c[:2] == ("ditto", "-c")]
        self.assertEqual(archives[0][-1], submissions[0][3])
        self.assertEqual(archives[1][-1], self.tmp / "release.zip")
        image = next(c for c in calls if c[0] == "hdiutil")
        self.assertIn("APFS", image)
        self.assertIn("ULFO", image)
        expected = [
            signed[-2],
            archives[0],
            submissions[0],
            ("xcrun", "stapler", "staple", app),
            ("xcrun", "stapler", "validate", app),
            archives[1],
            image,
            signed[-1],
            submissions[1],
            ("xcrun", "stapler", "staple", dmg),
            ("xcrun", "stapler", "validate", dmg),
        ]
        self.assertEqual([c for c in calls if c in expected], expected)

    def test_rejected_notarization_stops_distribution(self):
        signing = bundle.Signing("identity", "chain", "key", "id", "issuer")
        with (
            patch.object(bundle, "run", return_value='{"status":"Invalid"}') as run,
            self.assertRaisesRegex(ValueError, "Invalid"),
        ):
            bundle.distribute(self.tmp / "Nounn.app", self.tmp / "release", signing)
        self.assertEqual(run.call_args.args[:3], ("xcrun", "notarytool", "submit"))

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
