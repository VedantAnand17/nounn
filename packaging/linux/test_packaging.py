"""Offline packaging tests with stub programs: python3 packaging/linux/test_packaging.py"""

import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

import stage

HERE = Path(__file__).resolve().parent
VERSION = "0.1.0"
EXPECTED = {
    "usr/bin/vox",
    "usr/bin/vox-keys",
    "usr/bin/vox-asr",
    "usr/bin/vox-qwen-asr",
    "usr/bin/vox-ui",
    "usr/bin/vox-whisper",
    "usr/lib/systemd/user/vox.service",
    "usr/lib/vox/libwgpu_native.so",
    "usr/share/applications/vox.desktop",
    "usr/share/icons/hicolor/scalable/apps/vox.svg",
    "usr/share/licenses/vox/LICENSE",
    "usr/share/licenses/vox/THIRD_PARTY.md",
    "usr/share/licenses/vox/blood/LICENSE",
    "usr/share/licenses/vox/blood/THIRD-PARTY-NOTICES.md",
    "usr/share/licenses/vox/blood/UNICODE-LICENSE.txt",
    "usr/share/licenses/vox/docs/licenses/Apache-2.0.txt",
    "usr/share/licenses/vox/docs/licenses/bzip2.txt",
    "usr/share/licenses/vox/docs/licenses/familjen-grotesk.txt",
    "usr/share/licenses/vox/docs/licenses/kissfft.txt",
    "usr/share/licenses/vox/docs/licenses/libarchive.txt",
    "usr/share/licenses/vox/docs/licenses/spirv-headers.txt",
    "usr/share/licenses/vox/docs/licenses/utf8proc.md",
    "usr/share/licenses/vox/onnxruntime/ThirdPartyNotices.txt",
    "usr/share/vox/70-vox-evdev.rules",
    "usr/share/vox/71-vox-uinput.rules",
    "usr/share/vox/archive-policy.json",
    "usr/share/vox/autostart/vox.desktop",
    "usr/share/vox/fonts/FamiljenGrotesk-Bold.ttf",
    "usr/share/vox/fonts/FamiljenGrotesk-Regular.ttf",
    "usr/share/vox/fonts/FamiljenGrotesk-SemiBold.ttf",
    "usr/share/vox/models.json",
    "usr/share/vox/silero_vad.onnx",
}


def run(*args, **kwargs):
    return subprocess.run(
        args, check=True, capture_output=True, text=True, **kwargs
    ).stdout


def stubs(folder, version=VERSION):
    """Compile small ELF programs. vox-ui links wgpu with Blood's rpath."""
    folder.mkdir(parents=True, exist_ok=True)
    for name in stage.PROGRAMS:
        ui = name == "vox-ui"
        source = (
            "#include <stdio.h>\nunsigned wgpuGetVersion(void);\n"
            f'int main(void) {{ puts("{name} {version}");'
            f" return {'wgpuGetVersion() == 0' if ui else '0'}; }}\n"
        )
        native = stage.ROOT / "vendor/native"
        link = [f"-L{native}", "-lwgpu_native", "-Wl,-rpath,/usr/local/lib"]
        subprocess.run(
            ["cc", "-x", "c", "-", "-o", folder / name, *(link if ui else [])],
            input=source,
            text=True,
            check=True,
        )


def tree(root):
    return {str(p.relative_to(root)) for p in root.rglob("*") if not p.is_dir()}


