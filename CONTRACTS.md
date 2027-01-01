# Contracts

Frozen after F1.
The source defines the interfaces and their ownership.

| File | Holds |
|---|---|
| `contracts/types.blood` | Shared vocabulary |
| `contracts/services.blood` | OS and hardware boundaries |
| `contracts/ui.blood` | UI schema, [PLAN.md section 2](PLAN.md#frozen-ui-schema) |
| `contracts/wire.blood` | Frame codec and size limit |
| `contracts/codec.blood` | Typed messages, tags and queue limits |
| `contracts/json.blood` | Strict JSON rules |
| `native/{mic,asr}/csrc/voice_bridge.h` | C ABI, two identical copies |

## Processes

Linux ships five binaries.
The resident `nounn` talks to `nounn-ui` and the selected speech worker over framed pipes.
`nounn-asr` handles Parakeet, Moonshine and Qwen3-ASR, and `nounn-whisper` handles Whisper.
Only Linux ships `nounn-keys`, which supervises the keyboard filter during exclusive forwarding.

## Services

The main loop calls the services below.
The last column says where the slow work happens.

| Service | Implementer | Fake | Work runs on |
|---|---|---|---|
| `Mic` | `nounn.mic` `MiniaudioMic` (N1) | `FakeMic` | Background device open, then audio callback through the C ring |
| `AsrLink` | `nounn.asr_client` `WorkerAsr` (N2) | `FakeAsrLink` | Selected speech worker, with a POSIX pipe reader and background reaper |
| `Hotkeys` | `PortalHotkeys` (L1), `EvdevHotkeys` (L2), `X11Hotkeys` (L3), `nounn.macos.hotkeys` (M1), `nounn.windows.hotkeys` (W1a) | `FakeHotkeys` | Main loop on Linux and macOS. Hook thread on Windows. |
| `Injector` | `DesktopInjector` (L4), `X11Injector` (L3), `nounn.macos.inject` (M2), `nounn.windows.inject` (W1b) | `FakeInjector` | Main loop, helper programs as children |
| `Tray` | `DbusTray` (L5), `nounn.macos.tray` (M3), `nounn.windows.tray` (W1c) | `FakeTray` | Main loop |
| `Notify` | `DbusNotify` (L5), `nounn.macos.tray` (M3), `nounn.windows.tray` (W1c) | `FakeNotify` | Main loop |
| `Permissions` | `nounn.macos.permissions` (M4) | `FakePermissions` | Main loop |
| `Net` | `nounn.net` `CurlNet` (C5S) | `FakeNet` | `curl` child and a background worker |
| `Archive` | `nounn.net` `LibArchive` (C5S) | `FakeArchive` | Background worker |
| `Secrets` | `nounn.app.shell` `SecretStore` | `FakeSecrets` | Main loop for at most 2 s when a key is first read or changed. `secret-tool` as a child, else a file with mode 0600. |

On POSIX, `AsrLink.wake_fd()` returns a descriptor that signals queued worker events.
On Windows it returns `.None` and `poll()` drives the pipe.
A new `warm` starts a fresh session even when the process is reused.
`poll()` never returns events from an earlier session.

Only `Secrets` holds the polish key.
Settings hold the endpoint and model, and a `Snapshot` only says whether there is a key.

`Event` and `Action` are internal to `nounn.engine`, not contracts.

## Changing a contract

One pull request that touches only `contracts/`, `fakes/`, both headers and the lock, while no other card is in flight.
Run this from the repository root to regenerate the lock.

```sh
python3 - <<'PY'
from hashlib import sha256
from pathlib import Path

paths = [
    *Path("contracts").rglob("*.blood"),
    *(Path(f"native/{p}/csrc/voice_bridge.h") for p in ("mic", "asr")),
]
lines = [f"{sha256(p.read_bytes()).hexdigest()}  {p.as_posix()}\n" for p in sorted(paths)]
Path("contracts.lock").write_text("".join(lines))
PY
```

`sha256sum -c contracts.lock` checks the bytes.
