"""Offline tests for native downloads, SDK extraction and frozen model inventories."""

import hashlib
import io
import json
import runpy
import subprocess
import tarfile
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
api = runpy.run_path(str(ROOT / "tools/fetch-native"))
fetch = api["fetch"]
extract_sdk = api["extract_sdk"]
SHA = hashlib.sha256(b"abc").hexdigest()
PIN = {"url": "https://example.invalid/file", "bytes": 3, "sha256": SHA}


class FetchTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.path = Path(tmp.name).resolve() / "file"
        self.part = self.path.with_suffix(".part")
        curl = patch("subprocess.run")
        self.addCleanup(curl.stop)
        self.run_curl = curl.start()

    def reply(self, payload, status="200 ", code=0):
        def run(command, **_options):
            self.assertEqual(command[:3], ["curl", "-q", "--globoff"])
            self.assertEqual(command[command.index("--proto") + 1], "=https")
            self.assertEqual(command[command.index("--proto-redir") + 1], "=https")
            self.assertEqual(command[command.index("--max-filesize") + 1], "3")
            with self.part.open("ab") as output:
                output.write(payload)
            return subprocess.CompletedProcess(command, code, status, "")

        return run

    def test_verified_cache_and_corruption(self):
        self.run_curl.side_effect = self.reply(b"abc")
        fetch(self.path, PIN)
        fetch(self.path, PIN)
        self.path.write_bytes(b"bad")
        with self.assertRaisesRegex(ValueError, "SHA-256"):
            fetch(self.path, PIN)
        self.assertFalse(self.path.exists())
        self.run_curl.assert_called_once()

    def test_bad_downloads_are_discarded(self):
        for data in (b"ab", b"bad", b"abcd"):
            with self.subTest(data=data):
                self.run_curl.side_effect = self.reply(data)
                with self.assertRaises(ValueError):
                    fetch(self.path, PIN)
                self.assertFalse(self.path.exists() or self.part.exists())

    def test_interruption_and_matching_resume(self):
        self.run_curl.side_effect = self.reply(b"a", code=18)
        with self.assertRaises(ValueError):
            fetch(self.path, PIN)
        self.assertEqual(self.part.read_bytes(), b"a")
        self.run_curl.side_effect = self.reply(b"bc", "206 bytes 1-2/3")
        fetch(self.path, PIN)
        self.assertEqual(self.path.read_bytes(), b"abc")

    def test_incorrect_range_rejected_even_if_digest_matches(self):
        self.part.write_bytes(b"a")
        self.run_curl.side_effect = self.reply(b"bc", "206 bytes 0-1/3")
        with self.assertRaisesRegex(ValueError, "Content-Range"):
            fetch(self.path, PIN)
        self.assertFalse(self.path.exists() or self.part.exists())

    def test_restart_without_range_support(self):
        self.part.write_bytes(b"a")
        replies = iter((self.reply(b"", code=33), self.reply(b"abc")))
        self.run_curl.side_effect = lambda *a, **kw: next(replies)(*a, **kw)
        fetch(self.path, PIN)
        self.assertEqual(self.path.read_bytes(), b"abc")

    def test_invalid_pins_fail_before_curl(self):
        for key, value in (("sha256", ""), ("bytes", 0), ("url", "http://unsafe")):
            with self.assertRaises(ValueError):
                fetch(self.path, {**PIN, key: value})
        self.run_curl.assert_not_called()


class ArchiveTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.path = self.root / "sdk.tar.bz2"
        self.pin = {
            "root": "sdk",
            "libraries": {"libok.a": {"bytes": 3, "sha256": SHA}},
            "skip": {"unused.a": 3},
            "max_entries": 4,
            "max_expanded_bytes": 6,
        }

    def archive(self, extra="sdk/lib/unused.a", kind=tarfile.REGTYPE):
        with tarfile.open(self.path, "w:bz2") as tar:
            for name in ("sdk", "sdk/lib"):
                entry = tarfile.TarInfo(name)
                entry.type = tarfile.DIRTYPE
                tar.addfile(entry)
            for name, mode in (("sdk/lib/libok.a", tarfile.REGTYPE), (extra, kind)):
                entry = tarfile.TarInfo(name)
                entry.type = mode
                if mode in (tarfile.SYMTYPE, tarfile.LNKTYPE):
                    entry.linkname = "sdk/lib/libok.a"
                if mode == tarfile.REGTYPE:
                    entry.size = 3
                tar.addfile(entry, io.BytesIO(b"abc"))

    def test_exact_inventory(self):
        self.archive()
        extract_sdk(self.path, self.pin, self.root)
        self.assertEqual((self.root / "libok.a").read_bytes(), b"abc")
        self.assertFalse((self.root / "unused.a").exists())

    def test_unexpected_paths_and_types_never_publish(self):
        lib = self.root / "lib"
        install = api["install_sdk"]
        cases = [
            (n, tarfile.REGTYPE)
            for n in (
                "sdk/lib/libok.a",
                "sdk/lib/../bad",
                "sdk/lib/more.a",
                "/sdk/lib/unused.a",
                "sdk/lib/sub/unused.a",
                "sdk/lib/" + "x" * 140,
                "sdk/lib/./unused.a",
                "sdk/lib//unused.a",
                r"sdk\lib\unused.a",
            )
        ]
        cases += [
            ("sdk/lib/unused.a", mode)
            for mode in (
                tarfile.SYMTYPE,
                tarfile.LNKTYPE,
                tarfile.FIFOTYPE,
                tarfile.DIRTYPE,
            )
        ]
        with patch.dict(install.__globals__, LIB=lib):
            for path, mode in cases:
                with self.subTest(path=path, mode=mode):
                    self.archive(path, mode)
                    with self.assertRaises(ValueError):
                        install(self.path, self.pin)
                    self.assertFalse(list(lib.iterdir()))

    def test_limits_include_skipped_payload_and_directories(self):
        self.archive()
        for key, value in (
            ("max_expanded_bytes", 5),
            ("max_entries", 3),
            ("skip", {"unused.a": 2}),
            ("libraries", {"libok.a": {"bytes": 3, "sha256": "0" * 64}}),
        ):
            with (
                self.subTest(key=key),
                tempfile.TemporaryDirectory() as stage,
                self.assertRaises(ValueError),
            ):
                extract_sdk(self.path, {**self.pin, key: value}, Path(stage))

    def test_model_inventories(self):
        policy = json.loads((ROOT / "core/models/archive-policy.json").read_text())
        plan = (ROOT / "PLAN.md").read_text()
        self.assertEqual(len(policy["archives"]), 4)
        for model in policy["archives"]:
            self.assertIn(model["sha256"], plan)
            required = model["required_files"]
            skipped = model["skip_files"]
            self.assertTrue(required.keys().isdisjoint(skipped))
            if model["id"].startswith("parakeet"):
                self.assertIn("encoder.int8.weights", required)
            self.assertEqual(sum(required.values()), model["installed_bytes"])
            self.assertEqual(
                sum(required.values()) + sum(skipped.values()),
                model["max_expanded_bytes"],
            )
            self.assertEqual(
                1 + len(required) + len(skipped) + len(model["skip_directories"]),
                model["max_entries"],
            )

    def test_native_pins(self):
        pins = json.loads((ROOT / "tools/native-pins.json").read_text())
        plan = (ROOT / "PLAN.md").read_text()
        for pin in [
            *pins["files"].values(),
            *pins["sherpa"].values(),
            pins["ci"]["install.sh"],
            pins["ci"]["wgpu-linux-x86_64-release.zip"],
        ]:
            self.assertIn(pin["sha256"], plan)
        for sdk in pins["sherpa"].values():
            self.assertEqual(len(sdk["libraries"]), 15)
            self.assertEqual(
                sum(spec["bytes"] for spec in sdk["libraries"].values())
                + sum(sdk["skip"].values()),
                sdk["max_expanded_bytes"],
            )
            self.assertEqual(
                2 + len(sdk["libraries"]) + len(sdk["skip"]), sdk["max_entries"]
            )
