"""Check the committed and uncommitted sides of a card handoff."""

import json
import os
import re
import subprocess
import sys
from functools import lru_cache
from pathlib import Path

REBRAND_BASE = "0461b818d094bf2f1b5e77408e47db2d53244b2f"
REBRAND_ABI = {
    "native/asr/abi_tests.blood",
    "native/mic/abi_tests.blood",
    "native/whisper/abi_tests.blood",
    "native/asr/csrc/voice_bridge.h",
    "native/mic/csrc/voice_bridge.h",
}


def git(*args):
    return (
        subprocess.check_output(["git", *args]).decode(errors="surrogateescape").strip()
    )


def revision(ref):
    return git(
        "rev-parse", "--verify", "--quiet", "--end-of-options", ref + "^{commit}"
    )


def policy_for(card, hint):
    policy = json.loads(Path(__file__).with_name("cards.json").read_text())
    if not card:
        raise ValueError(f"missing card assignment. {hint}")
    if card not in policy["cards"]:
        raise ValueError(f"unknown card {card!r}. {hint}")
    return policy


def assignment():
    if os.getenv("CI"):
        missing = [key for key in ("NOUNN_CARD", "BASE_SHA") if not os.getenv(key)]
        if missing:
            raise ValueError(f"missing CI assignment. Set {', '.join(missing)} in CI")
        card = os.environ["NOUNN_CARD"]
        policy_for(card, "Set NOUNN_CARD to a card from tools/cards.json")
        return card, os.environ["BASE_SHA"], os.getenv("NOUNN_PREP")

    branch = git("branch", "--show-current")
    if not branch:
        raise ValueError(
            "detached HEAD. Run git switch <branch> then "
            "git config branch.<branch>.nounn-card <CARD>"
        )

    def setting(key):
        return git("config", "--default", "", "--get", f"branch.{branch}.nounn-{key}")

    card = setting("card")
    policy_for(
        card, f"Run git config branch.{branch}.nounn-card <CARD> using tools/cards.json"
    )
    return card, setting("target") or "@{upstream}", setting("prep")


def merge_base(target):
    if git("rev-parse", "--is-shallow-repository") == "true":
        git("fetch", "--unshallow", "origin")
    try:
        commit = revision(target)
    except subprocess.CalledProcessError as error:
        if os.getenv("CI"):
            raise ValueError(
                f"invalid BASE_SHA {target!r}. Fetch the CI base commit or correct BASE_SHA"
            ) from error
        branch = git("branch", "--show-current")
        raise ValueError(
            f"missing target or upstream {target!r}. "
            f"Run git config branch.{branch}.nounn-target <REF> or set the branch upstream"
        ) from error
    return git("merge-base", "HEAD", commit)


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
            or p.anchor
            or p.as_posix() != name
            or ".." in p.parts
            or p.resolve() != Path.cwd().resolve() / p
            or any(q.is_symlink() for q in [p, *p.parents])
        ):
            raise ValueError(f"unsafe path {name!r}")
        if matches(name, deny) or not matches(name, allow):
            raise ValueError(f"outside card ownership: {name!r}")


def check(base, card_id, prep):
    policy = policy_for(card_id, "Choose the assigned card from tools/cards.json")
    card = policy["cards"][card_id]
    deny = [] if card_id == "F1" else ["**/abi_tests.blood", "**/voice_bridge.h"]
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
    # Only the bootstrap push in ci.yml may rename these five ABI files.
    renamed = (
        changed & REBRAND_ABI if card_id == "Main" and base == REBRAND_BASE else set()
    )
    verify(changed - renamed, allow, deny)
    verify(renamed, allow)
    for name in sorted(renamed):
        original = subprocess.check_output(["git", "show", f"{base}:{name}"])
        expected = (
            original.replace(b"vox", b"nounn")
            .replace(b"Vox", b"Nounn")
            .replace(b"VOX", b"NOUNN")
        )
        path = Path(name)
        if not path.is_file() or path.read_bytes() != expected:
            raise ValueError(f"outside card ownership: {name!r} is not an exact rename")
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
        assigned, target, prep = assignment()
        if len(sys.argv) != 3:
            raise ValueError("usage: python3 tools/owns.py <merge-base> <card-id>")
        base, card_id = sys.argv[1:]
        if assigned != card_id or base != merge_base(target):
            raise ValueError("card or base does not match assignment")
        check(base, card_id, prep)
    except (ValueError, KeyError, OSError, subprocess.CalledProcessError) as error:
        sys.exit(f"ownership: {error}")
