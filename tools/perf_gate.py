#!/usr/bin/env python3
"""Validate Blood benchmark JSON or the programs in a staged release."""

import argparse
import json
import sys
from pathlib import Path

# MiB after staging. macOS statically links wgpu, Linux ships it separately.
LIMITS = {
    "linux": {
        "nounn": 10,
        "nounn-ui": 5,
        "nounn-keys": 1,
        "nounn-asr": 40,
        "nounn-whisper": 55,
    },
    "macos": {"nounn": 14, "nounn-ui": 35, "nounn-asr": 55, "nounn-whisper": 20},
    "windows": {"nounn": 14, "nounn-ui": 35, "nounn-asr": 55, "nounn-whisper": 65},
}


def benchmarks(report, required):
    if (
        not isinstance(report, dict)
        or report.get("ok") is not True
        or report.get("error")
        or report.get("errors")
    ):
        raise ValueError("Blood reported errors")
    rows = report.get("benchmarks")
    if not isinstance(rows, list) or not rows:
        raise ValueError("no benchmarks ran")
    seen = set()
    for row in rows:
        if (
            not isinstance(row, dict)
            or row.get("error")
            or row.get("errors")
            or row.get("ok", True) is not True
        ):
            raise ValueError("benchmark reported errors")
        name = row.get("name")
        if not isinstance(name, str) or not name or name in seen:
            raise ValueError(f"invalid or duplicate benchmark name: {name}")
        seen.add(name)
        stats = row.get("stats")
        iterations = stats.get("total_iters") if isinstance(stats, dict) else None
        if type(iterations) is not int or iterations <= 0:
            raise ValueError(f"{name} has no iterations")
    missing = set(required) - seen
    if missing:
        raise ValueError(f"missing benchmarks: {', '.join(sorted(missing))}")


def sizes(platform, folder):
    for path in folder.rglob("*"):
        if path.name.lower() in {"nounn-qwen-asr", "nounn-qwen-asr.exe"}:
            raise ValueError(f"obsolete worker: {path}")
    for name, limit in LIMITS[platform].items():
        path = folder / (name + ".exe" if platform == "windows" else name)
        if not path.is_file() or path.is_symlink():
            raise ValueError(f"missing program: {path}")
        size = path.stat().st_size
        if not 0 < size <= limit * 1024**2:
            raise ValueError(f"{path}: {size} bytes outside 1 byte to {limit} MiB")
        print(f"{path.name}: {size} bytes (limit {limit} MiB)")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    bench = commands.add_parser("bench")
    bench.add_argument(
        "report",
        help="blood bench --json output or - for stdin",
    )
    bench.add_argument("required", nargs="+", help="fully qualified benchmark names")
    size = commands.add_parser("sizes")
    size.add_argument("platform", choices=LIMITS)
    size.add_argument("folder", type=Path)
    args = parser.parse_args()
    if args.command == "bench":
        data = (
            sys.stdin.read()
            if args.report == "-"
            else Path(args.report).read_text(encoding="utf-8")
        )
        benchmarks(json.loads(data), args.required)
    else:
        sizes(args.platform, args.folder)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as error:
        sys.exit(f"perf gate: {error}")
