"""Parse Blood manifests and check the frozen production edges and source boundaries."""

import hashlib
import json
import re
import sys
from pathlib import Path

# Package, direct production deps. Unqualified names are from the Blood distribution.
GRAPH = {
    "contracts": "nounn.contracts",
    "fakes": "nounn.fakes nounn.contracts",
    "core/engine": "nounn.engine nounn.contracts",
    "core/update": "nounn.update",
    "core/text": "nounn.text",
    "core/store": "nounn.store sql sql.sqlite",
    "core/models": "nounn.models nounn.contracts",
    "core/polish": "nounn.polish nounn.contracts",
    "core/session": "nounn.session nounn.contracts nounn.engine nounn.text nounn.polish audio",
    "native/mic": "nounn.mic nounn.contracts",
    "native/asr": "nounn.asr nounn.contracts audio",
    "native/asr_worker": "nounn.asr_worker nounn.asr",
    "native/asr_client": "nounn.asr_client nounn.contracts",
    "native/whisper": "nounn.whisper nounn.contracts audio",
    "os/linux/keys": "nounn.linux.keys",
    "os/net": "nounn.net nounn.contracts",
    "os/update": "nounn.os.update nounn.update",
    "ui/main": "nounn.ui.main ui nounn.contracts",
    "ui/pill": "nounn.ui.pill ui nounn.contracts",
    "ui/app": "nounn.ui.app ui ui.app nounn.contracts nounn.ui.main nounn.ui.pill",
}
GRAPH["app/shell"] = (
    "nounn.app.shell nounn.contracts nounn.session nounn.store nounn.models nounn.polish "
    "nounn.mic nounn.asr_client sql.sqlite"
)
REQUIRED = set(GRAPH)
GRAPH["ui/web"] = "nounn.ui.web ui ui.web nounn.contracts nounn.ui.pill nounn.ui.main"
FFI = {
    "native/mic",
    "native/asr",
    "native/whisper",
    "os/net",
    "os/update",
    "os/linux/keys",
    "ui/web",
}
HOST = {"linux": "linux", "darwin": "macos", "win32": "windows"}[sys.platform]
for system, services in {
    "linux": "portal evdev x11 inject tray",
    "macos": "hotkeys inject tray permissions",
    "windows": "hotkeys inject tray",
}.items():
    app = f"app/{system}"
    GRAPH[app] = (
        f"nounn.app.{system} nounn.app.shell nounn.contracts nounn.engine nounn.session nounn.text nounn.store "
        "nounn.models nounn.polish nounn.mic nounn.asr_client nounn.net sql.sqlite"
    )
    for service in services.split():
        folder = f"os/{system}/{service}"
        GRAPH[folder] = f"nounn.{system}.{service} nounn.contracts"
        GRAPH[app] += " " + GRAPH[folder].split()[0]
        if folder != "os/linux/inject":
            FFI.add(folder)
    if system == "windows":
        GRAPH["os/windows/probe"] = (
            "nounn.windows.probe nounn.contracts nounn.windows.hotkeys nounn.windows.inject nounn.windows.tray"
        )
REQUIRED.update(k for k in GRAPH if k.startswith(("app/linux", "os/linux/")))

# Strings and comments cannot introduce fields, even inside a multiline Dep.
TOKEN = re.compile(
    r'//[^\n]*|r(#+)".*?"\1|""".*?"""|"(?:\\.|[^"\\])*"|'
    r"'(?:\\.|[^'\\])'|\w+|[^\s]",
    re.DOTALL,
)

# Keywords that an if expression can follow. Any other word before if ends a pattern.
BEFORE_IF = {"assert", "else", "fail", "in", "move", "return", "try"}


def tokens(text):
    return [m[0] for m in TOKEN.finditer(text) if not m[0].startswith("//")]


