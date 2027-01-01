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
                ignore=shutil.ignore_patterns(
                    "lib", "build", "miniaudio.h", "c-api.h", ".*.blood-tmp-*"
                ),
            )
        for path in ("gate", "owns.py", "cards.json", "boundaries.py"):
            Path("tools").mkdir(exist_ok=True)
            shutil.copy(ROOT / "tools" / path, "tools")
        env = patch.dict(
            os.environ, CI="", GIT_CONFIG_NOSYSTEM="1", GIT_CONFIG_GLOBAL=os.devnull
        )
        env.start()
        self.addCleanup(env.stop)

    def test_update_edges(self):
        boundaries.check()
        packages = boundaries.packages()
        shell = packages["app/shell"]
        initial = [
            dep
            for dep in shell["deps"]
            if dep["name"] not in {"nounn.update", "nounn.os.update"}
        ]
        for names, valid in [
            (["nounn.update", "nounn.os.update"], True),
            (["nounn.update"], False),
            (["nounn.os.update"], False),
            (["nounn.update", "nounn.os.update", "nounn.net"], False),
        ]:
            shell["deps"] = initial + [{"name": name} for name in names]
            with (
                self.subTest(names=names),
                patch.object(boundaries, "packages", return_value=packages),
            ):
                if valid:
                    boundaries.check()
                else:
                    with self.assertRaisesRegex(ValueError, "production graph"):
                        boundaries.check()

    def test_mutations(self):
        boundaries.check()
        gate["lock"]()
        engine = "core/engine/engine.blood"
        manifest = "core/engine/package.blood"
        for path, snippet, reason in [
            (engine, "nounn.\nstore.read()", "undeclared"),
            (engine, "nounn.unknown.F()", "undeclared"),
            (engine, "nounn.fakes.\n FakeMic", "undeclared"),
            (engine, '"${nounn.fakes.FakeMic}"', "undeclared"),
            ("core/update/policy.blood", "needs { std.sys.Fs }", "pure"),
            ("core/update/manifest.blood", "extern service Bad {}", "FFI"),
            ("core/update/policy.blood", "nounn.os.update.verify()", "undeclared"),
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
            ("nounn.engine", "nounn.mic", "duplicate"),
            ("nounn.contracts", "nounn.asr", "production graph"),
            ("nounn.contracts", "nounn.fakes", "production graph"),
            ("nounn.contracts", "ui", "production graph"),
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
        Path("core/engine/extra_tests.blood").write_text("""namespace nounn.engine
        // _ => nounn.asr
        test "nounn.asr ui.View" { provide { nounn.fakes.FakeMic } {} }
        fn harmless() { let _ = r#"nounn.asr"# }
        fn propagate() { try {} catch { _ => ? } }
        """)
        boundaries.check()

    def test_exhaustive_dispatch_outside_engine(self):
        path = Path("core/session/check.blood")
        for snippet in [
            "fn f(move a: nounn.engine.Action) { match move a { .KillWorker => {} _ => {} } }",
            "fn f(e: Event) { match e { .Tick => { if x { y() } } _ \n => {} } }",
            "let p: nounn.contracts.Phase = .Idle match (p) { _ => 0 }",
            "match state.engine.phase { .Idle => 0 _ => 1 }",
            "match s . phase( ) { .Idle => f() _ // hidden\n => g() }",
            "match other { .One => match s.phase() { _ => 1 } _ => 0 }",
            "match move a { nounn.engine.Action.StartMic { .. } => () _ => () }",
            "match x { Event.KeyDown => () _ => () }",
            "let current = s.phase() match current { _ => 0 }",
            "for a in s.engine.step(move e, now) { match a { _ => () } }",
        ]:
            with self.subTest(snippet=snippet):
                path.write_text(snippet)
                with self.assertRaisesRegex(ValueError, "wildcard"):
                    boundaries.references(
                        path,
                        "nounn.session",
                        {"nounn.engine", "nounn.contracts"},
                        False,
                    )
        path.write_text("""
            fn dispatch(action: Action) {
                match action {
                    .StartMic { session_id: _ } => match x { .Other => {} _ => {} }
                    .KillWorker => try {} catch { _ => ? }
                }
                let message = "match s.phase() { _ => 42 }"
                // match move action { _ => f() }
            }
            fn convert(edge: Edge) {
                match edge { .Down => Event.KeyDown _ => Event.KeyUp }
            }
            fn unrelated(action: CommandAction, event: AsrEvent) {
                match action { .Submit => {} _ => () }
                match move event { .Ready { .. } => {} _ => () }
            }
        """)
        boundaries.references(path, "nounn.session", set(), False)

    def test_named_catch_all_dispatch(self):
        for kind, variant, namespace in [
            ("Phase", "Idle", "nounn.contracts"),
            ("Event", "KeyDown", "nounn.engine"),
            ("Action", "KillWorker", "nounn.engine"),
        ]:
            prefix = f"fn f(v: {kind}) {{ match v {{ .{variant} => 0 "
            for arm in ["other => 1", "x => 1", "other if ok => 1"]:
                with (
                    self.subTest(kind=kind, arm=arm),
                    self.assertRaisesRegex(ValueError, "wildcard"),
                ):
                    boundaries.exhaustive_matches("dispatch", prefix + arm + " } }")
            boundaries.exhaustive_matches(
                "dispatch",
                f"fn f(v: {kind}) {{ match v {{ .{variant} if ready => 0 "
                f"{namespace}.{kind}.{variant} => 1 }} }}",
            )
        boundaries.exhaustive_matches(
            "dispatch", "fn f(v: CommandAction) { match v { other => other } }"
        )

    def test_if_in_an_arm_body_is_no_guard(self):
        def check(arms):
            boundaries.exhaustive_matches(
                "dispatch", f"fn f(p: Phase) {{ match p {{ {arms} }} }}"
            )

        choice = "if a { 1 } else { 2 }"
        for arms in [
            f".Idle => {body} {choice}  {arm}"
            for body in ("", "x =", "x +=", "x ??", "return", "fail", "f(x) +")
            for arm in ("_ => 3", "other => 3", "_ if ok() => 3", "other if ok() => 3")
        ] + [
            ".Idle if a => 1 _ => 3",
            f".Idle if ready => x = {choice} _ => 3",
            f".Idle => if a {{ 1 }} else if b {{ 2 }} else {{ 3 }}, _ => {choice}",
        ]:
            with (
                self.subTest(rejected=arms),
                self.assertRaisesRegex(ValueError, "wildcard"),
            ):
                check(arms)
        for arms in [
            f".Idle => return {choice}  .Busy => 3",
            f".Idle => x = {choice}  .Busy if ready => 3  .Busy => 4",
            f".Idle => x ?? {choice}  .Busy(n) if n == ready => {choice}  .Busy(_) => 4",
            f".Idle => fail {choice}  .Busy {{ .. }} if ready => 3  .Busy {{ .. }} => 4",
            ".Idle => return  .Busy | .Done if ready => return  .Busy | .Done => 3",
        ]:
            with self.subTest(accepted=arms):
                check(arms)

    def test_assignment_diagnostics(self):
        git = owns.git
        git("init", "-q", "-b", "worker")
        git(
            "-c",
            "user.name=test",
            "-c",
            "user.email=test@example.invalid",
            "commit",
            "-qm",
            "start",
            "--allow-empty",
        )
        base = git("rev-parse", "HEAD")

        def rejected(*messages):
            for args in (["tools/gate"], ["tools/owns.py", base, "C3"]):
                with self.subTest(args=args, messages=messages):
                    result = subprocess.run(
                        [sys.executable, *args],
                        check=False,
                        capture_output=True,
                        text=True,
                    )
                    self.assertNotEqual(result.returncode, 0)
                    self.assertNotIn("Traceback", result.stderr)
                    self.assertNotIn("fatal:", result.stderr)
                    for message in messages:
                        self.assertIn(message, result.stderr)

        hint = "git config branch.worker.nounn-card <CARD>"
        rejected("missing", hint)
        git("config", "branch.worker.nounn-card", "Imaginary")
        rejected("unknown", "Imaginary", hint)
        git("config", "branch.worker.nounn-card", "C3")
        rejected("upstream", "git config branch.worker.nounn-target <REF>")
        git("config", "branch.worker.nounn-target", "bad-ref")
        rejected("bad-ref", "git config branch.worker.nounn-target <REF>")
        git("switch", "-q", "--detach")
        rejected(
            "detached HEAD",
            "git switch",
            "git config branch.<branch>.nounn-card <CARD>",
        )
        with patch.dict(os.environ, CI="1", NOUNN_CARD="", BASE_SHA=""):
            del os.environ["NOUNN_CARD"], os.environ["BASE_SHA"]
            rejected("NOUNN_CARD", "BASE_SHA")
            os.environ["NOUNN_CARD"] = "C3"
            rejected("BASE_SHA")
            os.environ["BASE_SHA"] = "bad-target"
            rejected("BASE_SHA", "bad-target")
            os.environ["NOUNN_CARD"] = "Imaginary"
            rejected("unknown", "Imaginary", "NOUNN_CARD")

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
        git("config", "branch.worker.nounn-target", base)
        git("config", "branch.worker.nounn-card", "C3")
        test = Path("core/text/rules_tests.blood")
        test.write_text('test "example" {}')
        git("add", ".")
        git("commit", "-qm", "prep")
        prep = git("rev-parse", "HEAD")
        for bad in ("", base, "HEAD"):
            with self.assertRaises(ValueError):
                owns.check(base, "C3", bad)
        git("config", "branch.worker.nounn-prep", prep)
        cmd = [sys.executable, "tools/owns.py", base, "C3"]
        subprocess.run(cmd, check=True, capture_output=True)
        for path in (
            "core/text/package.blood",
            "tools/owns.py",
            # Windows has no such names.
            "core/text/a b" if os.name == "nt" else "core/text/a\nb",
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

    def test_main_rebrand_requires_exact_bytes(self):
        git = owns.git
        git("init", "-q", "-b", "main")
        git("config", "user.email", "local@example.invalid")
        git("config", "user.name", "test")
        abi = Path("native/asr/abi_tests.blood")
        abi.write_bytes(b"vox Vox VOX\r\n")
        git("add", ".")
        git("commit", "-qm", "before rename")
        base = git("rev-parse", "HEAD")
        abi.write_bytes(b"nounn Nounn NOUNN\r\n")
        with self.assertRaisesRegex(ValueError, "abi_tests"):
            owns.check(base, "Main", "")
        with patch.object(owns, "REBRAND_BASE", base):
            owns.check(base, "Main", "")
            for data in (b"nounn Nounn NOUNN\n", b"nounn Nounn NOUNN\r\nedit", None):
                if data is None:
                    abi.unlink()
                else:
                    abi.write_bytes(data)
                with self.assertRaisesRegex(ValueError, "abi_tests"):
                    owns.check(base, "Main", "")

    def test_gate_rejects_drift_before_blood(self):
        git = owns.git
        git("init", "-q", "-b", "foundation")
        git("config", "user.email", "local@example.invalid")
        git("config", "user.name", "test")
        git("add", ".")
        git("commit", "-qm", "foundation")
        git("config", "branch.foundation.nounn-target", git("rev-parse", "HEAD"))
        git("config", "branch.foundation.nounn-card", "F1")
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

    def test_link_only_windows_apps(self):
        flags = ["-Wl,/SUBSYSTEM:WINDOWS"]
        meta = {"icon": "app.ico", "product": "Nounn", "description": "Nounn"}
        for root in ("app/windows", "ui/app"):
            package = {"windows": meta, "ffi": {"windows": {"ld_flags": flags}}}
            boundaries.check_link_options(root, package)
            self.assertNotIn(root, boundaries.FFI)
            for bad in [
                {"windows": {"ld_flags": [*flags, "-g"]}},
                {"windows": {"ld_flags": flags, "c_sources": ["bad.c"]}},
                {**package["ffi"], "symbols": ["bad"]},
            ]:
                with self.assertRaisesRegex(ValueError, "FFI"):
                    boundaries.check_link_options(root, {**package, "ffi": bad})
            with self.assertRaisesRegex(ValueError, "metadata"):
                boundaries.check_link_options(
                    root, {"windows": {**meta, "extra": "bad"}}
                )
            with self.assertRaisesRegex(ValueError, "metadata"):
                boundaries.check_link_options("app/linux", package)
        with self.assertRaisesRegex(ValueError, "FFI"):
            boundaries.check_link_options(
                "native/asr_client", {"ffi": {"symbols": ["bad"]}}
            )

    def test_link_inputs(self):
        for product in ("nounn", "nounn-ui", "nounn-whisper"):
            for symbol in ("vx_qwen_configure", "SherpaOnnxCreateOfflineRecognizer"):
                with (
                    self.subTest(product=product, symbol=symbol),
                    self.assertRaisesRegex(ValueError, "forbidden"),
                ):
                    boundaries.audit(product, "", "T " + symbol, "")
        for product, inputs, symbols, imports in [
            ("nounn", "", "vx_keys_supervise", ""),
            ("nounn-keys", "", "vx_mic_read", ""),
            ("nounn-keys", "LOAD libggml-vulkan.a", "", ""),
            ("nounn-keys", "", "vx_evdev_open", ""),
            ("nounn", "LOAD libSherpa-onnx-core.a", "", ""),
            ("nounn", "", "blood$nounn.fakes_foo", ""),
            ("nounn", "discarded libwgpu_native.lib", "", ""),
            ("nounn-asr", "", "", "libonnxruntime.so.1"),
            ("nounn-ui", "", "_vx_mic_read", ""),
            ("nounn-ui", "nounn.asr_client.o", "", ""),
            ("nounn-asr", "libnounn.ui.pill.a", "", ""),
            ("nounn", "LOAD libggml-vulkan.a", "", ""),
            ("nounn", "", "vx_qwen_create", ""),
            ("nounn-ui", "", "vw_open", ""),
            ("nounn-asr", "", "whisper_full", ""),
            ("nounn-asr", "LOAD libwhisper.a", "", ""),
            ("nounn-asr", "", "", "libsherpa-onnx-c-api.so"),
            ("nounn-whisper", "LOAD libsherpa-onnx-core.a", "", ""),
            ("nounn-whisper", "", "vx_mic_read", ""),
            ("nounn-whisper", "", "", "libggml.so.0"),
            ("nounn", "", "", "libSomething.dylib -> libwgpu_native.dylib"),
        ]:
            with (
                self.subTest(product=product, inputs=inputs),
                self.assertRaisesRegex(ValueError, "forbidden"),
            ):
                boundaries.audit(product, inputs, symbols, imports)

    @patch.object(sys, "platform", "linux")
    def test_workers_need_their_engine(self):
        cpu, vulkan = "T whisper_full", "T whisper_full\nT ggml_backend_vk_init"
        for product, symbols, imports, reason in [
            ("nounn-keys", "", "libc.so.6", "supervisor"),
            ("nounn-whisper", cpu, "libvulkan.so.1", "Vulkan"),
            ("nounn-whisper", vulkan, "libc.so.6", "Vulkan"),
            ("nounn-asr", "T SherpaOnnxCreateOfflineRecognizer", "libc.so.6", "Qwen"),
            ("nounn-asr", "t vx_qwen_configure", "libc.so.6", "Sherpa"),
            (
                "nounn-asr",
                "T SherpaOnnxCreateOfflineRecognizer\nU vx_qwen_configure",
                "",
                "Qwen",
            ),
        ]:
            with (
                self.subTest(product=product, symbols=symbols),
                self.assertRaisesRegex(ValueError, reason),
            ):
                boundaries.audit(product, "", symbols, imports)
        boundaries.audit("nounn-whisper", "", vulkan, "libvulkan.so.1")
        boundaries.audit(
            "nounn-asr",
            "",
            "T SherpaOnnxCreateOfflineRecognizer\nt vx_qwen_configure",
            "libc.so.6",
        )

    @patch.object(sys, "platform", "darwin")
    def test_macos_needs_metal_and_no_linux_library(self):
        whisper, metal = "T _whisper_full", "T _ggml_backend_metal_init"
        framework = "/System/Library/Frameworks/Metal.framework/Versions/A/Metal"
        device = "U _MTLCreateSystemDefaultDevice"
        for product, symbols, imports, reason in [
            ("nounn-whisper", whisper, framework, "Metal"),
            ("nounn-whisper", f"{whisper}\n{metal}", "libSystem.B.dylib", "Metal"),
            ("nounn-ui", "T _main", framework, "renderer"),
            ("nounn", "T _blood_mac_nswindow", framework, "forbidden"),
        ]:
            with (
                self.subTest(product=product, symbols=symbols),
                self.assertRaisesRegex(ValueError, reason),
            ):
                boundaries.audit(product, "", symbols, imports)
        boundaries.audit("nounn-whisper", "", f"{whisper}\n{metal}", framework)
        boundaries.audit("nounn-ui", "", device, framework)
        boundaries.audit(
            "nounn-asr",
            "",
            "T _SherpaOnnxCreateOfflineRecognizer\nt _vx_qwen_configure",
            "libc++.1.dylib",
        )

    def test_literals_of_an_apple_link_map(self):
        kept = """# Object files:
[  1] /tmp/nounn.o
# Symbols:
0x100004000\t0x00000010\t[  1] _vx_asr_decode
<<dead>> \t0x00000008\t[  1] _whisper_full"""
        literal = "0x100004010\t0x00000010\t[  1] literal string: "
        text = f"{kept}\n{literal}nounn-whisper\n{literal}first line\nsherpa\n"
        self.assertEqual(gate["without_literals"](text), kept)

    def test_archives_of_every_linker(self):
        trace = "/a/libone.a(x.o)\n/b/libtwo.a[2](y.o)\n/b/libtwo.a[3](z.o)\n/c/libthree.a\n/d/four.o"
        self.assertEqual(
            [p.name for p in gate["archives"](trace)],
            ["libone.a", "libtwo.a", "libthree.a"],
        )
        with (
            patch.dict(gate["audit_link"].__globals__, HOST="macos"),
            self.assertRaisesRegex(ValueError, "no archive"),
        ):
            gate["audit_link"]("nounn", ["map", "/d/four.o"], "main", "libSystem")

    def test_archive_paths_with_parentheses(self):
        win = r"C:\Program Files (x86)\lib (amd64)\neutral.LIB"
        unix = "/tmp/sdk (local)/more (a (b))/neutral.a"
        trace = f"{win}(obj.obj)\n{win}\n{unix}[12](member.o)\n{unix}(x.o)\n"
        trace += "/foo.a.d/demo.o\n/tmp/sdk (local)/x.obj\nexample.a.bak\n"
        self.assertEqual(list(gate["archives"](trace)), [Path(win), Path(unix)])

    def test_linker_warnings_are_not_archive_paths(self):
        trace = """ld: warning: object file (/x/libggml.a[3](ggml.o)) was built for newer 'macOS' version (15.0) than being linked (14.0)
  lld-link: warning: duplicate symbol in /x/other.lib(member.obj)
/x/actual.a[3](actual.o)"""
        self.assertEqual(list(gate["archives"](trace)), [Path("/x/actual.a")])

    @unittest.skipUnless(sys.platform.startswith("linux"), "GNU linker trace")
    def test_real_link_trace_with_parentheses(self):
        folder = Path("sdk (local)").resolve()
        folder.mkdir()
        archive = folder / "neutral.a"
        Path("unused.c").write_text("void vx_asr_decode(void) {}")
        Path("main.c").write_text("int main(void) {return 0;}")
        subprocess.run(["clang", "-c", "unused.c", "-o", "unused.o"], check=True)
        subprocess.run(["ar", "rcs", archive, "unused.o"], check=True)
        link = subprocess.run(
            ["clang", "-Wl,-t", "main.c", archive, "-o", "linked"],
            check=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        self.assertIn(archive, list(gate["archives"](link.stdout)))
        with self.assertRaisesRegex(ValueError, "vx_asr_decode"):
            gate["audit_link"]("nounn", ["map", link.stdout], "main", "libc")

    @patch.object(sys, "platform", "win32")
    def test_windows_renderer(self):
        boundaries.audit("nounn-ui", "", "", "D3D12.dll")
        boundaries.audit("nounn-ui", "", "T blood_win_window_open", "")
        with self.assertRaisesRegex(ValueError, "missing renderer"):
            boundaries.audit("nounn-ui", "", "", "user32.dll")
        with self.assertRaisesRegex(ValueError, "forbidden"):
            boundaries.audit("nounn", "", "T blood_win_window_open", "")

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
                "nounn",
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
                return "nounn.mic.hello world\nnounn.text.hello world\nnounn.linux.x11.test\n"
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
        for host, listing in [
            ("linux", ""),
            ("linux", "nounn.mic.test"),
            ("macos", ""),
            ("macos", "nounn.mic.test"),
        ]:
            with (
                patch.dict(
                    gate["tests"].__globals__,
                    run=lambda *a, listing=listing, **kw: (
                        listing if "--list" in a else "executed=0"
                    ),
                    HOST=host,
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
