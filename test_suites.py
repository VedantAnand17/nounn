"""Collect the standalone CI suites with python -m unittest discover."""

import sys
from pathlib import Path


def load_tests(loader, tests, pattern):
    # Naming this module instead of using discover passes no pattern.
    pattern = pattern or "test*.py"
    root = Path(__file__).resolve().parent
    folders = ["tools", "packaging/macos", "packaging/windows"]
    if sys.platform == "linux":
        folders.append("packaging/linux")
    for folder in folders:
        start = root / folder
        top = start.parent if (start / "__init__.py").exists() else start
        tests.addTests(loader.discover(start, pattern=pattern, top_level_dir=top))
    return tests