def manifest(path, kind):
    stream = iter(t for t in tokens(Path(path).read_text()) if t != ",")

    def expect(want):
        if next(stream, None) != want:
            raise ValueError(f"{path}: expected {want}")

    def value(first):
        if first == "[":
            return [value(token) for token in iter(lambda: next(stream), "]")]
        if first.startswith('"'):
            return json.loads(first)
        if first == ".":
            return "." + next(stream)
        if first in {"true", "false"}:
            return first == "true"
        expect("{")
        fields = {}
        while (key := next(stream)) != "}":
            if key in fields:
                raise ValueError(f"{path}: duplicate {key}")
            expect(":")
            fields[key] = value(next(stream))
        return fields

    expect(kind)
    result = value(kind)
    if next(stream, None):
        raise ValueError(f"{path}: trailing data")
    return result


def packages():
    members = manifest("workspace.blood", "Workspace")["members"]
    if len(set(members)) != len(members) or not REQUIRED <= set(members) <= set(GRAPH):
        raise ValueError("unexpected or missing workspace member")
    return {path: manifest(Path(path) / "package.blood", "Package") for path in members}


def exhaustive_matches(path, text):
    # This is lexical inference, not type checking. Aliases and arbitrary function
    # results need an explicit binding type or qualified variant to be recognizable.
    words = tokens(text)
    if "match" not in words:
        return
    protected = {"Phase", "Event", "Action"}
    pairs = {}
    stack = []
    for i, word in enumerate(words):
        if word in ("(", "{", "["):
            stack.append(i)
        elif word in (")", "}", "]") and stack:
            pairs[stack.pop()] = i

    def top_level(start, end):
        while start < end:
            yield start
            start = pairs.get(start, start) + 1

    def qualified(i):
        return words[i] in protected and words[i + 1 : i + 2] == ["."]

    def variant_pattern(i):
        if not qualified(i):
            return False
        after = i + 3
        if after in pairs:
            after = pairs[after] + 1
        return words[after : after + 1] in (["|"], ["if"]) or words[
            after : after + 2
        ] == ["=", ">"]

    def has_wildcard(arms):
        # A guard can end in a lowercase name too, as in .Idle if ready => ...
        guarded = False
        for k in arms:
            if words[k] == "if":
                # A guard follows a complete pattern. In an arm body, if starts an
                # expression, so an operator or a keyword comes before it.
                before = words[k - 1]
                if before in BEFORE_IF or not re.search(r"[\w)}\]\"']$", before):
                    continue
                guarded = True
            elif words[k : k + 2] == ["=", ">"]:
                if guarded and words[k - 1] != "_":
                    guarded = False
                    continue
                guarded = False
            else:
                continue
            if words[k - 2] != "." and re.fullmatch(r"[a-z_]\w*", words[k - 1]):
                return True
        return False

    def path_end(i):
        while words[i + 1 : i + 2] == ["."]:
            i += 2
        return i

    def protected_subject(start, end):
        while start < end:
            if words[start] == "move":
                start += 1
            elif words[start] == "(" and pairs.get(start) == end - 1:
                start += 1
                end -= 1
            else:
                break
        if end == start + 1:
            return words[start] in bindings
        if words[end - 2 : end] == ["(", ")"]:
            end -= 2
        return words[end - 2 : end] == [".", "phase"] or any(
            qualified(k) for k in top_level(start, end)
        )

    bindings = set()
    scopes = []
    for i, word in enumerate(words):
        if word in ("fn", "test") and not scopes:
            bindings.clear()
        elif word == "{":
            scopes.append(bindings.copy())
        elif word == "}" and scopes:
            bindings = scopes.pop()
        elif word == ":" and i + 1 < len(words):
            end = path_end(i + 1)
            if end < len(words) and words[end] in protected:
                bindings.add(words[i - 1])
            elif words[i - 2 : i - 1] == ["let"]:
                bindings.discard(words[i - 1])
        elif word == "let" and i + 3 < len(words) and words[i + 2] == "=":
            start = i + 3
            end = path_end(start)
            if protected_subject(start, end + 1):
                bindings.add(words[i + 1])
            else:
                bindings.discard(words[i + 1])
        elif word == "for" and words[i + 2 : i + 3] == ["in"]:
            end = path_end(i + 3)
            if words[end - 2 : end + 1] == ["engine", ".", "step"]:
                bindings.add(words[i + 1])
        elif word == "match":
            start = i + 1
            body = next(
                (k for k in top_level(start, len(words)) if words[k] == "{"), None
            )
            if body not in pairs:
                continue
            arms = list(top_level(body + 1, pairs[body]))
            if not has_wildcard(arms):
                continue
            if protected_subject(start, body) or any(variant_pattern(k) for k in arms):
                raise ValueError(f"{path}: wildcard in Phase, Event or Action match")


