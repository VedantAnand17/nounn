#!/usr/bin/python3
"""Local curl stand-in. Never connects to a network."""

import os
import stat
import sys
import time
from pathlib import Path

PASSED = {
    "https_proxy",
    "HTTPS_PROXY",
    "all_proxy",
    "ALL_PROXY",
    "no_proxy",
    "NO_PROXY",
    "SSL_CERT_FILE",
    "SSL_CERT_DIR",
    "CURL_CA_BUNDLE",
}
# The python3 of the Command Line Tools adds these on macOS, whatever its caller passed.
ADDED = (
    {
        "__CF_USER_TEXT_ENCODING",
        "SDKROOT",
        "CPATH",
        "LIBRARY_PATH",
        "MANPATH",
    }
    if sys.platform == "darwin"
    else set()
)


def windows_download(args, scenario):
    assert args[args.index("--output") + 1] == "-"
    assert (
        args[args.index("--write-out") + 1]
        == "%{stderr}%{http_code}:%header{content-range}"
    )
    offset = int(args[args.index("--continue-at") + 1])
    if scenario == "overflow":
        os.write(1, b"a" * 5000)
        return 1
    if scenario == "interrupt":
        assert not offset
        os.write(1, b"a")
        return 18
    if offset:
        assert offset == 1
        if scenario == "range416":
            os.write(2, b"416:")
            return 22
        if scenario == "restart":
            return 33
        os.write(1, b"bc" if scenario == "resume" else b"zz")
        os.write(2, b"206:bytes 1-2/3" if scenario == "resume" else b"206:bytes 0-1/3")
    else:
        assert scenario in ("restart", "wrong", "range416")
        os.write(1, b"abc")
        os.write(2, b"200:")
    return 0


def main() -> int:
    args = sys.argv[1:]
    assert args[0] == "-q"
    assert "--globoff" in args and "--fail" in args
    local = args[-1].startswith("http://")
    assert args[args.index("--proto") + 1] == ("=http" if local else "=https")
    assert args[-2] == "--url"
    seen = set(os.environ) - ADDED - (set() if local else PASSED)
    if os.name == "nt":
        assert seen == {"SYSTEMROOT"}
    else:
        assert os.environ["PATH"] == "/usr/bin:/bin" and os.environ["LC_ALL"] == "C"
        assert seen == {"PATH", "LC_ALL"}
    scenario = args[-1].rsplit("/", 1)[1]
    if "--output" not in args and "--config" not in args:
        assert not local and "--location" in args and "--silent" in args
        assert args[args.index("--max-redirs") + 1] == "5"
        assert args[args.index("--proto-redir") + 1] == "=https"
        assert args[args.index("--max-time") + 1] == "10"
        assert args[args.index("--max-filesize") + 1] == "262144"
        assert args[args.index("--write-out") + 1] == "%{http_code}"
        assert "--header" not in args and not sys.stdin.read()
        if scenario == "timeout":
            time.sleep(2)
        if scenario == "stderr":
            os.write(2, b"x" * 16385)
        bodies = {
            "limit": b"a" * 262144,
            "overflow": b"a" * 262145,
            "empty": b"",
            "invalid": b"\xff",
        }
        status = scenario if len(scenario) == 3 else "200"
        sys.stdout.buffer.write(
            bodies.get(scenario, b'{"ok":true}\n') + status.encode()
        )
        return 22 if scenario == "exit" else 0
    if "--output" in args:
        assert "--location" in args and "--silent" in args
        assert args[args.index("--max-redirs") + 1] == "5"
        assert args[args.index("--proto-redir") + 1] == "=https"
        assert args[args.index("--max-time") + 1] == "1800"
        assert args[args.index("--max-filesize") + 1] == "3"
        if os.name == "nt":
            return windows_download(args, scenario)
        assert args[args.index("--continue-at") + 1] == "-"
        part = Path(args[args.index("--output") + 1])
        if scenario == "overflow":
            part.write_bytes(b"a" * 5000)
            return 1
        if scenario == "interrupt":
            part.write_bytes(b"a")
            return 18
        if part.stat().st_size:
            assert part.read_bytes() == b"a"
            if scenario == "range416":
                print("416:", end="")
                return 22
            if scenario == "restart":
                return 33
            with part.open("ab") as stream:
                stream.write(b"bc" if scenario == "resume" else b"zz")
            print(
                "206:bytes 1-2/3" if scenario == "resume" else "206:bytes 0-1/3", end=""
            )
        else:
            assert scenario in ("restart", "wrong", "range416")
            part.write_bytes(b"abc")
            print("200:", end="")
        return 0
    assert args[1:3] == ["--config", "-"]
    assert "--location" not in args
    assert args[args.index("--max-redirs") + 1] == "0"
    assert args[args.index("--max-time") + 1] == "4"
    assert args[args.index("--max-filesize") + 1] == "1048576"
    assert args[args.index("--write-out") + 1] == "%{http_code}"
    assert args[args.index("--header") + 1] == "Content-Type: application/json"
    assert not any("private" in arg for arg in args)
    assert not any("authorization" in arg.lower() for arg in args)
    auth = 'header = "Authorization: Bearer private\\"a\\\\b"\n'
    expected = "" if scenario == "keyless" else auth
    if os.name == "nt":
        assert (
            sys.stdin.read() == expected + r'data-raw = "{\"private\":\"body\"}"' + "\n"
        )
    else:
        assert sys.stdin.read() == expected
        body = Path(args[args.index("--data-binary") + 1].removeprefix("@"))
        assert stat.S_IMODE(body.stat().st_mode) == 0o600 and body.stat().st_nlink == 0
        assert body.read_bytes() == b'{"private":"body"}'
    if scenario == "environment":
        keys = {k.upper() for k in PASSED} if os.name == "nt" else PASSED
        assert {k: os.environ.get(k) for k in keys} == {
            k: f"value of {k}" for k in keys
        }
    if scenario == "timeout":
        time.sleep(2)
    if scenario == "stderr":
        os.write(2, b"x" * 16385)
    if scenario == "stdout":
        os.write(1, b"x" * 1048577)
    print('{"n":200}' + (scenario if len(scenario) == 3 else "200"), end="")
    return 22 if scenario == "exit" else 0


if __name__ == "__main__":
    sys.exit(main())
