"""Mutation tests use private copies, never the checkout or a desktop."""

import io
import json
import os
import runpy
import shutil
import subprocess
import sys
import tempfile
import unittest
import wave
from pathlib import Path
from unittest.mock import patch

import boundaries
import owns

ROOT = Path(__file__).resolve().parents[1]
gate = runpy.run_path(str(ROOT / "tools/gate"))


class PrivateCopy(unittest.TestCase):
    def setUp(self):
        quiet = patch("sys.stdout", new=io.StringIO())
        quiet.start()
        self.addCleanup(quiet.stop)
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.addCleanup(os.chdir, Path.cwd())
        os.chdir(folder.name)
        for path in (".gitignore", "workspace.blood", "contracts.lock"):
            shutil.copy(ROOT / path, path)
        for path in ("contracts", "app", "native", "core", "ui", "os", "fakes"):
            shutil.copytree(
                ROOT / path,
                path,
                ignore=shutil.ignore_patterns("lib", "build", "miniaudio.h", "c-api.h"),
            )
        for path in ("gate", "owns.py", "cards.json", "boundaries.py"):
            Path("tools").mkdir(exist_ok=True)
            shutil.copy(ROOT / "tools" / path, "tools")
        env = patch.dict(
            os.environ, CI="", GIT_CONFIG_NOSYSTEM="1", GIT_CONFIG_GLOBAL=os.devnull
        )
        env.start()
        self.addCleanup(env.stop)

    def test_mutations(self):
        boundaries.check()
        gate["lock"]()
        engine = "core/engine/engine.blood"
        manifest = "core/engine/package.blood"
        for path, snippet, reason in [
            (engine, "vox.\nstore.read()", "undeclared"),
            (engine, "vox.unknown.F()", "undeclared"),
            (engine, "vox.fakes.\n FakeMic", "undeclared"),
            (engine, '"${vox.fakes.FakeMic}"', "undeclared"),
            (engine, "extern\n service Bad {}", "FFI"),
            (engine, "provide { std.Unsafe } {}", "FFI"),
            (engine, "ui.View", "undeclared"),
            ("core/text/outside.c", "int x;", "C outside"),
            (engine, "match x { _\n => 1 }", "wildcard"),
            ("core/text/long.blood", "// line\n" * 401, "400 lines"),
            (
                "native/mic/csrc/voice_bridge.h",
                "void (\n/*x*/ * f)(int);",
                "function pointer",
            ),
            ("native/asr/csrc/voice_bridge.h", "void (*f)(int);", "function pointer"),
        ]:
            with self.subTest(path=path, snippet=snippet[:50]):
                target = Path(path)
                original = target.read_text() if target.exists() else None
                target.write_text((original or "") + "\n" + snippet)
                with self.assertRaisesRegex(ValueError, reason):
                    boundaries.check()
                if original is None:
                    target.unlink()
                else:
                    target.write_text(original)
        target = Path(manifest)
        original = target.read_text()
        for key, value, reason in [
            ("caps: []", "// caps: []", "explicit caps"),
            ("vox.engine", "vox.mic", "duplicate"),
            ("vox.contracts", "vox.asr", "production graph"),
            ("vox.contracts", "vox.fakes", "production graph"),
            ("vox.contracts", "ui", "production graph"),
            ("test_deps:", "// test_deps:\n test_deps:", None),
        ]:
            with self.subTest(key=key, value=value):
                target.write_text(original.replace(key, value))
                if reason:
                    with self.assertRaisesRegex(ValueError, reason):
                        boundaries.check()
                else:
                    boundaries.check()
        target.write_text(original)
        Path("core/engine/extra_tests.blood").write_text("""namespace vox.engine
        // _ => vox.asr
        test "vox.asr ui.View" { provide { vox.fakes.FakeMic } {} }
        fn harmless() { let _ = r#"vox.asr"# }
        fn propagate() { try {} catch { _ => ? } }
        """)
        boundaries.check()

    def test_exact_contract_inventory(self):
        p = Path("contracts/types.blood")
        original = p.read_bytes()
        for data in [original.replace(b"\n", b"\r\n"), original + b"// drift"]:
            p.write_bytes(data)
            with self.assertRaisesRegex(ValueError, "inventory"):
                gate["lock"]()
        p.write_bytes(original)
        Path("contracts/more.blood").touch()
        with self.assertRaisesRegex(ValueError, "inventory"):
            gate["lock"]()

    def test_preparation_and_rename(self):
        git = owns.git
        git("init", "-q", "-b", "worker")
        git("config", "user.email", "local@example.invalid")
        git("config", "user.name", "test")
        git("add", ".")
        git("commit", "-qm", "foundation")
        base = git("rev-parse", "HEAD")
        git("config", "branch.worker.vox-target", base)
        git("config", "branch.worker.vox-card", "C3")
        test = Path("core/text/rules_tests.blood")
        test.write_text('test "example" {}')
        git("add", ".")
        git("commit", "-qm", "prep")
        prep = git("rev-parse", "HEAD")
        for bad in ("", base, "HEAD"):
            with self.assertRaises(ValueError):
                owns.check(base, "C3", bad)
        git("config", "branch.worker.vox-prep", prep)
        cmd = [sys.executable, "tools/owns.py", base, "C3"]
        subprocess.run(cmd, check=True, capture_output=True)
        for path in (
            "core/text/package.blood",
            "tools/owns.py",
            "core/text/a\nb",
            str(test),
        ):
            p = Path(path)
            original = p.read_bytes() if p.exists() else None
            p.write_text("forbidden")
            with self.assertRaisesRegex(ValueError, "ownership"):
                owns.check(base, "C3", prep)
            if original is None:
                p.unlink()
            else:
                p.write_bytes(original)
        # Even a worker-edited policy cannot authorize its own edit in CI.
        trusted = Path("tools/cards.json")
        original_policy = trusted.read_bytes()
        trusted.write_text('{"cards":{}}')
        with self.assertRaisesRegex(ValueError, "ownership"):
            owns.check(base, "C3", prep)
        trusted.write_bytes(original_policy)
        git("mv", "-f", str(test), "core/text/rules.blood")
        with self.assertRaisesRegex(ValueError, "rules_tests"):
            owns.check(base, "C3", prep)
        git("commit", "-qm", "rename")
        rejected = subprocess.run(cmd, capture_output=True, text=True, check=False)
        self.assertNotEqual(rejected.returncode, 0)
        self.assertIn("rules_tests", rejected.stderr)

    def test_main_card_covers_all_but_the_abi(self):
        git = owns.git
        git("init", "-q", "-b", "main")
        git("config", "user.email", "local@example.invalid")
        git("config", "user.name", "test")
        git("add", ".")
        git("commit", "-qm", "foundation")
        base = git("rev-parse", "HEAD")
        for path in ("README.md", "ui/pill/pill.blood", "tools/gate"):
            Path(path).write_text("changed")
        owns.check(base, "Main", "")
        Path("native/mic/csrc/voice_bridge.h").write_text("changed")
        with self.assertRaisesRegex(ValueError, "voice_bridge"):
            owns.check(base, "Main", "")

    def test_gate_rejects_drift_before_blood(self):
        git = owns.git
        git("init", "-q", "-b", "foundation")
        git("config", "user.email", "local@example.invalid")
        git("config", "user.name", "test")
        git("add", ".")
        git("commit", "-qm", "foundation")
        git("config", "branch.foundation.vox-target", git("rev-parse", "HEAD"))
        git("config", "branch.foundation.vox-card", "F1")
        Path("contracts/types.blood").write_text("// drift")
        result = subprocess.run(
            [sys.executable, "tools/gate"], check=False, capture_output=True, text=True
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("contracts.lock", result.stderr)
        self.assertNotIn("GATE OK", result.stdout)

    def test_globs_and_escapes(self):
        self.assertFalse(owns.matches("a/b/c", ["a/*"]))
        self.assertTrue(owns.matches("a/b/c", ["a/**"]))
        self.assertTrue(owns.matches("a/c", ["a/**/c"]))
        for name in ("../escape", "/root", "a/../escape", "a\\b", "a//b"):
            with self.assertRaises(ValueError):
                owns.verify([name], ["**"])
        if os.name != "nt":
            Path("escape").symlink_to("..")
            with self.assertRaises(ValueError):
                owns.verify(["escape/file"], ["**"])

    def test_link_inputs(self):
        for product, inputs, symbols, imports in [
            ("vox", "", "vx_keys_supervise", ""),
            ("vox-keys", "", "vx_mic_read", ""),
            ("vox-keys", "LOAD libggml-vulkan.a", "", ""),
            ("vox-keys", "", "vx_evdev_open", ""),
            ("vox", "LOAD libSherpa-onnx-core.a", "", ""),
            ("vox", "", "blood$vox.fakes_foo", ""),
            ("vox", "discarded libwgpu_native.lib", "", ""),
            ("vox-asr", "", "", "libonnxruntime.so.1"),
            ("vox-ui", "", "_vx_mic_read", ""),
            ("vox-ui", "vox.asr_client.o", "", ""),
            ("vox-asr", "libvox.ui.pill.a", "", ""),
            ("vox", "LOAD libggml-vulkan.a", "", ""),
            ("vox", "", "vx_qwen_create", ""),
            ("vox-ui", "", "vw_open", ""),
            ("vox-asr", "", "whisper_full", ""),
            ("vox-qwen-asr", "LOAD libwhisper.a", "", ""),
            ("vox-qwen-asr", "", "", "libsherpa-onnx-c-api.so"),
            ("vox-whisper", "LOAD libsherpa-onnx-core.a", "", ""),
            ("vox-whisper", "", "vx_mic_read", ""),
            ("vox-whisper", "", "", "libggml.so.0"),
            ("vox", "", "", "libSomething.dylib -> libwgpu_native.dylib"),
        ]:
            with (
                self.subTest(product=product, inputs=inputs),
                self.assertRaisesRegex(ValueError, "forbidden"),
            ):
                boundaries.audit(product, inputs, symbols, imports)

    def test_workers_need_their_engine(self):
        cpu, vulkan = "T whisper_full", "T whisper_full\nT ggml_backend_vk_init"
        for product, symbols, imports, reason in [
            ("vox-keys", "", "libc.so.6", "supervisor"),
            ("vox-whisper", cpu, "libvulkan.so.1", "Vulkan"),
            ("vox-whisper", vulkan, "libc.so.6", "Vulkan"),
            ("vox-qwen-asr", "T vx_asr_create", "libc.so.6", "Qwen"),
        ]:
            with (
                self.subTest(product=product, symbols=symbols),
                self.assertRaisesRegex(ValueError, reason),
            ):
                boundaries.audit(product, "", symbols, imports)
        boundaries.audit("vox-whisper", "", vulkan, "libvulkan.so.1")
        boundaries.audit("vox-qwen-asr", "", "T vx_qwen_create", "libc.so.6")

    def test_unused_static_member(self):
        # A neutral library filename hides a forbidden symbol even from a linker map.
        Path("unused.c").write_text("void vx_asr_decode(void) {}")
        subprocess.run(["clang", "-c", "unused.c", "-o", "unused.o"], check=True)
        subprocess.run(
            ["llvm-ar" if os.name == "nt" else "ar", "rcs", "neutral.a", "unused.o"],
            check=True,
        )
        with self.assertRaisesRegex(ValueError, "vx_asr_decode"):
            gate["audit_link"](
                "vox",
                ["LOAD neutral.a", str(Path("neutral.a").resolve())],
                "main",
                "libc",
            )

    def test_private_tests_and_asan(self):
        packages = boundaries.packages()
        packages["core/text"]["ffi"] = {}
        invoked = []

        def runner(*cmd, env, capture=False):
            self.assertNotIn("DISPLAY", env)
            self.assertNotIn("WAYLAND_DISPLAY", env)
            self.assertNotIn("DBUS_SESSION_BUS_ADDRESS", env)
            self.assertEqual(cmd[:4], ("dbus-run-session", "--", "xvfb-run", "-a"))
            self.assertIn("--skip-tag", cmd)
            self.assertEqual(cmd[cmd.index("--skip-tag") + 1], "model")
            invoked.append(cmd)
            if "--list" in cmd:
                return "vox.mic.hello world\nvox.text.hello world\nvox.linux.x11.test\n"
            return "ok executed=1"

        with (
            patch.dict(gate["tests"].__globals__, run=runner, HOST="linux"),
            patch.dict(
                os.environ,
                DISPLAY=":0",
                WAYLAND_DISPLAY="host",
                DBUS_SESSION_BUS_ADDRESS="host",
            ),
        ):
            gate["tests"]([], packages)
            self.assertIn("--asan", invoked[-1])
            self.assertEqual(
                invoked[-1][-3:], ("core/text", "native/mic", "os/linux/x11")
            )
            gate["tests"](["os/linux"], packages)
            self.assertEqual(invoked[-1][-1], "os/linux/x11")
        for listing in ("", "vox.mic.test"):
            with (
                patch.dict(
                    gate["tests"].__globals__,
                    run=lambda *a, listing=listing, **kw: (
                        listing if "--list" in a else "executed=0"
                    ),
                    HOST="linux",
                ),
                self.assertRaisesRegex(ValueError, "ASan"),
            ):
                gate["tests"]([], packages)


class Fixtures(unittest.TestCase):
    def test_recordings(self):
        folder = ROOT / "fixtures/wav"
        words = json.loads((folder / "transcripts.json").read_text())
        self.assertEqual(
            set(words),
            {"48k_stereo", "clipped", "hello_en", "two_utterances", "tone", "silence"},
        )
        for name in words:
            with wave.open(str(folder / (name + ".wav"))) as audio:
                self.assertEqual(audio.getsampwidth(), 2)
                self.assertEqual(
                    (audio.getframerate(), audio.getnchannels()),
                    (48000, 2) if name == "48k_stereo" else (16000, 1),
                )
                self.assertGreater(audio.getnframes(), 0)
                self.assertEqual(
                    any(audio.readframes(audio.getnframes())), name != "silence"
                )
        for path in (ROOT / "fixtures/events").glob("*.jsonl"):
            records = [json.loads(line) for line in path.read_text().splitlines()]
            times = [r["at_ms"] for r in records]
            self.assertEqual(times, sorted(times))
            self.assertTrue(all(r.get("code", 100) == 100 for r in records))


if __name__ == "__main__":
    unittest.main()