def references(path, name, allowed, ffi):
    text = path.read_text()

    # Keep expressions inside interpolated strings. Raw and literal text are inert.
    def code(m):
        if m[0].startswith("//") or m[1]:
            return " "
        if m[0].startswith('"'):
            return (
                " " + " ".join(re.findall(r"\$\{([^}]*)", m[0].replace("$$", ""))) + " "
            )
        return m[0]

    source = re.sub(r"\s*\.\s*", ".", TOKEN_SUB.sub(code, text)).replace("r#", "")
    if not ffi and re.search(r"\b(?:extern|Unsafe|std\.ffi)\b", source):
        raise ValueError(f"{path}: FFI outside a bridge")
    if name == "nounn.update" and re.search(r"\b(?:needs|provide|std\.sys)\b", source):
        raise ValueError(f"{path}: update policy must be pure")
    if name == "nounn.engine":
        if re.search(r"\bneeds\b", source):
            raise ValueError(f"{path}: engine must be pure")
        # Permit propagation only in a catch block.
        stack = []
        for match in re.finditer(r"\bcatch\s*\{|[{}]|\b_\s*=>\s*\??", source):
            token = match[0]
            if token == "}":
                stack.pop()
            elif token.endswith("{"):
                stack.append(token.startswith("catch"))
            elif not (stack and stack[-1] and token.endswith("?")):
                raise ValueError(f"{path}: engine wildcard")
    exhaustive_matches(path, text)
    for ns in re.findall(r"\bnamespace\s+([\w.]+)", source):
        if ns != name and not ns.startswith(name + "."):
            raise ValueError(f"{path}: foreign namespace {ns}")
    for ref in re.findall(r"(?<![\w.])(?:nounn|ui|sql|audio)(?:\.\w+)+", source):
        candidates = [n for n in NAMES if ref == n or ref.startswith(n + ".")]
        if not candidates or max(candidates, key=len) not in allowed:
            raise ValueError(f"{path}: undeclared reference {ref}")


TOKEN_SUB = re.compile(r'//[^\n]*|r(#+)".*?"\1|"(?:\\.|[^"\\])*"', re.DOTALL)
NAMES = {item for row in GRAPH.values() for item in row.split()}
C_EXT = {".c", ".cc", ".cpp", ".cxx", ".h", ".hpp", ".m", ".mm", ".s"}
VENDORED = {"native/mic/csrc/miniaudio.h", "native/asr/csrc/c-api.h"}
# What build-native and a model download leave behind, out of Git.
FETCHED = ("native/whisper/lib/", "native/asr/build/", "os/net/lib/")


