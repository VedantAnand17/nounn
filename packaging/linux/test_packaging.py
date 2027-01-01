"""Offline packaging tests with stub programs: python3 packaging/linux/test_packaging.py"""

import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from typing import TYPE_CHECKING

if TYPE_CHECKING or __package__:
    from . import stage
else:
    import stage

HERE = Path(__file__).resolve().parent
VERSION = "0.2.1"
EXPECTED = {
    "usr/bin/nounn",
    "usr/bin/nounn-keys",
    "usr/bin/nounn-asr",
    "usr/bin/nounn-ui",
    "usr/bin/nounn-whisper",
    "usr/lib/systemd/user/nounn.service",
    "usr/lib/nounn/libwgpu_native.so",
    "usr/share/applications/nounn.desktop",
    "usr/share/icons/hicolor/scalable/apps/nounn.svg",
    "usr/share/licenses/nounn/LICENSE",
    "usr/share/licenses/nounn/THIRD_PARTY.md",
    "usr/share/licenses/nounn/blood/LICENSE",
    "usr/share/licenses/nounn/blood/THIRD-PARTY-NOTICES.md",
    "usr/share/licenses/nounn/blood/UNICODE-LICENSE.txt",
    "usr/share/licenses/nounn/docs/licenses/Apache-2.0.txt",
    "usr/share/licenses/nounn/docs/licenses/bzip2.txt",
    "usr/share/licenses/nounn/docs/licenses/familjen-grotesk.txt",
    "usr/share/licenses/nounn/docs/licenses/kissfft.txt",
    "usr/share/licenses/nounn/docs/licenses/libarchive.txt",
    "usr/share/licenses/nounn/docs/licenses/spirv-headers.txt",
    "usr/share/licenses/nounn/docs/licenses/utf8proc.md",
    "usr/share/licenses/nounn/onnxruntime/ThirdPartyNotices.txt",
    "usr/share/nounn/70-nounn-evdev.rules",
    "usr/share/nounn/71-nounn-uinput.rules",
    "usr/share/nounn/archive-policy.json",
    "usr/share/nounn/autostart/nounn.desktop",
    "usr/share/nounn/fonts/FamiljenGrotesk-Bold.ttf",
    "usr/share/nounn/fonts/FamiljenGrotesk-Regular.ttf",
    "usr/share/nounn/fonts/FamiljenGrotesk-SemiBold.ttf",
    "usr/share/nounn/models.json",
    "usr/share/nounn/silero_vad.onnx",
}


def run(*args, **kwargs):
    return subprocess.run(
        args, check=True, capture_output=True, text=True, **kwargs
    ).stdout


def stubs(folder, version=VERSION):
    """Compile small ELF programs. nounn-ui links wgpu with Blood's rpath."""
    folder.mkdir(parents=True, exist_ok=True)
    for name in stage.PROGRAMS:
        ui = name == "nounn-ui"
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