class Packaging(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.enterClassContext(folder := tempfile.TemporaryDirectory())
        cls.tmp = Path(folder.name)
        cls.bins = cls.tmp / "bins"
        stubs(cls.bins)
        # A strict umask must not leak into the package.
        umask = os.umask(0o077)
        cls.addClassCleanup(os.umask, umask)
        cls.root = cls.tmp / "root"
        stage.stage(cls.bins, cls.root)

    def test_layout(self):
        self.assertEqual(tree(self.root), EXPECTED)

    def test_modes(self):
        for path in [self.root, *self.root.rglob("*")]:
            program = path.is_dir() or path.parent.name == "bin"
            mode = 0o755 if program else 0o644
            self.assertEqual(path.stat().st_mode & 0o777, mode, path)

    def test_ui_finds_the_private_library(self):
        ui = self.root / "usr/bin/vox-ui"
        self.assertEqual(run(ui), f"vox-ui {VERSION}\n")
        library = (self.root / "usr/lib/vox/libwgpu_native.so").resolve()
        paths = [
            Path(line.split()[2]).resolve()
            for line in run("ldd", ui).splitlines()
            if "libwgpu_native.so" in line
        ]
        self.assertEqual(paths, [library])

    def test_rejects_a_used_folder(self):
        before = tree(self.root)
        with self.assertRaisesRegex(ValueError, "not empty"):
            stage.stage(self.bins, self.root)
        self.assertEqual(tree(self.root), before)

    def test_rejects_tampered_inputs_before_writing(self):
        native = "vendor/native"
        for name in (
            "fixtures/silero_vad.onnx",
            f"{native}/ThirdPartyNotices.txt",
            f"{native}/{stage.WGPU_ZIP}",
            f"{native}/blood/LICENSE",
        ):
            with self.subTest(name), tempfile.TemporaryDirectory() as tmp:
                root, out = Path(tmp) / "src", Path(tmp) / "out"
                for path in (
                    "LICENSE",
                    "THIRD_PARTY.md",
                    "tools/native-pins.json",
                    "core/models/models.json",
                    "core/models/archive-policy.json",
                    "docs/licenses",
                    "fixtures/silero_vad.onnx",
                    f"{native}/ThirdPartyNotices.txt",
                    f"{native}/{stage.WGPU_ZIP}",
                    f"{native}/blood",
                ):
                    source, copy = stage.ROOT / path, root / path
                    copy.parent.mkdir(parents=True, exist_ok=True)
                    if source.is_dir():
                        shutil.copytree(source, copy)
                    else:
                        shutil.copyfile(source, copy)
                stage.assets(root)
                with (root / name).open("ab") as file:
                    file.write(b"x")
                with self.assertRaisesRegex(ValueError, "SHA-256|does not match"):
                    stage.stage(self.bins, out, root)
                self.assertFalse(out.exists())

    def test_rejects_a_missing_program(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "out"
            with self.assertRaisesRegex(ValueError, "missing .*vox"):
                stage.stage(Path(tmp), out)
            self.assertFalse(out.exists())

    @unittest.skipUnless(shutil.which("dpkg-shlibdeps"), "needs dpkg-dev")
    def test_deb(self):
        work = self.tmp / "work"
        work.mkdir()
        env = dict(os.environ, TMPDIR=str(work))
        run(HERE / "build-deb.sh", VERSION, self.bins, self.tmp / "out", env=env)
        self.assertEqual(list(work.iterdir()), [], "leftover work files")
        deb = self.tmp / f"out/vox_{VERSION}_amd64.deb"

        listing = [line.split() for line in run("dpkg-deb", "-c", deb).splitlines()]
        self.assertEqual({line[1] for line in listing}, {"root/root"})
        files = {line[5][2:] for line in listing if not line[0].startswith("d")}
        self.assertEqual(files, EXPECTED | {"usr/share/doc/vox/copyright"})

        control = self.tmp / "control"
        run("dpkg-deb", "-e", deb, control)
        # No maintainer scripts: nothing gets enabled or added to a group.
        self.assertEqual(tree(control), {"control", "md5sums"})
        depends = run("dpkg-deb", "-f", deb, "Depends")
        for name in ("libc6", "curl", "wl-clipboard", "libvulkan1"):
            self.assertRegex(depends, rf"\b{name}\b")
        recommends = run("dpkg-deb", "-f", deb, "Recommends")
        self.assertRegex(
            recommends,
            r"\blibsecret-tools\b.*\bwtype\b.*\bxclip \| xsel\b.*\bydotool\b",
        )

    def test_appimage(self):
        """The real script, with stubs for what needs the network or takes long."""
        tools, image = self.tmp / "tools", self.tmp / "image"
        tools.mkdir()
        for name, body in {
            "curl": 'while [ "$1" != -o ]; do shift; done; echo stub > "$2"',
            "sha256sum": "exit 0",
            "mksquashfs": f'cp -a "$1" "{image}" && echo squashfs > "$2"',
        }.items():
            (tools / name).write_text(f"#!/bin/sh\n{body}\n")
            (tools / name).chmod(0o755)
        env = dict(os.environ, PATH=f"{tools}:{os.environ['PATH']}")
        run(HERE / "build-appimage.sh", VERSION, self.bins, self.tmp / "app", env=env)
        self.assertTrue((self.tmp / f"app/vox-{VERSION}-x86_64.AppImage").is_file())
        system = {
            "usr/lib/systemd/user/vox.service",
            "usr/share/vox/autostart/vox.desktop",
        }
        extra = {
            ".DirIcon",
            "AppRun",
            "vox.desktop",
            "vox.svg",
            "usr/share/licenses/vox/appimage-runtime/LICENSE",
            "usr/share/vox/fixtures/silero_vad.onnx",
        }
        self.assertEqual(tree(image), EXPECTED - system | extra)

    def test_udev_rules(self):
        rules = sorted((self.root / "usr/share/vox").glob("*.rules"))
        self.assertEqual(
            [r.name for r in rules], ["70-vox-evdev.rules", "71-vox-uinput.rules"]
        )
        for rule in rules:
            text = rule.read_text()
            self.assertLess(rule.name, "73-seat-late.rules")
            self.assertIn(f"/usr/share/vox/{rule.name} /etc/udev/rules.d/", text)
            self.assertIn(
                "udevadm trigger --subsystem-match=input --subsystem-match=misc", text
            )
            active = [x for x in text.splitlines() if x and not x.startswith("#")]
            self.assertEqual(len(active), 1)
            self.assertEqual("uinput" in active[0], "uinput" in rule.name)
        if shutil.which("udevadm") and "verify" in run("udevadm", "--help"):
            run("udevadm", "verify", *rules)

    @unittest.skipUnless(
        shutil.which("desktop-file-validate"), "needs desktop-file-utils"
    )
    def test_desktop_files(self):
        for name in ("applications", "vox/autostart"):
            file = self.root / "usr/share" / name / "vox.desktop"
            self.assertEqual(run("desktop-file-validate", file), "")

    def test_scripts(self):
        scripts = [*sorted(HERE.glob("*.sh")), HERE / "AppRun"]
        for script in scripts:
            run("sh", "-n", script)
        if shutil.which("shellcheck"):
            run("shellcheck", *scripts)


if __name__ == "__main__":
    unittest.main()