def check_link_options(root, package):
    gui = root in ("app/windows", "ui/app")
    if "windows" in package:
        keys = {"icon", "product", "description"} if gui else set()
        if root in ("native/asr_worker", "native/whisper"):
            keys = {"product"}
        meta = package["windows"]
        if (
            not keys
            or not isinstance(meta, dict)
            or not meta.keys() <= keys
            or not all(isinstance(value, str) for value in meta.values())
        ):
            raise ValueError(f"{root}: unexpected Windows metadata")

    # Neither the GUI linker flag nor the empty std.os.Libc declaration
    # grants permission to add package-local C sources or extern services.
    ffi = package.get("ffi")
    if gui and ffi == {"windows": {"ld_flags": ["-Wl,/SUBSYSTEM:WINDOWS"]}}:
        return
    if root in ("native/asr_client", "app/linux", "app/macos", "app/windows"):
        if ffi != {}:
            raise ValueError(f"{root}: expected empty FFI declaration")
    elif "ffi" in package and root not in FFI:
        raise ValueError(f"{root}: FFI outside a bridge")


def check():
    data = packages()
    names = {p["name"] for p in data.values()}
    if len(names) != len(data):
        raise ValueError("duplicate package name")
    for root, p in data.items():
        name = p["name"]
        want, *deps = GRAPH[root].split()
        prod = [d["name"] for d in p.get("deps", [])]
        test = [d["name"] for d in p.get("test_deps", [])]
        if "caps" not in p or not isinstance(p["caps"], list):
            raise ValueError(f"{root}: explicit caps required")
        if root == "core/update" and p["caps"]:
            raise ValueError(f"{root}: update policy must be pure")
        # Allow the shell to adopt both update packages together in Wave 3.
        if root == "app/shell" and "nounn.update" in prod:
            deps.extend(["nounn.update", "nounn.os.update"])
        if name != want or sorted(prod) != sorted(deps):
            raise ValueError(f"{root}: wrong production graph {name} -> {prod}")
        program = root in (
            "app/linux",
            "app/macos",
            "app/windows",
            "native/asr_worker",
            "native/whisper",
            "ui/app",
            "ui/web",
            "os/windows/probe",
            "os/linux/keys",
        )
        if p.get("entry") != (name + ".main" if program else None):
            raise ValueError(f"{root}: unexpected entry point")
        for dep in prod + test:
            if dep.startswith("nounn.") and dep not in names:
                raise ValueError(f"{root}: missing member {dep}")
            if dep.split(".")[0] == "ui" and not name.startswith("nounn.ui."):
                raise ValueError(f"{root}: renderer dependency")
        if (
            root
            in {
                "native/mic",
                "native/asr",
                "native/whisper",
                "os/net",
                "os/update",
                "os/linux/portal",
                "os/linux/tray",
                "os/linux/evdev",
                "os/linux/keys",
                "os/linux/x11",
                "os/macos/hotkeys",
                "os/macos/inject",
                "os/macos/permissions",
                "os/macos/tray",
            }
            and "ffi" not in p
        ):
            raise ValueError(f"{root}: missing FFI declaration")
        ffi = root in FFI and "ffi" in p
        check_link_options(root, p)
        for path in Path(root).rglob("*"):
            if path.as_posix().startswith(FETCHED):
                continue
            if path.name == "package.blood" and path.parent != Path(root):
                raise ValueError(f"nested package: {path}")
            if path.is_symlink():
                raise ValueError(f"symlink in package: {path}")
            ext = path.suffix.lower()
            if ext not in C_EXT | {".blood"} or path.as_posix() in VENDORED:
                continue
            if len(path.read_bytes().splitlines()) > 400:
                raise ValueError(f"{path}: over 400 lines")
            if ext in C_EXT:
                if not ffi:
                    raise ValueError(f"{path}: C outside a bridge")
                if path.name == "voice_bridge.h":
                    header = re.sub(
                        r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"',
                        " ",
                        path.read_text(),
                        flags=re.DOTALL,
                    )
                    if re.search(r"\(\s*\*", header):
                        raise ValueError(f"{path}: function pointer")
            elif path.name != "package.blood":
                allowed = {name, *prod}
                if path.name.endswith("_tests.blood"):
                    allowed.update(test)
                references(path, name, allowed, ffi)
    print(f"boundaries OK ({len(data)} packages)")