@unittest.skipUnless(sys.platform == "linux", "Linux packaging tests require Linux")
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

    def test_glibc_floor_in_nested_library(self):
        # Change only the version string, without executing the resulting ELF.
        with tempfile.TemporaryDirectory() as tmp:
            library = Path(tmp) / "private/library.so"
            library.parent.mkdir()
            data = (self.root / "usr/lib/nounn/libwgpu_native.so").read_bytes()
            self.assertIn(b"GLIBC_2.28", data)
            for version in (b"2.39", b"2.40"):
                library.write_bytes(data.replace(b"GLIBC_2.28", b"GLIBC_" + version))
                if version == b"2.39":
                    stage.audit_elf(Path(tmp))
                else:
                    with self.assertRaisesRegex(
                        ValueError, r"library.so requires GLIBC_2\.40"
                    ):
                        stage.audit_elf(Path(tmp))

    def test_desktop_identity(self):
        share = self.root / "usr/share"
        for folder, program in (
            ("applications", "nounn"),
            ("nounn/autostart", "/usr/bin/nounn"),
        ):
            entry = (share / folder / "nounn.desktop").read_text().splitlines()
            for field in ("Name=Nounn", f"Exec={program}", "Icon=nounn"):
                self.assertIn(field, entry)
        # The window belongs to nounn-ui, so docks need this to find the launcher's icon.
        launcher = (share / "applications/nounn.desktop").read_text().splitlines()
        self.assertIn("StartupWMClass=nounn-ui", launcher)
        icon = share / "icons/hicolor/scalable/apps/nounn.svg"
        self.assertEqual(
            icon.read_bytes(), (stage.ROOT / "branding/app-icon.svg").read_bytes()
        )
        service = self.root / "usr/lib/systemd/user/nounn.service"
        self.assertIn("ExecStart=/usr/bin/nounn", service.read_text().splitlines())

    def test_modes(self):
        for path in [self.root, *self.root.rglob("*")]:
            program = path.is_dir() or path.parent.name == "bin"
            mode = 0o755 if program else 0o644
            self.assertEqual(path.stat().st_mode & 0o777, mode, path)

    def test_ui_finds_the_private_library(self):
        ui = self.root / "usr/bin/nounn-ui"
        self.assertEqual(run(ui), f"nounn-ui {VERSION}\n")
        library = (self.root / "usr/lib/nounn/libwgpu_native.so").resolve()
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
            with self.assertRaisesRegex(ValueError, "missing .*nounn"):
                stage.stage(Path(tmp), out)
            self.assertFalse(out.exists())

    @unittest.skipUnless(shutil.which("dpkg-shlibdeps"), "needs dpkg-dev")
    def test_deb(self):
        work = self.tmp / "work"
        work.mkdir()
        env = dict(os.environ, TMPDIR=str(work))
        run(HERE / "build-deb.sh", VERSION, self.bins, self.tmp / "out", env=env)
        self.assertEqual(list(work.iterdir()), [], "leftover work files")
        deb = self.tmp / f"out/nounn_{VERSION}_amd64.deb"
        self.assertEqual(run("dpkg-deb", "-f", deb, "Package").strip(), "nounn")
        self.assertEqual(
            run("dpkg-deb", "-f", deb, "Maintainer").strip(),
            "Nounn packagers <packaging@nounn.invalid>",
        )

        listing = [line.split() for line in run("dpkg-deb", "-c", deb).splitlines()]
        self.assertEqual({line[1] for line in listing}, {"root/root"})
        files = {line[5][2:] for line in listing if not line[0].startswith("d")}
        self.assertEqual(files, EXPECTED | {"usr/share/doc/nounn/copyright"})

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
        self.assertTrue((self.tmp / f"app/nounn-{VERSION}-x86_64.AppImage").is_file())
        system = {
            "usr/lib/systemd/user/nounn.service",
            "usr/share/nounn/autostart/nounn.desktop",
        }
        extra = {
            ".DirIcon",
            "AppRun",
            "nounn.desktop",
            "nounn.svg",
            "usr/share/licenses/nounn/appimage-runtime/LICENSE",
            "usr/share/nounn/fixtures/silero_vad.onnx",
        }
        self.assertEqual(tree(image), EXPECTED - system | extra)
        self.assertEqual(run(image / "AppRun", "--version"), f"nounn {VERSION}\n")

    def test_udev_rules(self):
        rules = sorted((self.root / "usr/share/nounn").glob("*.rules"))
        self.assertEqual(
            [r.name for r in rules], ["70-nounn-evdev.rules", "71-nounn-uinput.rules"]
        )
        for rule in rules:
            text = rule.read_text()
            self.assertLess(rule.name, "73-seat-late.rules")
            self.assertIn(f"/usr/share/nounn/{rule.name} /etc/udev/rules.d/", text)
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
        for name in ("applications", "nounn/autostart"):
            file = self.root / "usr/share" / name / "nounn.desktop"
            self.assertEqual(run("desktop-file-validate", file), "")

    def test_scripts(self):
        scripts = [*sorted(HERE.glob("*.sh")), HERE / "AppRun"]
        for script in scripts:
            run("sh", "-n", script)
        if shutil.which("shellcheck"):
            run("shellcheck", *scripts)


if __name__ == "__main__":
    unittest.main()
