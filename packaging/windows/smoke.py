"""Usage: python packaging/windows/smoke.py ZIP

Audits the unpacked release and runs it the way Explorer, a terminal and a script do.
Every check runs, so that one failure does not hide the next.
"""

import csv
import ctypes
import io
import os
import subprocess
import sys
import tempfile
import threading
import time
import zipfile
from ctypes import wintypes
from pathlib import Path

from audit import audit

if sys.platform != "win32":
    sys.exit("The Windows smoke test requires Windows.")

NEW_CONSOLE = (
    0x10  # What Explorer does for a console program. A GUI program ignores it.
)
DETACHED = 0x8
CONSOLE_CLASSES = ("ConsoleWindowClass", "CASCADIA_HOSTING_WINDOW_CLASS")
DIALOG_CLASS = "#32770"
WM_CLOSE = 0x10

user32 = ctypes.WinDLL("user32")
kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
VISIT = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
user32.EnumWindows.argtypes = [VISIT, wintypes.LPARAM]
user32.EnumChildWindows.argtypes = [wintypes.HWND, VISIT, wintypes.LPARAM]
user32.IsWindowVisible.argtypes = [wintypes.HWND]
user32.PostMessageW.argtypes = [
    wintypes.HWND,
    wintypes.UINT,
    wintypes.WPARAM,
    wintypes.LPARAM,
]
for name in ("GetClassNameW", "GetWindowTextW"):
    getattr(user32, name).argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
user32.GetWindowThreadProcessId.argtypes = [wintypes.HWND, wintypes.LPDWORD]
kernel32.GetStdHandle.restype = wintypes.HANDLE
kernel32.ReadConsoleOutputCharacterW.argtypes = [
    wintypes.HANDLE,
    wintypes.LPWSTR,
    wintypes.DWORD,
    wintypes._COORD,
    wintypes.LPDWORD,
]

failures = []


def check(ok, what):
    print("ok  " if ok else "FAIL", what, flush=True)
    if not ok:
        failures.append(what)


def text_of(window, read):
    buffer = ctypes.create_unicode_buffer(512)
    read(window, buffer, len(buffer))
    return buffer.value


def windows(parent=None):
    found = []
    visit = VISIT(lambda window, _: found.append(window) or True)
    if parent is None:
        user32.EnumWindows(visit, 0)
    else:
        user32.EnumChildWindows(parent, visit, 0)
    return found


def consoles():
    return {
        w
        for w in windows()
        if user32.IsWindowVisible(w)
        and text_of(w, user32.GetClassNameW) in CONSOLE_CLASSES
    }


class Watch:
    """Remembers every console window that shows up, however briefly."""

    def __enter__(self):
        self.before, self.seen, self.stop = consoles(), set(), threading.Event()
        self.thread = threading.Thread(target=self.poll)
        self.thread.start()
        return self

    def poll(self):
        while not self.stop.wait(0.005):
            self.seen |= consoles() - self.before

    def __exit__(self, *_):
        self.stop.set()
        self.thread.join()


def until(ready, seconds):
    end = time.monotonic() + seconds
    while not (result := ready()) and time.monotonic() < end:
        time.sleep(0.05)
    return result


def running():
    table = subprocess.run(
        ["tasklist", "/FO", "CSV", "/NH"], capture_output=True, text=True, check=True
    ).stdout
    rows = csv.reader(io.StringIO(table))
    return sorted(r[0].lower() for r in rows if r and r[0].lower().startswith("nounn"))


def call(program, *args, env=None):
    """Runs to the end. A program that does not get there is killed, and its output still shown."""
    process = subprocess.Popen(
        [program, *args],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        env=env,
    )
    try:
        out, err = process.communicate(timeout=20)
    except subprocess.TimeoutExpired:
        process.kill()
        out, err = process.communicate()
    print(f"     {program.name} {' '.join(map(str, args))} -> {process.returncode}")
    print(f"     {out.strip()!r} {err.strip()!r}", flush=True)
    return subprocess.CompletedProcess(process.args, process.returncode, out, err)


def screen():
    """What the console of this process shows."""
    size = 80 * 60
    buffer, read = ctypes.create_unicode_buffer(size + 1), wintypes.DWORD()
    handle = kernel32.GetStdHandle(-11 & 0xFFFFFFFF)
    if not kernel32.ReadConsoleOutputCharacterW(
        handle, buffer, size, wintypes._COORD(0, 0), ctypes.byref(read)
    ):
        raise ctypes.WinError(ctypes.get_last_error())
    return buffer.value


def terminal(program, answer):
    """The other side of `check_terminal`, in a console of its own."""
    codes = [
        subprocess.run([program, flag], check=False, timeout=30).returncode
        for flag in ("--version", "--help", "--quit")
    ]
    Path(answer).write_text(f"{codes} {screen()}", encoding="utf-8")


