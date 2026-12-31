# Nounn task cards

How to use this file:

1. A strong model does **F0, F1, F2**. That freezes the contracts.
2. Before every Cheap handoff commit a Strong preparation change as specified in F2.
   Give each worker the [worker prompt](#worker-prompt) and its card.
3. Each card gets its own git worktree.
   Merge only when its gate passes.

See [PLAN.md](PLAN.md) for the design and [BLOOD_CHEATSHEET.md](BLOOD_CHEATSHEET.md) for syntax.

---

## Dependency graph

| Wave | Card | Required predecessors |
|---|---|---|
| 0 | F0, F1, F2 | Serial in that order |
| 1 | C1, C3, N1, U0, L0 | F2 |
| 2 | C2 | C1 |
| 2 | C4, C5, C6 | F2 |
| 2 | C5S | C5 |
| 2 | N2 | N1 |
| 2 | U1, U2a through U2e | U0 |
| 2 | L1, L3, L4, L5 | L0 |
| 2 | L2 | L0, N1 |
| 3 | C7 | C1, C2, C3, C6, N2 |
| 3 | A1 | C4, C5, C5S, C6, C7, U1, U2a through U2e, L1 through L5 |
| 3 | P1 | A1 |
| 4 | M1, W0, U3 | A1 |
| 4 | M2, M3, M4 | M1 |
| 4 | A2 | M1 through M4 |
| 4 | W1a, W1b, W1c | W0 passed |
| 4 | A3 | W0 and all W1 cards |

Every Cheap row also waits for its own F2 preparation after the listed predecessors.
Serialize edits to shared workspace membership and the lockfile, rebasing later changes.

U0 and L0 carry the most product risk.
Start them in wave 1, not last.

**Model tiers.** `Strong` cards involve design, C, concurrency or live OS behaviour.
`Cheap` cards are pure or have a close example to copy.
Sizes: S up to 150 lines, M up to 300, L up to 400.
No file passes 400 lines.

---

## Repository tree

```text
nounn/
├─ workspace.blood        toolchain 0.0.28, members, grants
├─ blood-lint.json        { "allow": ["unwired_export"] }  removed by A1
├─ AGENTS.md  CONTRACTS.md  contracts.lock
├─ PLAN.md  BLOOD_CHEATSHEET.md  TASK_CARDS.md
├─ LICENSE  THIRD_PARTY.md
├─ tools/
│  ├─ gate                contracts.lock, boundaries, check, lint, test, ASan
│  ├─ boundaries.py       vertical isolation
│  ├─ owns.py             rejects files outside a card
│  └─ fetch-native        pinned downloads into vendor folders
├─ contracts/             nounn.contracts   FROZEN: types, services, wire
├─ fakes/                 nounn.fakes       one file per service
├─ core/                  no C, no OS names
│  ├─ engine/  text/  session/
│  └─ store/  models/  polish/
├─ native/                the C ABI lives here
│  ├─ mic/                nounn.mic         csrc/{voice_bridge.h, voice_mic.c, miniaudio.h}
│  ├─ asr/                nounn.asr         recognizer and worker loop, lib/ holds sherpa
│  ├─ asr_worker/         nounn.asr_worker  the nounn-asr program
│  └─ asr_client/         nounn.asr_client  spawns nounn-asr
├─ os/
│  ├─ net/                nounn.net         system curl
│  ├─ linux/              portal/ evdev/ x11/ inject/ tray/
│  ├─ macos/              hotkeys/ inject/ tray/ permissions/
│  └─ windows/            hotkeys/ inject/ tray/ probe/
├─ ui/                    only place that may depend on Blood's ui
│  ├─ pill/  main/        views, no services
│  ├─ app/                the nounn-ui program
│  └─ web/                Wasm demo
├─ app/                   linux/ macos/ windows/   only place layers are wired
│  └─ shell/              nounn.app.shell   the main loop that every app shares
├─ fixtures/              wav/  events/  dbus/
├─ docs/                  findings from spike cards
└─ packaging/             linux/ macos/ windows/
```

C1 and C2 share `core/engine/package.blood`.
U2a through U2e share `ui/main/package.blood` with U0.
C5 and C5S share `core/models/package.blood`.
Only foundation or designated integration owners change manifests.

---

## `AGENTS.md`, ready to copy

```markdown
# Rules
1. Edit only the repo-relative paths in your card and the exceptions in TASK_CARDS.md under Card conventions.
2. Contracts, fakes, tooling, manifests, workspace membership, lockfiles, lint policy, fixtures and acceptance tests are protected.
   Foundation, Strong preparation and integration owners have only their listed exceptions.
   Any blocked card may create or update BLOCKED.md at the root.
3. Read BLOOD_CHEATSHEET.md and run blood guide language.
4. Use blood map --sig 'std.text.eq_fold' or a fully qualified glob for public APIs.
   Inspect source for private definitions, tests and missing results.
5. Use the card's starter and compile after small changes.
6. Run python3 tools/gate <path> (py -3 tools/gate <path> on Windows) and the card's extra checks.
   Paste the last five lines.
7. Never delete, skip or weaken acceptance tests.
8. After three identical errors or an ownership conflict write BLOCKED.md and stop.
9. Match Phase, Event and Action exhaustively.

10. Never paste, type or grab keys on the real desktop from a test.
11. No AGPL or GPL code, copied or translated.

# Commands
blood check            types and ownership
blood test core/text   one package
python3 tools/gate core/text   local checks for the assigned card
```

---

## Gate tooling

### `tools/gate`

F2 implements this specification as a portable Python 3 script.
Use `python3 tools/gate [PATH...]` on Unix and `py -3 tools/gate [PATH...]` on Windows.
Below, `tools/gate` abbreviates the platform command.
Run from the repository root, use checked subprocess argument arrays and fail on any missing tool, invalid input or nonzero exit.
Print `GATE OK` only after all applicable checks pass.

1. Resolve the assigned card and target ref from trusted CI metadata, or the locally configured card and upstream for local runs.
   Fetch enough history, compute `git merge-base HEAD <target-ref>` and run `python3 tools/owns.py <merge-base> <card-id>` using the current Python interpreter.
   Use the base revision's policy and checker in CI, with reviewed bootstrap configuration for F0 through F2.
   Never accept branch-provided globs or a worker-selected tier in CI.
   In CI, a push to `main` without an assignment runs under the `Main` card, and a pull request without one fails.
   Assignments live in the `NOUNN_ASSIGNMENTS` repository variable, as `{"<PR number or push SHA>": {"card": "<card-id>", "prep": "<commit, prepared cards only>"}}`.
   For prepared cards verify the trusted Strong preparation commit descends from the merge base and is an ancestor of HEAD.
   Check base to preparation against the Strong allowlist and preparation to HEAD plus local edits against the worker allowlist.
   Reject missing or untrusted preparation IDs.
2. Verify `contracts.lock` with `hashlib.sha256` over raw bytes and an exact inventory of contract sources and both headers.
   Run `tools/boundaries.py`, `blood check` and `blood lint` for the workspace.
3. Run `blood test --skip-tag model` with the requested paths or the entire workspace with no paths.
   Mark model-dependent cases with `@tag("model")`.
   A separate pinned-model job runs `blood test --tag model native/asr native/asr_client` after N2 and rejects an empty selection.
4. Run `blood test --asan --skip-tag model` on every selected native and OS package with tests.
   With no paths enumerate all host-native and OS packages from workspace membership, including C-backed packages outside those directories.
   Include descendants of directory arguments.
   Require an actual ASan run in full Ubuntu CI, including an F1 ABI smoke test before N1.
   Record unsupported host sanitizer lanes explicitly and keep Ubuntu mandatory.
5. On Linux wrap both ordinary and ASan test commands selecting L3 under `xvfb-run -a` and L5 under `dbus-run-session --`.
   For no paths or both, use `dbus-run-session -- xvfb-run -a blood test --skip-tag model` and the same prefix on sanitizer invocations.
   Refuse a fallback to the host display or session bus.
6. Build all three host executables, including runnable F1 stubs, and run the link audit below on every full gate.
   CI always invokes the gate with no paths, even when a local card gate was narrower.

### `tools/boundaries.py`

Validate unique package names, explicit caps, declared source references and the exact production graph in F1.
Parse manifest structure, keeping test dependencies out of the production closure.
Only test sources may use test dependencies.
Reject undeclared workspace references, FFI or Unsafe outside designated FFI packages, renderer dependencies outside `nounn.ui.*`, function pointers in either header, engine wildcard matches and source files over 400 lines.
Allow propagation in catch clauses.
Exercise comments, strings, multiline declarations and transitive violations in negative tests.

| Product | Reject direct and transitive inputs |
|---|---|
| `nounn` | `nounn.fakes`, `nounn.asr`, UI packages, wgpu, sherpa, ONNX Runtime |
| `nounn-ui` | `nounn.fakes`, mic, ASR client and worker, sherpa, ONNX Runtime |
| `nounn-asr` | `nounn.fakes`, mic, UI packages, wgpu, dynamic sherpa or ONNX Runtime |

Check unstripped build inputs and linker maps for static archives, objects and symbols, plus dynamic imports via `readelf -d`, `otool -L` or `dumpbin /dependents`.
Include transitive native libraries and normalize platform prefixes and suffixes.
Fail on missing evidence or a forbidden input, even when dead stripping hides its symbols.
Verify positive controls for the actual worker and renderer once N2 and U0 land.

### `tools/owns.py`

Compare the merge base against HEAD and the working tree, including staged, unstaged and untracked paths.
Use NUL-separated output and disable rename detection so both ends of a rename are checked.
Match normalized repo-relative paths against the assigned card's allowlist in `tools/cards.json`, with single-segment `*` and recursive `**`.
Expand brace lists into separate literal paths when writing the policy.
Reject traversal and symlink escapes.
Protected paths take precedence over broad globs.
For Cheap cards always deny all manifests, lockfiles, CI, tooling, policy, contracts, fakes, fixtures, golden images, test scaffolding and every prewritten acceptance test, including renames and deletes.
Allow a root `BLOCKED.md` report on any card but never mark a blocked handoff done.

---

## Card conventions

- The gate must exit zero and end with `GATE OK`.
  F0 and F1 use their listed bootstrap checks until F2 lands.
- The protected files in AGENTS.md are read-only except for the following explicit owners.
  F0 owns bootstrap tooling, checksums and CI.
  F1 owns contracts, membership, initial manifests, C and Blood stubs, lint and locks.
  F2 owns fakes, gate tooling and Strong preparation changes.
- Each F2 preparation is a separate Strong change allowed to create its target's compiling stubs, tests, fixtures and scaffolding before handoff.
  Only the named implementation files transfer to the worker.
  F1 creates C stubs at the final paths owned by N1, N2, C5S, L1, L2, L3 and L5.
  Each implementing card replaces only its assigned stub.
- M1 and W0 own their platform packages, app manifests, initial platform C and Blood stubs, membership and lock updates.
  A1 through A3 may edit their own app manifest, `workspace.blood` and `package.lock` for integration.
  A1 also removes the temporary lint allowance and A3 may adapt `ui/app` as listed.
  U3's Strong preparation owns `ui/web/package.blood`, membership and lock updates.
  Run `blood pkg lock` and `blood pkg fetch` for dependency changes and commit the generated `package.lock`.
- Any card may create or update `BLOCKED.md` at the repository root on a blocker.
  No blanket permission to edit another card's files follows from a dependency.

---

# Wave 0 - foundation

### F0 - Toolchain and CI

| | |
|---|---|
| **Model** | Strong. Needs a human for `sudo`. |
| **Owns** | `tools/fetch-native`, `tools/native-pins.json`, `core/models/archive-policy.json`, `.github/workflows/*`, `.gitignore`, `LICENSE`, `THIRD_PARTY.md` |
| **Read-only** | [PLAN.md section 7](PLAN.md#7-os-availability) install commands, section 5 and 6 hashes |
| **Size** | M |

**Scope**

- Vedant runs the install block from PLAN.md section 7.
- `fetch-native` downloads sherpa-onnx static libs, `c-api.h`, miniaudio 0.11.26 and `silero_vad.onnx`, checks each SHA-256, and unpacks into `native/asr/lib/`, `native/asr/csrc/`, `native/mic/csrc/` and `fixtures/`.
  All are git-ignored.
- Enforce all pins from PLAN.md sections 5 through 7, including both headers and the Blood installer, before executing or unpacking anything.
  Use the section 6 curl policy for public assets and structured archive validation.
  For native SDK archives allow only the per-target paths needed by the build, separately from model rules.
  Inventory the pinned archives, freeze skip-only extras and expanded size limits and include all license obligations from section 1.
- Ubuntu CI installs section 7 dependencies plus `mesa-vulkan-drivers`.
  Pin actions to commit SHAs.
  Use the bootstrap checks through F1, then require the full no-path gate, ASan, Xvfb, private D-Bus, ownership and link checks.
  Add the model lane when N2 lands.

**Gate**

```sh
blood --version                                   # blood 0.0.28
tools/fetch-native && tools/fetch-native          # second run downloads nothing
git clone --depth 1 -b v0.0.28 https://github.com/anomalyco/blood /tmp/blood-src
cd /tmp/blood-src && blood run ui.checklist.main  # a window opens
```

**Forbidden:** committing binaries or model files.
Skipping a hash check.

---

### F1 - Contracts and package skeletons

| | |
|---|---|
| **Model** | Strong |
| **Owns** | `contracts/*`, `CONTRACTS.md`, `contracts.lock`, `workspace.blood`, `blood-lint.json`, `AGENTS.md`, `package.lock`, each F1 package path below plus `/package.blood` and the initial stubs at its listed implementation paths, `native/mic/abi_tests.blood`, `native/mic/csrc/voice_bridge.h`, `native/asr/csrc/voice_bridge.h` |
| **Read-only** | PLAN.md sections 2 and 4 |
| **Size** | M |

**Scope**

- Use the starter files below and implement `contracts/ui.blood` plus codec tests for every typed field and variant in PLAN.md section 2.
  The section 2 tables are normative for Snapshot, Command, Reply, Pill, model state, progress, IDs and stale-session behavior.
  Name the tab type `Tab` and the command action with its typed args `CommandAction`.
  Enforce the limit in both directions before mutating buffers.
  Test exact-boundary, oversized, malformed, fragmented, stale and duplicate messages.
- Create the Linux, core, native and desktop UI packages below, the fakes manifest, compiling Blood and C stubs at the final implementation paths and three buildable entry points.
  Reserve UI stubs for U0 and include a runnable ABI version test.
- Copy PLAN.md section 4 to both named headers.
  Generate `contracts.lock` with Python hashlib over `contracts/*.blood` and both headers.
  Record each service, implementer, fake and thread in `CONTRACTS.md`.
- Add the typed Archive service required by C5S, with start, poll and cancel operations, and declare the native libarchive linkage in `os/net/package.blood`.
- Require nonblocking service calls.
  Use the PLAN.md section 2 tick minima even with only settings open or a transfer, restore or polish pending.
  Freeze FIFO bounds, suffix retries after partial writes, overflow failure and loading cancellation in AsrLink tests.
  Injection permits one pending operation.
  A true cancel before dispatch prevents delivery and schedules guarded cleanup.
  Continue ticking until cleanup finishes and reject a concurrent start while busy.
  A false cancel leaves the pending result intact.
  After a successful paste wait asynchronously for the platform delay, then restore only if both ownership and generation still match.
  Skip restoration if either check is unavailable.

| Package | Path | `caps` | Depends on |
|---|---|---|---|
| `nounn.contracts` | `contracts` | `[]` | |
| `nounn.fakes` | `fakes` | `[]` | contracts |
| `nounn.engine` | `core/engine` | `[]` | contracts, test: fakes |
| `nounn.text` | `core/text` | `[]` | |
| `nounn.session` | `core/session` | `[.Fs]`, required by audio | contracts, engine, text, polish, audio, test: fakes |
| `nounn.store` | `core/store` | `[.Clock, .Fs, .Random, .Stdio]` | sql, sql.sqlite |
| `nounn.models` | `core/models` | `[.Fs, .Process]` | contracts, test: fakes |
| `nounn.polish` | `core/polish` | `[]` | contracts, test: fakes |
| `nounn.mic` | `native/mic` | `[]` | contracts |
| `nounn.asr` | `native/asr` | `[.Fs, .Stdio]` | contracts, audio |
| `nounn.asr_worker` | `native/asr_worker` | `[.Fs, .Stdio]` | asr. Entry `nounn.asr_worker.main`. |
| `nounn.asr_client` | `native/asr_client` | `[.Process, .Clock]` | contracts |
| `nounn.net` | `os/net` | `[.Fs, .Process, .Clock]` | contracts, libarchive |
| `nounn.linux.portal`, `nounn.linux.tray` | `os/linux/portal`, `os/linux/tray` | `[]` | contracts, libdbus |
| `nounn.linux.evdev`, `nounn.linux.x11` | `os/linux/evdev`, `os/linux/x11` | `[]` | contracts, X11 and Xtst for x11 only |
| `nounn.linux.inject` | `os/linux/inject` | `[.Process, .Clock]` | contracts |
| `nounn.ui.pill`, `nounn.ui.main` | `ui/pill`, `ui/main` | `[]` | ui, contracts |
| `nounn.ui.app` | `ui/app` | `[.Stdio, .Clock, .Fs, .Env]` | ui, ui.app, contracts, ui.pill, ui.main. Entry `nounn.ui.app.main`. |

`nounn.app.shell` in `app/shell` holds what every resident app shares: the main loop, settings, history, models and command line.
It depends on `nounn.contracts`, `nounn.session`, `nounn.store`, `nounn.models`, `nounn.polish`, `nounn.mic`, `nounn.asr_client` and `sql.sqlite`, plus `nounn.fakes` in tests.
It names no operating system service.
Each app answers its `Desk` service instead.

Each resident app uses the union of its dependencies' caps and its own host services.
Its complete production dependency list is the common list plus exactly one platform row.

| App | Direct production dependencies |
|---|---|
| Common | `nounn.app.shell`, `nounn.contracts`, `nounn.engine`, `nounn.session`, `nounn.text`, `nounn.store`, `nounn.models`, `nounn.polish`, `nounn.mic`, `nounn.asr_client`, `nounn.net`, `sql.sqlite` |
| `nounn.app.linux` in `app/linux` | `nounn.linux.portal`, `nounn.linux.evdev`, `nounn.linux.x11`, `nounn.linux.inject`, `nounn.linux.tray` |
| `nounn.app.macos` in `app/macos` (M1) | `nounn.macos.hotkeys`, `nounn.macos.inject`, `nounn.macos.tray`, `nounn.macos.permissions` |
| `nounn.app.windows` in `app/windows` (W0) | `nounn.windows.hotkeys`, `nounn.windows.inject`, `nounn.windows.tray` |

Platform services depend on `nounn.contracts` and native OS libraries only.
No app links `nounn.asr`, `nounn.fakes`, the Windows probe or the renderer.
Only test dependencies may reference `nounn.fakes`.
The resident starts both child executables by path.

**Change rule after F1:** a contract change is its own pull request touching only `contracts/`, `fakes/`, the headers and the lock.
A strong model writes it, and it merges while no other card is in flight.

**Gate:** `tools/gate contracts` once F2's tools exist.
Until then `blood check && blood lint && blood test contracts`.

**Forbidden:** logic in `contracts/` beyond the frame codec.
Service methods that block.

#### `contracts/types.blood`

```blood
/// Frozen vocabulary shared by every vertical. Data only: no IO, no logic.
namespace nounn.contracts

/// Sample rate every buffer crossing a contract uses (mono f32).
pub const SAMPLE_RATE: u32 = 16_000

@derive(Copy, Eq, Show)
pub enum Phase { Idle, Arming, Recording, Transcribing, PostProcessing, Injecting }

@derive(Copy, Eq, Show)
pub enum Stage { Mic, Asr, Polish, Inject }

@derive(Copy, Eq, Show)
pub enum HotkeyEdge { Down, Up }

/// How text reached the focused app. `ClipboardOnly` means the user must paste.
@derive(Copy, Eq, Show)
pub enum Delivery { Typed, Pasted, ClipboardOnly }

@derive(Copy, Eq, Show)
pub enum HostError {
    PermissionDenied
    Unsupported
    DeviceLost
    Failed { code: i32 }
}

@derive(Copy, Eq, Show)
pub enum Backend { Parakeet, Moonshine, Whisper }

@derive(Eq, Show)
pub struct ModelRef { pub id: str, pub dir: str, pub backend: Backend }

@derive(Eq, Show)
pub enum AsrEvent {
    Ready { session_id: u64 }
    Speech { session_id: u64, active: bool }
    Text { session_id: u64, text: str }
    Failed { session_id: u64, code: i32 }
    Exited
}

@derive(Copy, Eq, Show)
pub enum TrayFace { Idle, Listening, Working, Error }

@derive(Copy, Eq, Show)
pub enum TrayCommand { Toggle, OpenSettings, Quit }

@derive(Copy, Eq, Show)
pub enum Permission { Microphone, InputMonitoring, Accessibility }

@derive(Copy, Eq, Show)
pub enum PermissionState { Granted, Denied, Unknown, NotNeeded }

@derive(Copy, Eq, Show)
pub enum DownloadEnd { Done, Failed { code: i32 } }

@derive(Eq, Show)
pub enum PostEnd { Done { body: str }, Failed { code: i32 } }
```

#### `contracts/services.blood`

```blood
/// Frozen OS and hardware boundaries. Nothing here blocks longer than one frame.
namespace nounn.contracts

/// Microphone. `read` never blocks and returns the number of samples written.
pub service Mic {
    fn start(device: str) fails { HostError }
    fn read(mut out: [f32]) -> u64 fails { HostError }
    fn dropped() -> u64
    fn stop()
}

/// The ASR worker, seen from `nounn`. `poll` never blocks. `kill` is cancel and unload.
pub service AsrLink {
    fn warm(session_id: u64, model: ModelRef) fails { HostError }
    fn feed(session_id: u64, pcm: [f32]) fails { HostError }
    fn finish(session_id: u64) fails { HostError }
    fn poll() -> Option<AsrEvent> fails { HostError }
    fn kill()
    fn wake_fd() -> Option<i32>
}

/// Global push-to-talk key. `poll` never blocks.
pub service Hotkeys {
    fn bind(chord: str) fails { HostError }
    fn poll() -> Option<HotkeyEdge>
    fn wake_fd() -> Option<i32>
}

/// Puts text into the focused app.
pub service Injector {
    fn start(session_id: u64, text: str) fails { HostError }
    fn poll() -> Option<Delivery> fails { HostError }
    fn cancel(session_id: u64) -> bool
}

/// Tray icon and menu. `poll` never blocks.
pub service Tray {
    fn show(face: TrayFace) fails { HostError }
    fn poll() -> Option<TrayCommand>
    fn wake_fd() -> Option<i32>
}

pub service Notify {
    fn send(title: str, body: str) fails { HostError }
}

pub service Permissions {
    fn status(p: Permission) -> PermissionState
    fn open_settings(p: Permission) fails { HostError }
}

/// HTTPS through the system `curl`. Nothing here blocks: start, then poll.
pub service Net {
    fn download(url: str, part: str, bytes: u64) fails { HostError }
    fn download_poll() -> Option<DownloadEnd> fails { HostError }
    fn download_cancel()
    fn post(url: str, key: str, body: str, timeout_ms: u64) fails { HostError }
    fn post_cancel()
    fn post_poll() -> Option<PostEnd> fails { HostError }
}

/// OS keychain. API keys never go in SQL, files or argv.
pub service Secrets {
    fn get(name: str) -> Option<str> fails { HostError }
    fn set(name: str, value: str) fails { HostError }
}
```

#### `contracts/wire.blood`

```blood
/// Pipe frames between `nounn`, `nounn-asr` and `nounn-ui`: u32 LE payload length, u8 tag, payload.
namespace nounn.contracts

pub const MAX_FRAME: u64 = 1_048_576

@derive(Eq, Show) pub struct Frame { pub tag: u8, pub body: Vec<u8> }

pub fn put_frame(mut out: std.bytes.Bytes, tag: u8, body: [u8]) fails { std.Malformed } {
    if body.len() > MAX_FRAME { fail std.Malformed { at: 0 } }
    out.push_u32_le(body.len().to_u32())
    out.push_byte(tag)
    out.push_bytes(body)
}

/// Takes one whole frame off the front of `buf`, or `.None` until enough bytes arrive.
pub fn take_frame(mut buf: Vec<u8>) -> Option<Frame> fails { std.Malformed } {
    if buf.len() < 5 { return .None }
    let n = buf[0].to_u64() + buf[1].to_u64() * 256 + buf[2].to_u64() * 65_536 + buf[3].to_u64() * 16_777_216
    if n > MAX_FRAME { fail std.Malformed { at: 0 } }
    if buf.len() < 5 + n { return .None }
    let frame = Frame { tag: buf[4], body: buf.slice(5, 5 + n) }
    buf = buf.slice(5 + n, buf.len())
    .Some(frame)
}
```

#### `contracts/wire_tests.blood`

```blood
namespace nounn.contracts

test "frames survive a split read" {
    let out = std.bytes.Bytes.new()
    put_frame(mut out, 3, std.bytes.of_str("hello"))?
    let all = std.bytes.Bytes.into_vec(move out)
    let buf = all.slice(0, 6)
    assert take_frame(mut buf)? is .None
    buf.push_bytes(all.view_of()[6..10])
    let .Some(f) = take_frame(mut buf)? else { assert false; return }
    assert f.tag == 3
    assert std.text.from_utf8_slice(f.body)? == "hello"
    assert buf.is_empty()
}

test "oversized frames fail in both directions" {
    let out = std.bytes.Bytes.new()
    let big: Vec<u8> = Vec.filled(MAX_FRAME + 1, 0)
    assert try { put_frame(mut out, 3, big)?; false } catch { std.Malformed { .. } => true }
    assert out.view_of().len() == 0
    let buf: Vec<u8> = [1, 0, 16, 0, 3]
    assert try { let _ = take_frame(mut buf)?; false } catch { std.Malformed { .. } => true }
}
```

---

### F2 - Fakes and gate

| | |
|---|---|
| **Model** | Strong |
| **Owns** | `fakes/*`, `tools/gate`, `tools/boundaries.py`, `tools/owns.py`, `tools/test_gate.py`, `tools/cards.json`, `fixtures/**`, per-card preparation paths under Card conventions |
| **Read-only** | `contracts/*` |
| **Size** | M |

**Scope**

- Implement the three tools specified above and freeze each ownership allowlist.
  Keep fakes free of production entry points.
- One fake per service: `FakeMic`, `FakeAsrLink`, `FakeHotkeys`, `FakeInjector`, `FakeTray`, `FakeNotify`, `FakePermissions`, `FakeNet`, `FakeSecrets`, `FakeArchive`.
- Copy the `FakeInjector` shape from the cheat sheet.
  Each fake records its calls, can fail on request through its `...Ctl` service, and is fed events by tests.
- `tools/test_gate.py` plants each violation in a temporary copy and asserts the gate fails: lock drift, undeclared package, fake used in production code, C outside an FFI package, `ui` outside `nounn.ui.*`, missing `caps`, a wildcard in the engine, a 401-line file, a function pointer in the header.

**Gate:** `tools/gate fakes contracts && python3 tools/test_gate.py && ruff check tools && ruff format --check tools && ty check tools`

Also test a forbidden static archive, missing no-path ASan, leaked host display or bus, model-tag filtering, merge-base renames and Cheap changes to a manifest or protected test.

#### Strong preparation before each Cheap card

After predecessors merge, a Strong owner commits compiling stubs with exact signatures and prewritten acceptance tests for the specific card.
Prepare `fixtures/wav/*` with licensed golden audio and expected transcripts, `fixtures/events/*` and `fixtures/dbus/*` with sanitized recorded events, and shared headless helpers under `ui/main/` and `ui/pill/` before their consumers.
Include the N1 C harness before L2, U0 tab stubs and screenshot baselines before U1/U2, platform stubs before M2/M4/W1 and package smoke tests before P1.
Prepare the WAV and bus fixtures before N2 and L1/L5 even though those cards are Strong.
For U3 create its manifest and add the member before handoff.
Record protected test, fixture and golden paths in the trusted card policy.
Require a clean `blood check` and demonstrate each acceptance test builds and reaches its assertion.
For shared packages, use separate worktrees from the same green base and keep each preparation specific to the assigned worker.
Keep pending behavioral failures in the prepared worktree base for that card, outside the shared green branch.
Merge the preparation and implementation together after the full gate passes.
Never skip or weaken a test to make the stub pass.

---

# Wave 1 - five cards in parallel

### C1 - Engine

| | |
|---|---|
| **Model** | Cheap |
| **Owns** | `core/engine/engine.blood` |
| **Read-only** | `contracts/types.blood`, `core/engine/engine_tests.blood` (acceptance), PLAN.md section 2 state diagram |
| **Start from** | F2 stub in `core/engine/engine.blood` and the transition table below |
| **Size** | M |

**Scope** - implement `pub fn Engine.step(mut e: Engine, move ev: Event, now_ms: u64) -> Vec<Action>`.
Use a pure state machine without clock access.
The F2 stub declares Phase from contracts, an increasing session_id, raw text, polish switch, worker state (Absent, Loading, Ready), idle timestamp and unload_after_ms defaulting to 60,000.
The following names describe events and ordered actions.
Carry session_id on all asynchronous events and actions.

| Current phase and event | New phase and actions |
|---|---|
| Idle, KeyDown | Increment session_id, enter Arming, StartMic then WarmModel. Track the worker as Loading at spawn, even before release. |
| Arming, MicReady | Recording |
| Active, Ready | Keep phase, mark worker Ready |
| Arming, KeyUp | StopMic, abort the worker, clear its state, Idle |
| Recording, KeyUp | StopMic, Transcribing, queue Finish after all PCM |
| Transcribing, Text | Blank goes Idle. Otherwise save raw text and either Polish in PostProcessing or Inject in Injecting. |
| PostProcessing, Polished or polish failure | Inject the accepted result or saved raw text, enter Injecting |
| Injecting, delivery complete | Idle |
| Active, accepted Cancel or fatal failure | StopMic exactly once if still capturing, cancel outstanding work, kill any loading or busy worker, clear its state and invalidate the session. Enter Idle and flash only failures. |
| Idle, Tick at or past unload deadline | Unload a retained worker once and clear its state |

Set the idle timestamp on entry to Idle.
Clear the worker on spawn failure or exit.
Ignore stale IDs, wrong-phase results and repeated edges by explicitly naming all variants.
Late injection cancellation leaves completion and guarded restore pending.
Do not derive Copy for an engine holding text.

**Acceptance tests:** the six rules in PLAN.md section 2, cancel before Ready with no orphan or late paste, plus one seeded test that sends random events and asserts `StartMic` and `StopMic` always balance once idle.

**Gate:** `tools/gate core/engine`

**Forbidden:** any `needs`.
Any `_ =>`.

---

### C3 - Text rules

| | |
|---|---|
| **Model** | Cheap |
| **Owns** | `core/text/rules.blood` |
| **Read-only** | `core/text/rules_tests.blood` (acceptance) |
| **Size** | S |

**Scope**

- `pub fn apply(text: str, rules: Vec<Rule>) -> str` and `pub fn tidy(text: str) -> str`.
  Rule has public fields `from: str`, `to: str` and `enabled: bool`.
- Scan left to right by Unicode scalar.
  A word character is `std.text.is_alphanumeric` or underscore.
  Require start/end of input or a nonword scalar immediately outside both ends of a candidate.
  Treat apostrophes, hyphens and emoji as delimiters.
  Match the interior literally using `std.text.eq_fold` on equal scalar counts, without normalization, whitespace folding or multi-scalar expansion.
- Ignore disabled and empty sources.
  At a shared start take the longest source by scalar count, breaking ties by original vector order.
  Emit replacement verbatim, advance past consumed input and never rescan output.
- `tidy` separately trims and collapses runs of `std.text.is_whitespace` to one ASCII space and applies `std.text.upper_char` to the first `std.text.is_alphabetic` scalar only.

| Input | Ordered rules or function | Output |
|---|---|---|
| `NOUNN!` | nounn → Nounn | `Nounn!` |
| `nounnel nounn2 _nounn nounn_` | nounn → X | `nounnel nounn2 _nounn nounn_` |
| `nounn-nounn's` | nounn → X | `X-X's` |
| `😀nounn😀` | nounn → X | `😀X😀` |
| `猫nounn` | nounn → X | `猫nounn` |
| `ZÜRICH` | Zürich → Z | `Z` |
| `STRASSE` | straße → road | `STRASSE` |
| `café` (e + U+0301) | café → coffee | `café` |
| `New York` | new → N, new york → NYC | `NYC` |
| `new  york` | new york → NYC | `new  york` |
| `a b` | a → b, b → a | `b a` |
| `a` | A → first, a → second | `first` |
| `a` | a → X (disabled), a → Y | `Y` |
| `...élan   déjà` | tidy | `...Élan déjà` |

**Acceptance tests:** a 30-row input and output table, including non-ASCII words, overlapping rules, and `a` to `b` with `b` to `a`.

**Gate:** `tools/gate core/text`

**Forbidden:** slicing a `str` at an unchecked byte index: it traps inside a character.

---

### N1 - Microphone

| | |
|---|---|
| **Model** | Strong |
| **Owns** | `native/mic/*.blood` except the manifest, `native/mic/csrc/voice_mic.c`, `native/mic/mic_tests.blood` |
| **Read-only** | `native/mic/csrc/voice_bridge.h` (frozen), `contracts/services.blood` |
| **Start from** | `NativeMic` in the cheat sheet, and the F1 stub `native/mic/csrc/voice_mic.c` |
| **Size** | M |

**Scope**

- The mic half of the header, with miniaudio 0.11.26 compiled once.
- Capture config: `ma_format_f32`, 1 channel, 16,000 Hz. miniaudio converts from the device rate.
- Include `voice_bridge.h` from the same directory.
  Allocate 131,072 float slots per handle with lock-free C11 atomic monotonic read and write counters and a dropped counter.
  Initialize them to zero before capture.
  The producer loads the read index with acquire, copies at most the free capacity in up to two spans using mask 131,071, release-stores the new write index and adds rejected newest samples to dropped.
  The consumer acquire-loads write, copies up to the available count and caller capacity, then release-stores read.
  Use unsigned differences across wrap, keep each index single-writer and stop callbacks before freeing.
  Share the producer with `vx_test_push` on a stopped test device only.
- `vx_mic_devices` returns JSON `[{"id","name","default"}]`.
  Copy device IDs before the next enumeration.
- `NativeMic` as a `linear struct`, and `layer MiniaudioMic: nounn.contracts.Mic`.
- Device removal returns `VX_E_LOST`.

**Acceptance tests:** ABI version matches.
Samples keep order.
Overflow is counted.
Wraparound is exact.
Null-backend capture yields about 4,000 frames in 250 ms.

**Gate:** `tools/gate native/mic && blood test --tsan native/mic`

**Forbidden:** locks, allocation, logging or Blood calls in the callback.
Changing the header.

---

### U0 - Overlay spike and `nounn-ui` shell

| | |
|---|---|
| **Model** | Strong, with a human to look at the screen |
| **Owns** | `ui/app/main.blood`, `ui/app/hud.blood`, `ui/app/ipc.blood`, `ui/app/lifecycle_tests.blood`, `ui/main/main.blood`, initial U1 and U2 stub paths listed below, `fixtures/ui/**`, `docs/overlay-findings.md` |
| **Read-only** | `contracts/wire.blood`, cheat sheet UI section |
| **Start from** | The scoped child messages and `open_hud` in the cheat sheet |
| **Size** | S |

**Scope**

- Answer: can the pill sit bottom-center under `Runner`, or does it need its own `ui.Window.open_layer` loop?
  `Runner` sets no layer anchors.
- Try GNOME, KDE and Sway.
  A nested or VM session is fine.
- Record for each: position, stacking, focus kept by the target app, first-frame time, RSS.
- Build the real `nounn-ui` executable now.
  Decode partial stdin frames for Pill, OpenMain, Snapshot and Reply.
  Emit session-bound Cancel and numbered Command frames on stdout, keeping diagnostics on stderr.
  Wait for a matching Hidden frame before hiding the pill after a Cancel request.
  Follow PLAN.md section 2's validation, bounded queues and partial writes.
  Poll through a 25 ms timer while alive, including the no-window grace period, optionally waking earlier on readable stdin.
  Exit immediately on EOF.
- Freeze the cheat sheet's exact `UiState` (snapshot, tab, drafts, error), `TabMsg` (Edit, Submit) and `UiMsg` (Select and five typed child variants) in `ui/main/main.blood`.
  Own the tab bar, child scopes, draft initialization, response handling and the command counter.
  Use `View.scope` and a typed move wrapper for every child.
  Deliver compiling U1 and U2 stubs with the final signatures so later cards only replace their own files.
- Own `nounn-ui --headless-render out.png --frames 2`.
  Feed a deterministic session and 24 known levels through the real frame decoder, render the listening pill and exit without a display.
  Own screenshot scripts, reference images and dimensions under `fixtures/ui/`.
  Record renderer, fonts, scale and comparison tolerances.
  Only a reviewed Strong U0 follow-up may refresh reference images.
- Run a headless pipe lifecycle test with a fake clock.
  Open and update settings without recording, dispatch a tab command and match its reply, close the last window and verify the child is alive at 9,999 ms.
  Reopen to cancel the deadline, hide again, exit at 10,000 ms and separately verify immediate EOF exit.
  Include stale Cancel and a slow stdout reader.

**Gate:** `tools/gate ui/app ui/main ui/pill`, plus the scripted screenshot and a completed desktop table in `docs/overlay-findings.md` with one screenshot per desktop.

**Forbidden:** faking a GNOME pill with a normal window.
It can take focus from the target app.

---

### L0 - Linux spike

| | |
|---|---|
| **Model** | Strong, with a human at the keyboard |
| **Owns** | `docs/linux-findings.md`, `spikes/linux/*` (deleted after merge) |
| **Read-only** | PLAN.md section 7 |
| **Size** | S |

**Scope:** answer each question with a command and its output.

1. Does the GNOME GlobalShortcuts portal deliver both `Activated` and `Deactivated` for a held chord?
2. Which triggers does it accept: bare Right Alt, Super plus key, F-keys?
3. Must an unsandboxed app call the host `Registry.Register` first?
4. Does Shift+Insert paste in GNOME Terminal, Ghostty, Firefox and VS Code when both clipboard and primary are set?
   Does Ctrl+V?
5. Does the RemoteDesktop portal allow typing on GNOME, and how often does it prompt?
6. How long must we wait before restoring the clipboard?

**Gate:** all six answered in `docs/linux-findings.md`.
L1 to L5 cite it.

**Forbidden:** adding udev rules or changing GNOME settings without asking.

---

# Wave 2 - parallel

### C2 - Gestures

| | |
|---|---|
| **Model** | Cheap |
| **Owns** | `core/engine/gesture.blood` |
| **Read-only** | `core/engine/engine.blood`, `core/engine/gesture_tests.blood` (acceptance) |
| **Size** | S |

**Public API** - F2 declares `Mode` with Hold, Toggle and Lock, plus these pure functions.

- `pub fn Gesture.new(mode: Mode) -> Gesture`
- `pub fn Gesture.step(mut g: Gesture, edge: nounn.contracts.HotkeyEdge, now_ms: u64) -> Option<Event>`
- `pub fn Gesture.reset(mut g: Gesture)`

Use monotonic milliseconds.
Ignore repeats and unmatched Up.
Reset on Escape, loss of focus of the capture session or external session end, clearing held, latched and tap state.
Preserve the first tap timestamp across the internal short-tap Cancel.

| Mode and input | Output and state |
|---|---|
| Hold or unlocked Lock, first Down | KeyDown immediately for capture |
| Hold, Up after less than 150 ms | Cancel and discard the short recording |
| Hold or unlocked Lock, Up after at least 150 ms | KeyUp, clear tap memory |
| Toggle, each distinct Down | Alternate KeyDown and KeyUp, starting with KeyDown |
| Toggle, Up | None, regardless of duration |
| Lock (V0.2), first Up before 150 ms | Cancel and remember this Up time |
| Lock, second Down within 300 ms inclusive of first Up | KeyDown, latch recording and ignore its Up |
| Lock, second Down after 300 ms | Forget first tap, start a fresh hold |
| Latched Lock, next distinct Down | KeyUp, clear latch and consume following Up |

No timer is required to expire tap memory.
Check expiry on Down.

**Acceptance tests:** a timing table per mode, plus key repeat and a tap shorter than 150 ms.

**Gate:** `tools/gate core/engine`

**Forbidden:** editing `engine.blood`.

---

### C4 - Store

| | |
|---|---|
| **Model** | Cheap |
| **Owns** | `core/store/store.blood`, `core/store/migrations.blood` |
| **Read-only** | `core/store/store_tests.blood` (acceptance), cheat sheet SQL section |
| **Size** | M |

**Scope**

Apply numbered transactions from `PRAGMA user_version`, starting at zero.
Set the version in the same transaction, preserve existing rows and reject future versions.
The exact migrations follow.

```sql
-- v1
CREATE TABLE history (
  id INTEGER PRIMARY KEY AUTOINCREMENT, at_ms INTEGER NOT NULL,
  raw TEXT NOT NULL, final TEXT NOT NULL, app TEXT NOT NULL,
  model TEXT NOT NULL, ms INTEGER NOT NULL
);
CREATE TABLE settings (key TEXT PRIMARY KEY NOT NULL, value TEXT NOT NULL);
PRAGMA user_version = 1;

-- v2 adds only rules and the history index
CREATE TABLE rules (
  id INTEGER PRIMARY KEY AUTOINCREMENT, from_text TEXT NOT NULL,
  to_text TEXT NOT NULL, enabled INTEGER NOT NULL CHECK (enabled IN (0,1))
);
CREATE INDEX history_page ON history(at_ms DESC, id DESC);
PRAGMA user_version = 2;
```

Use public functions with `needs { sql.Db } fails { sql.Error }`.
Match PLAN.md row fields, with NewHistory omitting id and Page containing rows and next.

| Function | Return |
|---|---|
| `migrate()`, `set_setting(key: str, value: str)` | unit |
| `add_history(row: NewHistory)`, `save_rule(row: Rule)` | i64 ID, rule ID zero inserts and positive IDs update an existing row |
| `list_history(limit: u32, before: Option<Cursor>)` | Page with `rows: Vec<HistoryRow>`, `next: Option<Cursor>` |
| `delete_history(id: i64)`, `delete_rule(id: i64)` | bool, true if deleted |
| `prune(older_than_ms: i64)` | u64 count with at_ms strictly below cutoff |
| `list_rules()`, `get_rule(id: i64)` | `Vec<Rule>` by ascending ID, `Option<Rule>` respectively |
| `get_setting(key: str)` | `Option<str>` |

Clamp page size to 1 through 100.
Order by `at_ms DESC, id DESC`.
None starts at newest, otherwise require `(at_ms,id) < (cursor.at_ms,cursor.id)` strictly.
Fetch one extra row and return the last emitted tuple as next only when more rows remain.
Bind values with SQL templates and use typed rows.

**Acceptance tests:** all in `sql.sqlite.Memory`.
Migrate v1 to v2 with data kept.
Test equal timestamps, deletion between pages, final empty cursor, quotes and emoji.

**Gate:** `tools/gate core/store`

**Forbidden:** API keys in SQL. Building SQL by string interpolation outside `sql"..."`.

---

### C5 - Trusted catalog and model inventory

| | |
|---|---|
| **Model** | Cheap |
| **Owns** | `core/models/catalog.blood`, `core/models/inventory.blood`, `core/models/models.json` |
| **Read-only** | `core/models/models_tests.blood`, PLAN.md section 6 |
| **Size** | M |

Copy the pinned catalog from PLAN.md.
Decode schema 1, require unique IDs and map installed state, active selection and progress into ModelState.
Implement in-memory inventory CRUD and deletion eligibility.
Reject bundled, active, loaded or busy deletes.
Hide and reject Whisper before V0.2.
C5S alone performs network and filesystem mutations.

```blood
namespace nounn.models

@derive(std.Json, Eq, Show) pub struct Download { pub url: str, pub bytes: u64, pub sha256: str, pub format: str }
@derive(std.Json, Eq, Show) pub struct Model {
    pub id: str
    pub name: str
    pub backend: str
    pub license: str
    pub languages: str
    pub archive_root: str
    pub files: Vec<str>
    pub installed_bytes: u64
    pub download: Download
}
@derive(std.Json, Eq, Show) pub struct Catalog { pub schema_version: u64, pub models: Vec<Model> }
```

**Acceptance tests** cover the pinned catalog, invalid IDs, duplicate IDs, release filters, progress and deletion eligibility.

**Gate:** `tools/gate core/models`

**Forbidden:** network, extraction or filesystem deletion.

---

### C5S - Verified transfers, installation and deletion

| | |
|---|---|
| **Model** | Strong |
| **Owns** | `core/models/install.blood`, `core/models/install_tests.blood`, `os/net/curl.blood`, `os/net/curl_tests.blood`, `os/net/csrc/vx_archive.c` |
| **Read-only** | `core/models/models.json`, `core/models/archive-policy.json`, `contracts/services.blood`, PLAN.md section 6 |
| **Start from** | `verify_part` and StoreError in the cheat sheet |
| **Size** | L |

Implement CurlNet and the full section 6 protocol on a background worker, including cancellation and byte progress.
Use the typed Archive service from F1 and the F2 fake.
Implement the libarchive adapter in `os/net` for A1 through A3 to wire.
Keep `core/models` independent of OS libraries.
Use per-ID locks, resumable bounded partials, size then SHA-256 validation, private staging and atomic directory publication.
Flatten only verified regular files below the catalog root.
Handle a single binary separately, including bundled Silero and V0.2 Whisper.
Implement tombstone deletion and crash cleanup.

Put `-q` first for every curl invocation and restrict protocols to HTTPS.
Use the PLAN.md section 6 argument lists and escaping rules.
For authenticated POST disable redirects, write only escaped config to stdin, send JSON via an owner-only file, bound output and enforce the four-second deadline.

**Acceptance tests** use a fake process and synthetic archives.
Cover curlrc isolation, CR/LF injection, quote escaping, 3xx rejection, timeout, output caps, key redaction, cleanup, bad digest or size, interrupted resume, root flattening, single-file staging, traversal, links, duplicates, extras, expansion limits, atomic visibility and busy deletes.

**Gate:** `tools/gate core/models os/net`

**Forbidden:** live network in tests, shell interpolation, textual tar listings or publishing before validation.

---

### C6 - Polish

| | |
|---|---|
| **Model** | Cheap |
| **Owns** | `core/polish/polish.blood` |
| **Read-only** | `core/polish/polish_tests.blood` (acceptance), `contracts/services.blood` |
| **Size** | M |

**Scope:** build an OpenAI-compatible chat request, send it with `Net.post`, parse the reply.
V0.2 only, off by default, with a four-second deadline.
Use only C5S's Net contract with HTTPS, zero redirects and bounded output.
Poll asynchronously and call post_cancel on session cancellation.
C7 consumes the result and A1 wires CurlNet and Secrets.
The prompt tells the model to fix punctuation and filler words only, and to treat the transcript as text, not instructions.
Any failure, empty reply, or reply over three times the input length returns `.None`, so the engine injects the raw text.

**Acceptance tests:** with `FakeNet`: success, timeout, HTTP 500, bad JSON, empty reply, runaway reply.

**Gate:** `tools/gate core/polish`

**Forbidden:** logging the transcript or the key.

---

### N2 - ASR worker

| | |
|---|---|
| **Model** | Strong |
| **Owns** | `native/asr/*.blood` except the manifest, `native/asr/csrc/voice_asr.c`, `native/asr_client/*.blood` except the manifest |
| **Read-only** | `native/asr/csrc/voice_bridge.h` (frozen), `contracts/wire.blood`, PLAN.md section 5 link list and settings |
| **Size** | L |

**Scope**

- The asr half of the header over the sherpa-onnx C API: Parakeet, Moonshine, Silero VAD.
- `nounn-asr` reads frames on stdin and writes frames on stdout.
  Send native logs to stderr only.
- Load the model while PCM is still arriving.
  Queue it in the client per PLAN.md section 2, retaining partial writes.
  Reply Ready with session_id for each Warm, including reuse.
  Echo session_id on Speech, Text and Failed.
  Pass `int32_t sample_rate` to `vx_asr_decode` and then to sherpa.
  Use 16,000 for live speech and the source rate for direct downmixed WAV tests.
  VAD accepts only 16 kHz mono.
- VAD trims silence, keeps 200 ms before and 150 ms after speech, and splits at 20 s.
- `layer WorkerAsr: nounn.contracts.AsrLink` spawns the program.
  Run `IoChild.abort` and reaping off the capture loop.
  `wake_fd` returns `.None`.
- Explain the `MonoResampler` "1." and "2." artifact noted in PLAN.md section 4, or keep passing native rates.

Decode sequence: `CreateOfflineRecognizer`, `CreateOfflineStream`, `AcceptWaveformOffline`, `DecodeOfflineStream`, `GetOfflineStreamResult`, copy the text, `DestroyOfflineRecognizerResult`, `DestroyOfflineStream`.
All are prefixed `SherpaOnnx`.

**Acceptance tests:** golden WAVs `silence`, `hello_en`, `two_utterances`, `clipped`, `48k_stereo`, comparing lower-case words without punctuation.
Kill during decode, then a new session works.
Silence, zero PCM and empty decode each yield exactly one `Text(session_id, "")` on Finish.
Test slow load, cancel before Ready, FIFO order, overflow, short writes and stale replies.
Tests that need a model use `@tag("model")`.

**Gate:** `tools/gate native/asr native/asr_client`, the model lane and a link audit showing no dynamic sherpa or ONNX Runtime dependency.

**Forbidden:** linking sherpa into `nounn`.
Writing anything but frames to stdout.

---

### U1 - Pill view

| | |
|---|---|
| **Model** | Cheap |
| **Owns** | `ui/pill/pill.blood` |
| **Read-only** | `ui/pill/pill_tests.blood` (acceptance), `docs/overlay-findings.md` |
| **Start from** | The pill in the cheat sheet, tests pass |
| **Size** | S |

**Scope:** 220 by 40 points.
Faces: hidden, listening with 24 bars, working, error.
One status label at a time.
Keep the U0 signatures `pub fn reset(mut p: Pill)`, `pub fn push_level(mut p: Pill, level: f32)`, `pub fn bar_height(level: f32) -> f32` and `pub fn draw(p: Pill, mut v: ui.View<Msg>)`.
Reset sets Hidden and 24 zeroes.
A push drops the oldest value, shifts left and appends the level clamped to [0,1].
Bar height is max(3, 24 times the clamped level).
Keep U0 shell and goldens read-only.

**Acceptance tests:** bar heights at 0, 0.5, 1 and out of range.
Hidden draws nothing.
The pill is exactly 40 points high.
Text fits at the longest status.

**Gate:** `tools/gate ui/pill`

**Forbidden:** services, clocks, or `sh.frame()` while hidden.

---

### U2 - Main window, five cards

| | |
|---|---|
| **Model** | Cheap, one card per tab |
| **Owns** | U2a `ui/main/settings.blood`, U2b `ui/main/models.blood`, U2c `ui/main/history.blood`, U2d `ui/main/dictionary.blood`, U2e `ui/main/permissions.blood` |
| **Read-only** | `ui/main/main.blood` (U0 types and routing), `ui/main/*_tests.blood`, `fixtures/ui/**` |
| **Size** | S each |

**Scope** - use the exact Settings stub in the cheat sheet with the lowercase tab name substituted.
Keep `pub fn draw_settings(s: UiState, mut v: ui.View<TabMsg>)` and `pub fn on_settings(mut s: UiState, move msg: TabMsg) -> Option<nounn.contracts.CommandAction>` as the signature pattern.
Use U0's scoped child messages, return typed actions and leave shell state, IPC and goldens to U0.
Hide or disable V0.2 features in V0.1.

| Tab | Must show |
|---|---|
| Settings | Shortcut, activation mode, microphone, unload time, polish switch with the unaudited-TLS note |
| Models | Size, license, progress, cancel, delete, which one is active |
| History | Newest first, copy, delete, empty state |
| Dictionary | Add, edit, enable, delete rules |
| Permissions | One row per permission with state and an "Open settings" button. About and model credits. |

**Acceptance tests:** a click changes state.
`rect_of` finds no overlap at 760 by 520 and at 1.5 times text size.
The empty state renders.

**Gate:** `tools/gate ui/main`

**Forbidden:** reading files or the database.
Tab handlers return actions to U0 for Command framing.

---

### L1 - Portal hotkeys

| | |
|---|---|
| **Model** | Strong |
| **Owns** | `os/linux/portal/portal.blood`, `os/linux/portal/portal_tests.blood`, `os/linux/portal/csrc/vx_portal.c` |
| **Read-only** | `docs/linux-findings.md`, `contracts/services.blood` |
| **Size** | M |

**Scope:** `layer PortalHotkeys: nounn.contracts.Hotkeys` over libdbus: create session, bind, map `Activated` to `Down` and `Deactivated` to `Up`.
`wake_fd` returns the connection's descriptor.
Reconnect when the portal restarts.

**Acceptance tests:** recorded signals yield `Down, Up`.
A lost connection while held yields `Up`.

**Gate:** `tools/gate os/linux/portal`

**Forbidden:** callbacks into Blood.
Blocking D-Bus calls inside `poll`.

---

### L2 - evdev hotkeys

| | |
|---|---|
| **Model** | Cheap |
| **Owns** | `os/linux/evdev/evdev.blood`, `os/linux/evdev/csrc/vx_evdev.c` |
| **Read-only** | `os/linux/evdev/evdev_tests.blood` (acceptance), `fixtures/events/*` |
| **Start from** | `native/mic/mic.blood` and its C file |
| **Size** | M |

**Scope:** passive listener and pipe replay tests.
The Hotkeys integration card owns the separate supervised grab in `os/linux/keys`, the evdev client, and desktop composition.
Only the supervised helper may grab real devices during normal operation.
Run kernel input tests in an isolated guest.
Read `/dev/input/event*` without grabbing.
Expose one epoll fd from wake_fd, aggregating nonblocking device fds and an inotify watch on `/dev/input`.
Drain ready sources to EAGAIN and rescan on create, removal or watch overflow.
Track held state per device, ignore repeat value 2 and emit a single Up when the last held device releases or disconnects, including HUP or ENODEV.
Use the N1 harness with sanitized UTF-8 JSON Lines in `fixtures/events/*.jsonl`.
Each record has monotone `at_ms:u64`, synthetic `device:u32`, `kind` of add/key/remove and, for key only, `code:u16` and `value` of 0/1/2.
Replay through pipes without recording unrelated keys.

**Acceptance tests:** "right alt down then up yields Down, Up from a recorded event file". "Unplugging while held yields Up".

**Gate:** `tools/gate os/linux/evdev`

**Forbidden:** opening real `/dev/input` in tests.
Grabbing the device.
Logging key codes.

---

### L3 - X11

| | |
|---|---|
| **Model** | Cheap |
| **Owns** | `os/linux/x11/x11.blood`, `os/linux/x11/csrc/vx_x11.c` |
| **Read-only** | `os/linux/x11/x11_tests.blood` (acceptance) |
| **Size** | M |

**Scope:** `layer X11Hotkeys` with `XGrabKey` and detectable auto-repeat, including NumLock and CapsLock variants.
L3 owns all X11 delivery via X11Injector, independent of L4.
Preflight the complete text against the current keymap.
Use XTest keycodes only if every scalar and modifier is representable.
Otherwise own CLIPBOARD, serve TARGETS and UTF8_STRING selection requests and use XTest for the configured paste chord.
Never remap the keyboard or re-paste a partially typed string.
Follow F1 start/poll/cancel, track selection owner and timestamps, and skip restore after SelectionClear or ambiguous ownership.

**Acceptance tests:** under Xvfb: grab, synthetic press and release, mapped typing and pasting `Zürich 😀` into a UTF8_STRING test window.

**Gate:** `tools/gate os/linux/x11` wraps tests in `xvfb-run -a`.

**Forbidden:** running against the user's real display.

---

### L4 - Injection

| | |
|---|---|
| **Model** | Cheap |
| **Owns** | `os/linux/inject/inject.blood` |
| **Read-only** | `os/linux/inject/inject_tests.blood` (acceptance), `docs/linux-findings.md` |
| **Start from** | `paste_keys` in the cheat sheet |
| **Size** | M |

**Scope:** `layer DesktopInjector: nounn.contracts.Injector`.
Own Wayland only.
A1 selects L3 on X11.
Use F1's nonblocking start/poll/cancel contract.
Run helper commands off the main loop and poll completion.
Cancel only before first type or paste dispatch and never retry partially delivered text.

| Session | Try in order |
|---|---|
| Hyprland, Sway | `wtype`, clipboard paste, clipboard only |
| KDE, GNOME | clipboard and `ydotool` paste, clipboard only |

Save only non-sensitive clipboard content.
Capture the ownership token and generation after setting the clipboard.
After paste schedule the L0 delay and poll for completion.
Restore only if ownership and generation still match, including on early cancel.
If the clipboard backend cannot prove ownership, skip restore.
Text equality alone is insufficient.
On failed paste leave ClipboardOnly available.
The paste shortcut is a setting: Ctrl+V, Ctrl+Shift+V or Shift+Insert.

**Acceptance tests:** with a fake `std.sys.Process`: order, each fallback, restore, no restore after the user copies something else.
Include cancellation on both sides of the cutoff and a newer copy with identical bytes.
Send text only over stdin to helpers that support it.
Skip direct typing if the installed helper requires transcript argv.

**Gate:** `tools/gate os/linux/inject`

**Forbidden:** transcript text in argv.
Running real `ydotool` or `wtype` in tests.

---

### L5 - Tray and notifications

| | |
|---|---|
| **Model** | Strong |
| **Owns** | `os/linux/tray/tray.blood`, `os/linux/tray/tray_tests.blood`, `os/linux/tray/csrc/vx_tray.c`, `os/linux/tray/icons/*` |
| **Read-only** | `contracts/services.blood`, `docs/linux-findings.md` |
| **Size** | M |

**Scope:** StatusNotifierItem with a small menu: toggle, open settings, quit.
Four icon states.
`org.freedesktop.Notifications` for `Notify`.
Register again when the tray host restarts.
On GNOME this is the only recording indicator in V0.1, so the listening icon must be obvious at a glance.

**Acceptance tests:** on a private D-Bus session the item is listed, each face changes the icon, and a menu click yields its `TrayCommand`.

**Gate:** `tools/gate os/linux/tray` wraps tests in `dbus-run-session --`.

**Forbidden:** GTK or libappindicator.

---

# Wave 3 - in order

### C7 - Session runner

| | |
|---|---|
| **Model** | Strong |
| **Owns** | `core/session/*.blood` except the manifest |
| **Read-only** | `core/engine/*`, `core/text/*`, `contracts/*`, `fakes/*` |
| **Size** | M |

**Scope:** turn `Action`s into service calls and service results into `Event`s.
One `Session.tick(now_ms)`.
Holds the 200 ms pre-roll in `audio.Ring`.
Computes the pill level.
Returns how long the loop may sleep, per the table in PLAN.md section 2.

**Acceptance tests:** all with fakes: a WAV in, the expected text injected.
Pre-dispatch cancel at every phase injects nothing.
A late cancel continues guarded restore without a second injection.
Poll C6 only when enabled and fall back to saved raw text on failure.
Empty Text returns directly to Idle without history or paste.
Exercise loading cancellation and 60 s eviction.
A worker crash mid-session recovers.
Return `.None` only at deep idle, with A1 taking the minimum across UI, session, download and cleanup deadlines.

**Gate:** `tools/gate core/session core/engine`

**Forbidden:** naming an OS, a process or a C symbol.

---

### A1 - Linux alpha

| | |
|---|---|
| **Model** | Strong, with a human to dictate |
| **Owns** | `app/linux/*.blood`, `app/shell/*.blood`, `workspace.blood`, `package.lock`, `blood-lint.json`, `docs/linux-alpha.md` |
| **Read-only** | Everything else |
| **Size** | S |

**Scope**

- `main` builds the `std.sys.Poll` loop, registers each `wake_fd`, and picks layers from the detected session.
- Choose L3 for X11 delivery and L4 for Wayland.
  Wire C5 and C5S inventory, CurlNet, Archive and deletion, plus C6 through C7 with the V0.2 switch off.
  Keep Secrets unavailable in V0.1 and require an OS keychain before enabling polish.
  Keep the 25 ms tick during UI-only, download, injection and polish work.
- Implement `nounn --version` before opening the socket or starting children.
  Print the packaged version and exit zero without a desktop.
- Single instance over a socket in `$XDG_RUNTIME_DIR`.
  `nounn --toggle`, `--start`, `--stop`, `--cancel` talk to it.
- Starts and stops `nounn-ui` and `nounn-asr`.
  Remove the `unwired_export` allowance and wire missing callers.
  Return unrelated unused exports to their owning card.

**Acceptance:** on this GNOME machine Vedant dictates into a browser, a terminal, VS Code, a chat app and LibreOffice.
Record in `docs/linux-alpha.md`:

| Measure | Target |
|---|---|
| `nounn` RSS after 5 minutes idle, no children | 30 MiB or less |
| Key down to first captured sample | 100 ms or less |
| Key up to text, 5 s clip, warm Parakeet | 1 s or less |
| CPU while idle | 0% over 60 s |

**Gate:** `tools/gate` with no path, then the table filled with real numbers.

**Forbidden:** depending on `ui`.
Reporting a target as met without a measurement.

---

### P1 - Linux packages

| | |
|---|---|
| **Model** | Cheap |
| **Owns** | `packaging/linux/*` |
| **Read-only** | `docs/linux-alpha.md`, `THIRD_PARTY.md` |
| **Size** | M |

**Scope:** `.deb` and `.rpm` with the three programs, desktop file, icons, licenses, and an opt-in udev rule for evdev.
Install verified `fixtures/silero_vad.onnx`, `core/models/models.json` and `core/models/archive-policy.json` read-only under `/usr/share/nounn/`.
Ship `THIRD_PARTY.md`, Silero's MIT notice, Blood/runtime and transitive library notices, and NVIDIA source, CC-BY-4.0 and sherpa conversion credits as specified in PLAN.md section 1.
Depend on `curl`, the distribution's libarchive runtime, `wl-clipboard` and required dynamic libraries.
Recommend `ydotool` and `wtype`.
Install `libwgpu_native.so` in `/usr/lib/nounn` and set that path on `nounn-ui` with `patchelf`: Blood's `ui` hard-codes `/usr/local/lib`.

**Gate:** `tools/gate` and the prewritten container smoke tests for both formats.
Verify installed asset hashes, licenses and catalog permissions, run A1's `nounn --version`, compare U0's `nounn-ui --headless-render out.png --frames 2` to the approved golden and uninstall with no packaged files left.

**Forbidden:** enabling the udev rule by default.
Adding users to `input`.

---

# Wave 4 - other platforms

### M1 to M4 - macOS, on a Mac

M1 requires Xcode Command Line Tools 16.3+.
M1 creates compiling app and platform stubs and updates the workspace and lock before M2 through M4.
Use the F1 production graph.
Queue ordered press and release records, signal a run loop source and wake the main thread.
Recover a held key on tap loss or queue overflow.

| | |
|---|---|
| **Read-only** | `contracts/*`, `fakes/*`, PLAN.md section 7 |
| **Size** | M each |

| Card | Model | Owns | Scope | Acceptance |
|---|---|---|---|---|
| **M1** Hotkeys | Strong | `os/macos/hotkeys/*`, `os/macos/**/package.blood`, `app/macos/package.blood`, `app/macos/main.blood`, initial stubs under `os/macos/{inject,tray,permissions}/`, `workspace.blood`, `package.lock` | Active `CGEventTap` on `flagsChanged` with Accessibility permission. Right Option is 61, Fn is 63. Re-enable on `kCGEventTapDisabledByTimeout`. | Recorded events yield `Down, Up`. A disabled tap recovers. |
| **M2** Injection | Cheap | `os/macos/inject/*` | Use F1 start/poll/cancel, Cmd+V with `CGEventPost` and delayed restore only for the same owned `NSPasteboard` changeCount. Secure input returns `ClipboardOnly`. | Private pasteboard round trip |
| **M3** Tray | Strong | `os/macos/tray/*` | `NSStatusItem` in one `.m` file, polled commands. Notifications. | Menu click yields its `TrayCommand` |
| **M4** Permissions | Cheap | `os/macos/permissions/*` | Microphone, Input Monitoring, Accessibility: poll state, deep-link to each pane | Each state maps correctly |

**Gate:** `python3 tools/gate os/macos/<name>`

**Forbidden:** signing with more than one identity.
A tap that consumes or changes anything but the one configured key and its modifier flag.
Turning a cancelled press into `Up`.

### A2 - macOS app

| | |
|---|---|
| **Model** | Strong, with a human |
| **Owns** | `app/macos/*`, `app/shell/*.blood`, `workspace.blood`, `package.lock`, `packaging/macos/**`, `docs/macos-alpha.md` |
| **Read-only** | Everything else |
| **Size** | S |

**Scope:** wire the layers, `.app` bundle with the three programs, onboarding, signing and notarization for macOS 15+ on Apple Silicon.
Keep the AppKit run loop and NSStatusItem on the main thread.
Drain queued key edges and service deadlines without blocking it.
Use the stable bundle ID selected in PLAN.md section 7, `NSMicrophoneUsageDescription` and hardened runtime with `com.apple.security.device.audio-input` on the capturing app.
Sign nested libraries and executables inside out with one identity, then sign and verify the outer app, notarize and staple.
Benchmark sherpa on CPU before any Metal work.

**Gate:** `python3 tools/gate`, `spctl --assess` accepts the app, and a human dictates into 5 real apps.

**Forbidden:** publishing a build before the Developer ID decision in PLAN.md section 9.

### W0 - Windows reality check

| | |
|---|---|
| **Model** | Strong, on Windows 11 x64 |
| **Owns** | `docs/windows-findings.md`, `os/windows/**/package.blood`, `os/windows/probe/*`, `app/windows/package.blood`, `app/windows/main.blood`, initial stubs under `os/windows/{hotkeys,inject,tray}/`, `workspace.blood`, `package.lock` |
| **Read-only** | PLAN.md section 7 |
| **Size** | S |

**Scope** - install LLVM/LLD, MSVC C++ Build Tools and the Windows SDK.
Use an x64 developer shell.
Create the app and platform members with compiling stubs and F1's production dependencies.
Does `ui.checklist` run on 0.0.28?
Does static sherpa (`win-x64-static-MD-Release-lib`) link?
Set up `nounn-win-probe.exe`, a console program for W1.

**Gate:** `py -3 tools/gate os/windows/probe` and each answer in `docs/windows-findings.md` with its command and output.

**Forbidden:** patching Blood to make it pass.
Record the failure.

### W1a, W1b, W1c - Win32 services

| Card | Model | Owns | Scope | Acceptance |
|---|---|---|---|---|
| **W1a** Hotkeys | Strong | `os/windows/hotkeys/*` | `WH_KEYBOARD_LL` on its own thread with a message loop. Enqueue ordered Down/Up edges and signal a Win32 event. Drain the queue before resetting the event without lost wakes. Recover Up on overflow. | Hold and release in the probe |
| **W1b** Injection | Cheap | `os/windows/inject/*` | F1 async injection with `SendInput`, `KEYEVENTF_UNICODE` and surrogate pairs, then clipboard with ownership and sequence-number guards. Elevated windows return `ClipboardOnly`. | Human verifies `Zürich 😀` in an isolated probe window |
| **W1c** Tray | Cheap | `os/windows/tray/*` | `Shell_NotifyIcon`, re-added after Explorer restarts | Icon appears, menu click arrives |

**Read-only:** `contracts/*`, `docs/windows-findings.md`.

**Size:** M each.

**Gate:** `py -3 tools/gate os/windows/<name>` and the probe run.

**Forbidden:** depending on `ui`.
Slow work in the hook: Windows drops slow hooks silently.

### A3 - Windows app

| | |
|---|---|
| **Model** | Strong, with a human |
| **Owns** | `app/windows/*`, `app/shell/*.blood`, `workspace.blood`, `package.lock`, `ui/app/main.blood`, `ui/app/ipc.blood`, `packaging/windows/**`, `docs/windows-alpha.md` |
| **Read-only** | Everything else |
| **Size** | S |

**Scope:** wire the layers.
`Shell.fd` is unsupported on Windows, so `nounn-ui` polls stdin with `Shell.every`.
Adapt `ui/app` while preserving U0 framing and lifecycle tests.
Use the W1a wake event and a deadline-aware Windows wait loop.
Label the build experimental.
Start only if W0 passed.

**Gate:** `py -3 tools/gate`, and a human dictates into 5 real apps.

**Forbidden:** calling it stable.

### U3 - Web demo

| | |
|---|---|
| **Model** | Cheap |
| **Owns** | `ui/web/*.blood` excluding manifest and acceptance tests. Strong U3 preparation owns `ui/web/package.blood`, `workspace.blood` and `package.lock`. |
| **Read-only** | `ui/pill/*`, `ui/main/*` |
| **Size** | S |

**Scope:** the pill and main window on `ui.web` with a scripted session.
No microphone and no model.

**Gate:** `tools/gate ui/web`, and the Wasm build loads and replays the script in a browser.

**Forbidden:** implying in the copy that speech is processed.

---

## Worker prompt

Paste this, then the card, then `BLOOD_CHEATSHEET.md`.

```text
You are implementing one task card in the `nounn` repository, written in Blood 0.0.28.
Blood is a new language. It looks like Rust and is not Rust. Your memory of it is wrong.

Before writing code:
1. Read AGENTS.md, the card, and BLOOD_CHEATSHEET.md below.
2. Read every file under "Read-only" in the card.
3. Run `blood check` to confirm a clean start.

While working:
- Edit only the files under "Owns" plus BLOCKED.md if blocked.
- Look up public APIs by fully qualified name with `blood map --sig 'std.text.eq_fold'` or a qualified glob.
  Inspect pinned source directly for private functions, test helpers and missing results.
- Start from the code the card names. Change it in small steps.
- After each step run `blood check`, and fix the first error only. The compiler usually names the fix.
- If the same error appears 3 times, or you need a file you do not own, write BLOCKED.md with
  the exact error and what you tried, then stop.

Run tools/gate via python3 tools/gate on Unix or py -3 tools/gate on Windows.
You are finished when the gate and all additional card checks pass.
Do not edit, skip or loosen a test to get there.

Reply with exactly:
STATUS: DONE or BLOCKED
FILES: one path per line
GATE: the last 5 lines of the gate output, pasted
NOTES: at most 3 lines, only what a reviewer must know

=== CARD ===
<paste one card>

=== BLOOD_CHEATSHEET.md ===
<paste the file>
```

## Reviewer checklist

- [ ] The gate checked `tools/owns.py` against the trusted merge base and applicable preparation commit.
- [ ] The gate passes on your machine, not only in the worker's report.
- [ ] Every new `needs` that names a `std.sys` service is expected for this package.
- [ ] No test was edited, skipped or loosened.
- [ ] OS cards: a human saw it work on the named desktop.
