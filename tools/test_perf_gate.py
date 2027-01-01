import tempfile
import unittest
from pathlib import Path

import perf_gate


class BenchmarkTests(unittest.TestCase):
    def setUp(self):
        self.name = "nounn.text.bench_sum"
        self.row: dict[str, object] = {
            "name": self.name,
            "stats": {"total_iters": 4096},
        }
        self.data = {"ok": True, "benchmarks": [self.row]}

    def test_requires_every_name(self):
        perf_gate.benchmarks(self.data, [self.name])
        with self.assertRaisesRegex(ValueError, "missing"):
            perf_gate.benchmarks(self.data, [self.name, "missing"])
        self.data["benchmarks"] = []
        with self.assertRaisesRegex(ValueError, "no benchmarks"):
            perf_gate.benchmarks(self.data, [self.name])

    def test_nonzero_iterations(self):
        for invalid in (0, -1, True, None, "1"):
            self.row["stats"] = {"total_iters": invalid}
            with (
                self.subTest(value=invalid),
                self.assertRaisesRegex(ValueError, "iterations"),
            ):
                perf_gate.benchmarks(self.data, [self.name])

    def test_errors_are_fatal(self):
        for report in (
            dict(self.data, ok=False),
            dict(self.data, errors=["failed"]),
            dict(self.data, benchmarks=[dict(self.row, error="invalid")]),
        ):
            with self.assertRaisesRegex(ValueError, "errors"):
                perf_gate.benchmarks(report, [self.name])


class SizeTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.folder = Path(tmp.name)

    def test_platform_limits(self):
        for platform, limits in perf_gate.LIMITS.items():
            folder = self.folder / platform
            folder.mkdir()
            suffix = ".exe" if platform == "windows" else ""
            for name in limits:
                (folder / (name + suffix)).write_bytes(b"x")
            path = folder / ("nounn" + suffix)
            limit = limits["nounn"] * 1024**2
            with path.open("wb") as stream:
                stream.truncate(limit)
            perf_gate.sizes(platform, folder)
            with path.open("wb") as stream:
                stream.truncate(limit + 1)
            with self.assertRaisesRegex(ValueError, "outside"):
                perf_gate.sizes(platform, folder)
            path.unlink()
            with self.assertRaisesRegex(ValueError, "missing"):
                perf_gate.sizes(platform, folder)

    def test_obsolete_worker(self):
        nested = self.folder / "extra"
        nested.mkdir()
        for name in ("nounn-qwen-asr", "NOUNN-QWEN-ASR.EXE"):
            bad = nested / name
            bad.touch()
            with self.assertRaisesRegex(ValueError, "obsolete"):
                perf_gate.sizes("windows", self.folder)
            bad.unlink()