def check_command_line(nounn, version, tmp, env):
    check(
        call(nounn, "--version").stdout == f"nounn {version}\n", "--version into a pipe"
    )
    check(call(nounn, "--help").stdout.startswith("usage: nounn"), "--help into a pipe")
    check(call(nounn, "--quit", env=env).returncode == 1, "--quit without a Nounn")
    answer = tmp / "screen.txt"
    subprocess.run(
        [sys.executable, __file__, "--terminal", nounn, answer],
        check=False,
        creationflags=NEW_CONSOLE,
        env=env,
        timeout=60,
    )
    shown = answer.read_text(encoding="utf-8") if answer.exists() else ""
    print("     " + " ".join(shown.split()), flush=True)
    check(shown.startswith("[0, 0, 1]"), "exit codes in a terminal")
    for line in (f"nounn {version}", "usage: nounn", "nounn: not running"):
        check(line in shown, f"a terminal shows {line!r}")


def dialog(app):
    """The message box of this process, if it shows one."""
    pid = wintypes.DWORD()
    for w in windows():
        user32.GetWindowThreadProcessId(w, ctypes.byref(pid))
        if pid.value == app.pid and text_of(w, user32.GetClassNameW) == DIALOG_CLASS:
            return w
    return None


def dialog_text(window):
    return [text_of(w, user32.GetWindowTextW) for w in windows(window)]


def answers(nounn, app, env):
    """Whether this Nounn is up. Says why if it is not."""

    def state():
        if app.poll() is not None or dialog(app):
            return "broken"
        return call(nounn, "--open", env=env).returncode == 0 and "up"

    if until(state, 15) == "up":
        return True
    shown = dialog(app)
    print(f"     exit {app.poll()}, dialog {dialog_text(shown) if shown else None}")
    app.kill()
    app.wait()
    call(nounn, env=env)
    return False


def check_resident(nounn, env):
    with Watch() as watch:
        silent = subprocess.Popen([nounn, "--version"], creationflags=DETACHED)
        check(silent.wait(30) == 0, "--version without any console")
        app = subprocess.Popen([nounn], creationflags=NEW_CONSOLE, env=env)
        up = answers(nounn, app, env)
        check(up, "nounn.exe starts from Explorer and answers --open")
        if up:
            check(until(lambda: "nounn-ui.exe" in running(), 10), "nounn-ui.exe starts")
            time.sleep(5)
            print(f"     running: {running()}", flush=True)
            check("nounn-ui.exe" in running(), "nounn-ui.exe keeps its window open")
            check(app.poll() is None and not dialog(app), "nounn.exe stays alive")
            check(call(nounn, "--quit", env=env).returncode == 0, "--quit is answered")
            try:
                code = app.wait(15)
            except subprocess.TimeoutExpired:
                code = "none"
                app.kill()
            check(code == 0, f"nounn.exe leaves with 0, got {code}")
        check(until(lambda: not running(), 15), f"nothing is left, got {running()}")
    check(not watch.seen, f"no console window, saw {len(watch.seen)}")


def check_dialog(nounn, env):
    homeless = {
        k: v for k, v in env.items() if k not in ("LOCALAPPDATA", "USERPROFILE")
    }
    app = subprocess.Popen([nounn], creationflags=NEW_CONSOLE, env=homeless)
    found = until(lambda: dialog(app), 10)
    check(bool(found), "a fatal error opens a dialog")
    if found:
        said = dialog_text(found)
        print(f"     {said}", flush=True)
        check(any("LOCALAPPDATA" in s for s in said), "the dialog says what is wrong")
        user32.PostMessageW(found, WM_CLOSE, 0, 0)
    try:
        check(app.wait(10) == 1, "a fatal error exits with 1")
    except subprocess.TimeoutExpired:
        check(False, "a fatal error ends the program")
        app.kill()


def check_whisper(worker, tmp):
    """The warmup asks every GPU whether it could take this file, and is done if none can."""
    loader = Path(os.environ["SystemRoot"], "System32/vulkan-1.dll")
    print(f"     {loader} exists: {loader.exists()}", flush=True)
    model = tmp / "model"
    model.mkdir()
    (model / "ggml-none.bin").write_bytes(b"none")
    check(call(worker, "--warmup", model).returncode == 0, "Whisper falls back to CPU")


def main(package):
    with tempfile.TemporaryDirectory(
        prefix="nounn smoke ", ignore_cleanup_errors=True
    ) as directory:
        tmp = Path(directory)
        with zipfile.ZipFile(package) as archive:
            archive.extractall(tmp)
        folder = tmp / Path(package).stem
        version = folder.name.split("-")[1]
        audit(folder)
        local = tmp / "local"
        local.mkdir()
        env = {**os.environ, "LOCALAPPDATA": str(local)}
        nounn = folder / "nounn.exe"
        pill = call(folder / "nounn-ui.exe", "--headless-pill")
        check(pill.stdout == "pill 220x40 pen 118x32\n", "the pill lays out")
        check_whisper(folder / "nounn-whisper.exe", tmp)
        check_command_line(nounn, version, tmp, env)
        check_resident(nounn, env)
        check_dialog(nounn, env)
    if failures:
        sys.exit(f"{len(failures)} checks failed: {'; '.join(failures)}")


if __name__ == "__main__":
    if sys.argv[1:2] == ["--terminal"] and len(sys.argv) == 4:
        terminal(*sys.argv[2:])
    elif len(sys.argv) == 2:
        main(sys.argv[1])
    else:
        sys.exit(__doc__)
