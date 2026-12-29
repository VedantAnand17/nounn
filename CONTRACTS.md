# Contracts

Frozen after F1.
The source is authoritative: this page only says who owns what.

| File | Holds |
|---|---|
| `contracts/types.blood` | Shared vocabulary |
| `contracts/services.blood` | OS and hardware boundaries |
| `contracts/ui.blood` | UI schema, [PLAN.md section 2](PLAN.md#frozen-ui-schema) |
| `contracts/wire.blood` | Frame codec and size limit |
| `contracts/codec.blood` | Typed messages, tags and queue limits |
| `contracts/json.blood` | Strict JSON rules |
| `native/{mic,asr}/csrc/voice_bridge.h` | C ABI, two identical copies |

## Services

Every service is called from the main loop of `nounn` and never blocks it.
The last column says where the slow work happens.

| Service | Implementer | Fake | Work runs on |
|---|---|---|---|
| `Mic` | `nounn.mic` `MiniaudioMic` (N1) | `FakeMic` | Audio callback thread, through the C ring |
| `AsrLink` | `nounn.asr_client` `WorkerAsr` (N2) | `FakeAsrLink` | One `nounn-asr`, `nounn-whisper` or `nounn-qwen-asr` process, chosen by the model's backend. Abort and reaping off the main loop. |
| `Hotkeys` | `PortalHotkeys` (L1), `EvdevHotkeys` (L2), `X11Hotkeys` (L3), `nounn.macos.hotkeys` (M1), `nounn.windows.hotkeys` (W1a) | `FakeHotkeys` | Main loop on Linux and macOS. Hook thread on Windows. |
| `Injector` | `DesktopInjector` (L4), `X11Injector` (L3), `nounn.macos.inject` (M2), `nounn.windows.inject` (W1b) | `FakeInjector` | Main loop, helper programs as children |
| `Tray` | `DbusTray` (L5), `nounn.macos.tray` (M3), `nounn.windows.tray` (W1c) | `FakeTray` | Main loop |
| `Notify` | `DbusNotify` (L5), `nounn.macos.tray` (M3), `nounn.windows.tray` (W1c) | `FakeNotify` | Main loop |
| `Permissions` | `nounn.macos.permissions` (M4) | `FakePermissions` | Main loop |
| `Net` | `nounn.net` `CurlNet` (C5S) | `FakeNet` | `curl` child and a background worker |
| `Archive` | `nounn.net` `LibArchive` (C5S) | `FakeArchive` | Background worker |
| `Secrets` | `nounn.app.shell` `SecretStore` | `FakeSecrets` | Main loop for at most 2 s when a key is first read or changed. `secret-tool` as a child, else a file with mode 0600. |

The polish key exists only behind `Secrets`: settings hold the endpoint and model, and a `Snapshot` only says whether there is a key.

`Event` and `Action` are internal to `nounn.engine`, not contracts.

## Changing a contract

One pull request that touches only `contracts/`, `fakes/`, both headers and the lock, while no other card is in flight.
Regenerate the lock from the repository root:

```sh
python3 - <<'PY'
from hashlib import sha256
from pathlib import Path

paths = [*Path("contracts").glob("*.blood"), *Path("native").glob("*/csrc/voice_bridge.h")]
lines = [f"{sha256(p.read_bytes()).hexdigest()}  {p.as_posix()}\n" for p in sorted(paths)]
Path("contracts.lock").write_text("".join(lines))
PY
```

`sha256sum -c contracts.lock` checks the bytes.
