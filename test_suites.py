"""Collect the four standalone CI suites with python -m unittest discover."""

from pathlib import Path


def load_tests(loader, tests, pattern):
    root = Path(__file__).resolve().parent
    for folder in ("tools", "packaging/linux", "packaging/macos", "packaging/windows"):
        start = root / folder
        top = start.parent if (start / "__init__.py").exists() else start
        tests.addTests(loader.discover(start, pattern=pattern, top_level_dir=top))
    return tests
