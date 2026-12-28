"""Check the committed and uncommitted sides of a card handoff."""

import json
import os
import re
import subprocess
import sys
from functools import lru_cache
from pathlib import Path


def git(*args):
    return (
        subprocess.check_output(["git", *args]).decode(errors="surrogateescape").strip()
    )


def revision(ref):
    return git("rev-parse", "--verify", "--end-of-options", ref + "^{commit}")


def assignment():
    if os.getenv("CI"):
        return os.environ["VOX_CARD"], os.environ["BASE_SHA"], os.getenv("VOX_PREP")
    branch = git("symbolic-ref", "--short", "HEAD")

    def setting(key):
        return git("config", "--default", "", "--get", f"branch.{branch}.vox-{key}")

    return setting("card"), setting("target") or "@{upstream}", setting("prep")


def merge_base(target):
    if git("rev-parse", "--is-shallow-repository") == "true":
        git("fetch", "--unshallow", "origin")
    return git("merge-base", "HEAD", revision(target))


@lru_cache(None)
def pattern(glob):
    parts = glob.split("/")
    return re.compile(
        "".join(
            (
                r"(?:[^/]+/)*"
                if part == "**"
                else re.escape(part).replace(r"\*", "[^/]*") + "/"
            )
            for part in parts[:-1]
        )
        + (".+" if parts[-1] == "**" else re.escape(parts[-1]).replace(r"\*", "[^/]*")),
        re.DOTALL,
    )


def matches(path, globs):
    return any(pattern(g).fullmatch(path) for g in globs)


def paths(*args):
    raw = subprocess.check_output(["git", *args])
    return {os.fsdecode(p) for p in raw.split(b"\0") if p}


def diff(*refs):
    return paths("diff", "--no-renames", "--name-only", "-z", *refs, "--")


def verify(paths, allow, deny=()):
    for name in sorted(paths):
        if name == "BLOCKED.md":
            raise ValueError("BLOCKED.md present or changed, handoff blocked")
        p = Path(name)
        if (
            "\\" in name
            or ":" in name
            or p.is_absolute()
            or p.as_posix() != name
            or ".." in p.parts
            or p.resolve() != Path.cwd() / p
            or any(q.is_symlink() for q in [p, *p.parents])
        ):
            raise ValueError(f"unsafe path {name!r}")
        if matches(name, deny) or not matches(name, allow):
            raise ValueError(f"outside card ownership: {name!r}")


def check(base, card_id, prep):
    policy = json.loads(Path(__file__).with_name("cards.json").read_text())
    card = policy["cards"][card_id]
    deny = ["**/abi_tests.blood", "**/voice_bridge.h"] if card_id != "F1" else []
    prepared = set()
    allow = card["allow"]
    if card_id in ("N1", "N2", "C7", "F2", "M3", "W1a"):
        deny.append("**/package.blood")
    if "prepare" in card:
        if not prep or not re.fullmatch("[0-9a-f]{40}", prep) or prep == base:
            raise ValueError("missing trusted preparation commit")
        git("merge-base", "--is-ancestor", base, prep)
        git("merge-base", "--is-ancestor", prep, "HEAD")
        prepared = diff(base, prep)
        verify(prepared, card["prepare"])
        if not prepared:
            raise ValueError("empty preparation")
        base = prep
        allow = card["transfer"]
        deny = policy["protected"]
    elif prep:
        raise ValueError("unexpected preparation")
    changed = diff(base, "HEAD") | diff("--cached", "HEAD") | diff()
    changed |= paths("ls-files", "--others", "--exclude-standard", "-z")
    if Path("BLOCKED.md").exists():
        changed.add("BLOCKED.md")
    verify(changed, allow, deny)
    # A symlink in a committed tree or index can be hidden by a local deletion.
    trees = [("ls-tree", "-r", "-z", "HEAD"), ("ls-files", "-s", "-z")]
    if prep:
        trees.append(("ls-tree", "-r", "-z", prep))
    for args in trees:
        for record in paths(*args):
            mode, name = record.split("\t", 1)
            if (name in changed or name in prepared) and mode.startswith(
                ("120000", "160000")
            ):
                raise ValueError(f"unsafe git entry: {name}")
    print(f"ownership OK ({card_id}, {len(changed)} worker paths)")


if __name__ == "__main__":
    try:
        base, card_id = sys.argv[1:]
        assigned, target, prep = assignment()
        if assigned != card_id or base != merge_base(target):
            raise ValueError("card or base does not match assignment")
        check(base, card_id, prep)
    except (ValueError, KeyError, OSError, subprocess.CalledProcessError) as error:
        sys.exit(f"ownership: {error}")