def audit(product, inputs, symbols, dynamic):
    """Check the pre-GC inputs, linked symbol table and runtime library closure."""
    common = r"nounn[._-]fakes|fake(?:mic|asrlink|injector|hotkeys|tray|notify|permissions|net|secrets|archive)\b"
    renderer = r"wgpu|blood_(?:mac|win)_|nounn[._-]ui|blood\$ui[._]|libui(?:\.|_)"
    sherpa = (
        r"sherpa|onnx[_-]?runtime|vx_(?:asr|vad)_\w+|voice_asr|nounn[._-]asr(?!_client)"
    )
    qwen = r"nounn[._-]qwen|vx_qwen_"
    whisper = (
        r"nounn[._-]whisper|voice_whisper|\b_?vw_\w+|\b_?whisper_\w+|libwhisper|ggml"
    )
    worker = f"{sherpa}|{qwen}|{whisper}"
    client = r"(?:nounn[._-]|lib|[/\\])asr[_-]client"
    mic = r"nounn[._-]mic|vx_mic_|voice_mic|miniaudio|(?:lib|[/\\])mic\."
    forbidden = {
        "nounn": [renderer, worker, r"vx_keys_supervise"],
        "nounn-keys": [mic, renderer, worker, client, r"vx_evdev_"],
        "nounn-ui": [mic, worker, client],
        "nounn-asr": [mic, renderer, client, whisper],
        "nounn-whisper": [mic, renderer, client, sherpa, qwen],
    }[product]
    for text, patterns in [
        (inputs, forbidden),
        (symbols, forbidden),
        (dynamic, [*forbidden, worker]),
    ]:
        match = re.search("|".join([common, *patterns]), text, re.IGNORECASE)
        if match:
            raise ValueError(f"{product}: forbidden link input {match[0]}")
    if product == "nounn-asr" and re.search(
        r"(?:sherpa|onnxruntime)[\w.-]*\.(?:so|dylib|dll)\b", inputs, re.IGNORECASE
    ):
        raise ValueError("dynamic ASR dependency")
    if product == "nounn-asr":
        if not re.search(r"\b[Tt]\s+_?SherpaOnnxCreateOfflineRecognizer\b", symbols):
            raise ValueError("missing Sherpa worker symbol")
        if not re.search(r"\b[Tt]\s+_?vx_qwen_configure\b", symbols):
            raise ValueError("missing Qwen symbol")
    if product == "nounn-keys" and not re.search(r"\bvx_keys_supervise\b", symbols):
        raise ValueError("missing keyboard supervisor")
    # A build without its GPU backend would still work, but many times slower.
    backend = {
        "linux": ("Vulkan", r"\bggml_backend_vk_init\b", r"\blibvulkan\.so"),
        "darwin": ("Metal", r"\b_?ggml_backend_metal_init\b", r"\bMetal\.framework\b"),
    }.get(sys.platform)
    if product == "nounn-whisper" and backend:
        gpu, symbol, library = backend
        if not (re.search(symbol, symbols) and re.search(library, dynamic)):
            raise ValueError(f"missing {gpu} backend")
    if (
        product == "nounn-ui"
        and hashlib.sha256(Path("ui/app/main.blood").read_bytes()).hexdigest()
        != "ad8ad39617ab9627d9a2c2da13297b4a4938f7eb902bf4ed994d1efcb16ff6de"
        and not re.search(
            {
                "linux": r"wgpu",
                # The manifest links Metal.framework, so only its use proves a renderer.
                "darwin": r"\b_MTLCreateSystemDefaultDevice\b",
                "win32": r"d3d12|blood_win_",
            }[sys.platform],
            symbols + dynamic,
            re.IGNORECASE,
        )
    ):
        raise ValueError("missing renderer")


if __name__ == "__main__":
    try:
        check()
    except (OSError, ValueError, KeyError, StopIteration) as e:
        sys.exit(f"boundaries: {e}")
