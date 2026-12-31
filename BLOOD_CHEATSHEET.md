# Blood 0.0.28 cheat sheet

For anyone, human or model, writing Blood for `nounn`.
Every Blood block marked **ran** passed `blood test`; **checked** passed `blood check`.
Both used the 0.0.28 release.

See [PLAN.md](PLAN.md) for the design and [TASK_CARDS.md](TASK_CARDS.md) for the work.

**Two rules before anything else**

1. Blood is not Rust.
   If a line feels like Rust, check the [table](#rust-to-blood).
2. Look up public APIs by fully qualified name, for example `blood map --sig 'std.text.eq_fold'`.
   Check package membership and inspect the pinned source directly for private definitions, test helpers and missing results.

---

## Commands

| Command | Use |
|---|---|
| `blood guide language` | Offline docs. Also `std`, `ownership`, `effects`, `ffi`, `testing`, `ui`, `concurrency`, `packages`, `traps`. |
| `blood check` | Types and ownership, whole workspace, about a second |
| `blood test core/engine` | Tests for one path |
| `blood test --skip-tag model` | Exclude tests with `@tag("model")`. Use `blood test --tag model` in the model lane. |
| `blood test -k "frame"` | Tests whose name contains the text |
| `blood test --engine vm` | Pure tests without Clang. Tests using `Mutex`, C or real services need native. |
| `blood test --asan native/mic` | Address sanitizer, for packages with C |
| `blood lint` | Warnings exit 1. Advice exits 0. |
| `blood run nounn.app.linux.main` | Build and run an entry point |
| `blood build nounn.app.linux.main -o nounn` | Build. `--dev` is faster to compile. Never use `-o app`, because `app/` is a folder here. |
| `blood map --sig 'audio.Ring*'` | Signatures by name or glob |
| `blood show --docs ui.Window.open` | Docs for one symbol. `--callers` lists uses. |
| `blood pkg lock` then `blood pkg fetch` | Manifest owners only, after changing dependencies. Commit `package.lock`. |

`blood guide`, `blood toolchain`, `blood new`, `blood pkg search` and `blood run file.blood` for a single script work in any folder.
The other commands above need a `workspace.blood` or `package.blood` in the current folder or above it.
Without one they fail with `no Blood workspace or package found` or `manifest missing`.

`blood run nounn.app.linux.main` from a source checkout needs `NOUNN_DATA_DIR`.
Set it to the absolute path of a folder that holds the catalog (`models.json` and `archive-policy.json`) and the speech detector (`silero_vad.onnx`).
Nounn ignores a relative path and never searches the working directory or the source tree.

---

## Rust to Blood

Every "wrong" entry was compiled here and refused.

| Wrong | Right | Compiler says |
|---|---|---|
| `use std.sys` | Full path at the use: `std.sys.Fs.read(p)` | `Blood has no use` |
| `let mut x = 0` | `let x: u64 = 0` (always mutable) | `old_syntax` |
| `let x = 5` with no other hint | `let x: u64 = 5` or `5u64` | `untyped_literal` |
| `Vec::new()` | `Vec.new()` or `[]` with a type | `a path uses dots` |
| `vec![1, 2]` | `[1, 2]` | `Blood has no macros` |
| `x as u64` | `x.to_u64()` | `no as cast operator` |
| `String.new()`, `String` | `""`, `str` (owned and growable) | `unbound_name: String` |
| `"a".to_string()` | `"a"`, or `s.clone()` | `dot_call` |
| `a + "b"` | `"${a}b"`, or `s.push("b")` | `invalid_operator` |
| `Some(1)`, `Ok(x)` | `.Some(1)`, `.Ok(x)` | `unbound_name` |
| `v.len` | `v.len()` | `unknown_field` |
| `o.unwrap()` | `let .Some(x) = o else { return }`, or `o ?? 0` | `dot_call` |
| `v: &mut Vec<u64>` | `mut v: Vec<u64>` | `no &mut` |
| `g(v)` when `g` takes `mut v` | `g(mut v)`. Method receivers are automatic. | `convention_mismatch` |
| `impl P { fn get(self) }` | `fn P.get(p: P) -> u64 { p.n }` | `impl is only for traits` |
| `-> Result<T, E>` | `-> T needs { S } fails { E }` | (allowed, but not our style) |
| `return Err(e)` | `fail .Variant` | |
| `catch { .Denied => v }` | `catch { nounn.contracts.HostError.PermissionDenied => v, _ => ? }` | `unsupported_pattern` |
| `async fn`, `.await` | `scope { let t = fork { work() } }` | `unsupported item` |
| `/* note */` | `// note` | `no block comments` |
| Dropping a handle | `defer Type.close(move h)` | `linear_not_consumed` |

Semicolons are accepted, but leave them out.

---

## Files and manifests

A file starts with `namespace`, has no imports, and belongs to the nearest `package.blood` above it.
Tests live in `name_tests.blood` beside `name.blood`.
A workspace member with no `.blood` source besides its manifest is an error, so a new package needs at least one file with a `namespace` line.

**`workspace.blood`** - checked

```blood
Workspace {
    toolchain: "0.0.28"
    members: ["contracts", "fakes", "core/engine", "native/mic"]
    grants: [
        Grant { via: ["sql.sqlite", "bsqlite"], source: .Blood, caps: [.Clock, .Fs, .Random, .Stdio] }
    ]
}
```

**`package.blood`, pure package** - checked

```blood
Package {
    name: "nounn.engine"
    caps: []
    deps: [Dep { name: "nounn.contracts" }]
    test_deps: [Dep { name: "nounn.fakes" }]
}
```

**`package.blood`, package with C** - checked

```blood
Package {
    name: "nounn.mic"
    caps: []
    deps: [Dep { name: "nounn.contracts" }]
    ffi: Ffi {
        symbols: ["vx_*"]
        common: Link {
            c_sources: ["csrc/voice_mic.c"]
            include_dirs: ["csrc"]
            c_flags: ["-std=c11", "-Wall", "-Wextra", "-Werror"]
        }
    }
}
```

**Dependencies on Blood's own packages** - ran

```blood
deps: [
    Dep { name: "audio", source: .Blood, caps: [.Fs] }
    Dep { name: "http", source: .Blood, caps: [.Clock, .Fs, .Net, .Process, .Random, .Scheduler] }
    Dep { name: "sql", source: .Blood, caps: [.Clock] }
    Dep { name: "sql.sqlite", source: .Blood, caps: [.Clock, .Fs, .Random, .Stdio] }
    Dep { name: "ui", source: .Blood, allow_ffi: true, allow_callbacks: ["blood_ui_live_relayout_cb"] }
    Dep { name: "ui.app", source: .Blood, allow_ffi: true }
]
grants: [
    Grant { via: ["http", "schedule"], source: .Blood, caps: [.Clock] }
    Grant { via: ["http", "tls"], source: .Blood, caps: [.Fs] }
    Grant { via: ["http", "tls.io"], source: .Blood, caps: [.Fs, .Net] }
    Grant { via: ["sql.sqlite", "bsqlite"], source: .Blood, caps: [.Clock, .Fs, .Random, .Stdio] }
]
```

In a workspace, `grants` and `toolchain` go in `workspace.blood` only.
`caps` choices: `.Fs .Net .Process .Env .Stdio .Tty .Clock .Random .Db .Scheduler`.

---

## Services, layers, failures

`needs` names what a function uses.
`provide` wires it, only in `main` and tests.
Order is fixed: `-> Return needs { ... } fails { ... }`.

**Reading a file with a fallback, tested in memory** - ran

```blood
fn page_size() -> u64 needs { std.sys.Fs } {
    let text = std.sys.Fs.read_text("page_size.txt") ?? ""
    std.num.parse_u64(text.trim()) ?? 25
}

test "read the page size from a file" {
    provide { std.sys.MemFs } {
        std.sys.write_text("page_size.txt", "50\n")?
        assert page_size() == 50
    }
}
```

**A service, and a fake that can be told to fail** - ran.
Copy this shape for every fake.

```blood
/// Records injected text. Steer it through `InjectorCtl`.
namespace nounn.fakes

priv struct InjectorState {
    pending: Option<str>
    session_id: u64
    sent: Vec<str>
    next_error: Option<nounn.contracts.HostError>
}

pub service InjectorCtl {
    fn sent() -> Vec<str>
    fn fail_next(err: nounn.contracts.HostError)
}

pub layer FakeInjector: nounn.contracts.Injector, InjectorCtl {
    let state: Shared<Mutex<InjectorState>> = Shared.new_mutex(InjectorState { pending: .None, session_id: 0, sent: [], next_error: .None })

    fn start(session_id: u64, text: str) fails { nounn.contracts.HostError } {
        state.with_mutex { mut st =>
            if st.pending is .Some(_) { fail nounn.contracts.HostError.Failed { code: -5 } }
            if st.next_error.take() is .Some(err) { fail err }
            st.session_id = session_id
            st.pending = .Some(text.clone())
        }
    }
    fn poll() -> Option<nounn.contracts.Delivery> fails { nounn.contracts.HostError } {
        state.with_mutex { mut st =>
            if st.pending.take() is .Some(text) {
                st.sent.push(text)
                Option.Some(nounn.contracts.Delivery.Typed)
            } else { Option.None }
        }
    }
    fn cancel(session_id: u64) -> bool {
        state.with_mutex { mut st =>
            st.session_id == session_id && st.pending.take() is .Some(_)
        }
    }

    fn sent() -> Vec<str> { state.with_mutex { mut st => st.sent.clone() } }
    fn fail_next(err: nounn.contracts.HostError) { state.with_mutex { mut st => st.next_error = .Some(err) } }
}
```

```blood
test "injection commits on poll and supports cancellation before dispatch" {
    provide { nounn.fakes.FakeInjector } {
        nounn.fakes.InjectorCtl.fail_next(.PermissionDenied)
        assert try { nounn.contracts.Injector.start(1, "lost")?; false } catch {
            nounn.contracts.HostError.PermissionDenied => true, _ => ?
        }
        nounn.contracts.Injector.start(2, "cancelled")?
        assert !nounn.contracts.Injector.cancel(1)
        assert nounn.contracts.Injector.cancel(2)
        assert nounn.contracts.Injector.poll()? is .None
        nounn.contracts.Injector.start(3, "kept")?
        assert nounn.contracts.Injector.poll()? is .Some(.Typed)
        assert !nounn.contracts.Injector.cancel(3)
        assert nounn.fakes.InjectorCtl.sent() == ["kept"]
    }
}
```

The fake commits on the first poll.
A real injector starts one operation and polls without waiting for child exit or clipboard restore.
Cancel succeeds only before the first irreversible key or paste dispatch.
After the asynchronous delay restore a saved, non-sensitive clipboard only if ownership and generation still match.
Keep newer copies even if their text is identical.

| Syntax | Meaning |
|---|---|
| `f()?` | Pass the failure up |
| `f() ?? x` | Use `x` on failure or `.None` |
| `fail .BadHash` | Raise. The type comes from the `fails` row. |
| `if o is .Some(x) { }` | Match one case |
| `let .Some(x) = o else { return }` | Match or leave |
| `match move ev { ... }` | Match and take ownership |
| `defer f()` | Run on every exit. `errdefer` runs only on failure. |

**Never write `_ =>` on `Phase`, `Event` or `Action`.** Name every variant, so a new one becomes a compile error.
`tools/boundaries.py` rejects it in `core/engine`.
`_ => ?` in a `catch` is fine.

---

## Ownership in five lines

| You write | It means |
|---|---|
| `x: T` | Borrow, read only |
| `mut x: T`, call with `f(mut x)` | Borrow, may change |
| `move x: T`, call with `f(move x)` | Take it |
| `@derive(Copy)` | Copied freely |
| `linear struct` | Must be consumed exactly once, or it does not compile |

`v[i]` borrows and traps when out of range.
`v.get(i)?` clones and can fail.

---

## C FFI

| Blood parameter | C parameters |
|---|---|
| `x: [T]` | `const T *x, size_t n` |
| `mut x: [T]` | `T *x, size_t n` |
| `@ptr x: [T]` | `const T *x` only |
| `mut x: u64` | `uint64_t *x` |
| `x: u64`, `x: i32`, `x: f32` | By value |
| `x: std.ffi.CStr`, pass `c"text"` | `const char *`, NUL-terminated |

A `str` can be passed where `[u8]` is expected.
A dynamic `CStr` needs `provide { std.mem.Arena }`.
`nounn` avoids it by passing pointer plus length.

**Extern service plus a linear handle** - ran, also under ASan

```blood
extern service VxMic {
    fn abi_version() -> u32 = "vx_abi_version"
    fn devices(mut out: [u8]) -> i64 = "vx_mic_devices"
    fn open(device: [u8], mut out: u64) -> i32 = "vx_mic_open"
    fn read(mic: u64, mut out: [f32]) -> i64 = "vx_mic_read"
    fn dropped(mic: u64) -> u64 = "vx_mic_dropped"
    fn close(mic: u64) = "vx_mic_close"
    fn test_push(mic: u64, pcm: [f32]) -> u64 = "vx_test_push"
}

/// Owned native microphone. `linear`: forgetting to close it is a compile error.
pub linear struct NativeMic { priv handle: u64 }

pub fn NativeMic.open(device: str) -> NativeMic needs { VxMic } fails { nounn.contracts.HostError } {
    let handle: u64 = 0
    let rc = VxMic.open(device, mut handle)
    if rc != 0 { fail host_error(rc) }
    NativeMic { handle }
}

pub fn NativeMic.read(m: NativeMic, mut out: [f32]) -> u64 needs { VxMic } fails { nounn.contracts.HostError } {
    let n = VxMic.read(m.handle, mut out)
    if n < 0 { fail host_error(n.to_i32()) }
    n.to_u64()
}

pub fn NativeMic.close(move m: NativeMic) needs { VxMic } {
    let NativeMic { handle } = move m
    VxMic.close(handle)
}
```

```blood
test "samples come back in order and overflow is counted" {
    provide { VxMic } {
        let m = NativeMic.open("test")?
        defer NativeMic.close(move m)
        let pcm: Vec<f32> = [0.1, 0.2, 0.3]
        assert VxMic.test_push(m.handle, pcm) == 3
        let out: Vec<f32> = Vec.filled(8, 0.0)
        assert m.read(mut out)? == 3
        assert out[2] == 0.3
        assert m.read(mut out)? == 0
        let big: Vec<f32> = Vec.filled(140_000, 0.0)
        assert VxMic.test_push(m.handle, big) == 131_072
        assert VxMic.dropped(m.handle) == 8_928
    }
}
```

**Raw pointers** need `provide { std.Unsafe }` and are banned in `nounn` outside a Strong card.
The one-line form, which Report 1 ran:
`std.ffi.Ptr.from_raw<u8>(Bridge.addr()).read()`.

**Manifest link rules**

| Want | Write |
|---|---|
| System headers | `c_flags: ["-I/usr/include/dbus-1.0", "-I/usr/lib/x86_64-linux-gnu/dbus-1.0/include"]` |
| System library | `libs: ["dbus-1"]` |
| Vendored static library | `lib_dirs: ["lib"], libs: ["name"]`, with `lib/` inside the package |
| Per-OS settings | `common:`, `linux:`, `macos:`, `windows:` |
| `strdup`, POSIX names | `-std=gnu11`, not `-std=c11` |

`-isystem`, `pkg_config` and paths such as `../csrc` are all refused.

---

## UI

Only packages named `nounn.ui.*` may depend on `ui`.
The gate enforces it.
Keys are stable strings.
`draw` is pure.
A `StyleId` lasts one frame.

**The pill view** - checked

U0 freezes these functions for U1.
Map wire Face values to the view's local Face.
Call reset for a new session or Hidden and push one level per Listening frame.

```blood
/// The floating pill. A pure function of `Pill`: no services, no clock.
namespace nounn.ui.pill

@derive(Copy, Eq, Show) pub enum Face { Hidden, Listening, Working, Error }

pub struct Pill {
    pub face: Face = .Hidden
    pub levels: Vec<f32> = []
}

@derive(Copy, Eq) pub enum Msg { Cancel }

pub const BAR_MAX: f32 = 24.0

pub fn reset(mut p: Pill) {
    p.face = .Hidden
    p.levels = Vec.filled(24, 0.0)
}

pub fn push_level(mut p: Pill, level: f32) {
    if p.levels.len() != 24 { p.levels = Vec.filled(24, 0.0) }
    for i in 0..23 { p.levels[i] = p.levels[i + 1] }
    p.levels[23] = std.f32.clamp(level, 0.0, 1.0)
}

pub fn bar_height(level: f32) -> f32 {
    std.f32.max(3.0, std.f32.clamp(level, 0.0, 1.0) * BAR_MAX)
}

pub fn draw(p: Pill, mut v: ui.View<Msg>) {
    let t = ui.Theme.dark()
    let shell = v.style(ui.Style { bg: .Some(t.bg), radius: 20.0, pad: ui.Insets.xy(16.0, 8.0) })
    let bar = v.style(ui.Style { bg: .Some(t.text), radius: 2.0 })
    if p.face is .Hidden { return }
    v.row("pill", ui.Box { h: .Fixed(40.0), gap: 3.0, align: .Center, style: shell }) { mut v =>
        match p.face {
            .Listening => for i in 0..p.levels.len() {
                v.row_ix(i, ui.Box { w: .Fixed(4.0), h: .Fixed(bar_height(p.levels[i])), style: bar }) { mut _v => }
            }
            .Working => v.text("status", "Transcribing", ui.StyleId.none())
            .Error => v.text("status", "Could not transcribe", ui.StyleId.none())
            .Hidden => {}
        }
    }
}
```

**Testing a view with no window** - ran.
After a state change outside `on`, call `w.invalidate()`, or the old frame stays.

```blood
test "bars follow the level and hidden draws nothing" {
    let w = ui.Scene.open<Msg>(64, 220.0, 40.0)
    w.prefer(.Instant)
    let sh = ui.Window.headless(.Dark)
    let live = Pill {}
    reset(mut live)
    live.face = .Listening
    push_level(mut live, 2.0)
    push_level(mut live, 0.5)
    assert live.levels.len() == 24
    assert live.levels[22] == 1.0 && live.levels[23] == 0.5
    let _ = w.step_with(live, mut sh, ui.OutlineText {}, draw)
    let root = ui.key("pill")
    let .Some(r) = w.rect_of(root) else { assert false; return }
    assert r.h == 40.0
    w.invalidate()
    let _ = w.step_with(Pill {}, mut sh, ui.OutlineText {}, draw)
    assert w.rect_of(root) is .None
}
```

**Scoped child messages** - checked

U0 owns this pattern in `ui/main/main.blood`.
F1 supplies `nounn.contracts.Snapshot`, `Tab` and `CommandAction`.
The first two blocks are the shared contract and one compiling U2 stub.
Repeat the Settings pattern for Models, History, Dictionary and Permissions.
The shell dispatches messages to the paired handler and assigns command IDs to returned actions.

```blood
namespace nounn.ui.main

pub struct UiState {
    pub snapshot: nounn.contracts.Snapshot
    pub tab: nounn.contracts.Tab
    pub drafts: Vec<str> = []
    pub error: str = ""
}

pub enum TabMsg {
    Edit { field: u64, text: str }
    Submit { action: nounn.contracts.CommandAction }
}

pub enum UiMsg {
    Select { tab: nounn.contracts.Tab }
    Settings { msg: TabMsg }
    Models { msg: TabMsg }
    History { msg: TabMsg }
    Dictionary { msg: TabMsg }
    Permissions { msg: TabMsg }
}

pub fn draw_settings_scope(s: UiState, mut v: ui.View<UiMsg>) {
    v.scope("settings", |move m: TabMsg| -> UiMsg { .Settings { msg: move m } }, |mut child| {
        draw_settings(s, mut child)
    })
}
```

```blood
namespace nounn.ui.main

pub fn draw_settings(s: UiState, mut v: ui.View<TabMsg>) {
    v.label(s.error)
}

pub fn on_settings(mut s: UiState, move msg: TabMsg) -> Option<nounn.contracts.CommandAction> {
    match move msg {
        .Edit { field, text } => {
            if field < s.drafts.len() { s.drafts[field] = text }
            .None
        }
        .Submit { action } => .Some(move action)
    }
}
```

**The `nounn-ui` process**

U0 builds the real shell and owns all framing and command routing.
Use `ui.app.Runner` with explicit quit, a 25 ms timer and nonblocking stdin/stdout queues.
Drain pending work outside pure draw functions.
With no windows, keep a bounded timer through the 10 s grace period and exit at the deadline or immediately on EOF.
A new open or visible pill cancels the deadline.
Test this with a scripted pipe peer and a controllable clock.
See U0 for the screenshot and lifecycle contract.

| API | `on` signature |
|---|---|
| `ui.run(title, w, h, state, draw, on)` | takes `move cmds: ui.Cmds<Msg>`, returns `ui.Cmds<Msg>` |
| `ui.app.run`, `Runner.next` | takes `mut cmds: ui.Cmds<Msg>`, returns nothing |

**HUD pinned to the bottom, layer-shell only** - checked

```blood
pub fn open_hud() -> ui.Window needs { ui.WindowHost, ui.WaylandHost } {
    ui.Window.open_layer(220.0, 40.0, "Nounn", .Dark, .OverlayHud { ignores_mouse: true },
        ui.WaylandOptions { bottom: .Some(48), keyboard: .None })
}
```

| Window kind | Behaviour |
|---|---|
| `.OverlayHud { size, ignores_mouse }` | Transparent, never takes keyboard focus. Use for the pill. |
| `.FloatingPanel { size, focus }` | Borderless panel. `focus: .NoKey` keeps focus away. |
| `ui.app.WindowSpec.standard(w, h)` | Normal titled window |

`Runner` and `Shell` use `ui.app.WindowKind`, which needs `size`.
`ui.Window.open` uses `ui.SurfaceMode`, which does not.

**Timers and wakes in `shell`**: `sh.every("tick", std.time.millis(25), .Tick)`, `sh.fd(0, .Stdin)`, `sh.frame()`.
Call `sh.frame()` only while recording: it redraws continuously.

**Planned U0 screenshot CLI** (needs a GPU or software Vulkan)

```sh
blood build --dev nounn.ui.app.main -o nounn-ui
./nounn-ui --headless-render out.png --frames 2
```

---

## Audio - ran

```blood
test "pre-roll ring keeps the newest samples" {
    let r = audio.Ring.new(4)
    r.push_overwrite([1.0, 2.0, 3.0, 4.0, 5.0])
    let out: Vec<f32> = Vec.filled(4, 0.0)
    assert r.drain_into(mut out) == 4
    assert out[0] == 2.0
    assert out[3] == 5.0
}

test "wav round trip and 48k to 16k" {
    let tone: Vec<f32> = Vec.filled(4800, 0.25)
    let clip = audio.decode_wav_mono(audio.encode_wav_mono_i16(tone, 48_000)?)?
    assert clip.sample_rate == 48_000
    let rs = audio.MonoResampler.new(clip.sample_rate, 16_000)
    let out: Vec<f32> = Vec.filled(2000, 0.0)
    let n = rs.process(clip.samples, mut out)
    assert n.consumed == 4800
    assert n.written > 1500 && n.written <= 1600
    let m = audio.measure_chunk([0.5, -0.5])
    assert m.rms == 0.5
}

pub fn endpoint(probs: [f32], grace_ms: u32) -> bool {
    let ep = audio.LiveVadEndpoint.new(0.5, -1.0, 32)
    for p in probs { let _ = ep.step(p) }
    ep.tail_settled(grace_ms)
}

test "vad endpoint settles after trailing silence" {
    assert !endpoint([0.9, 0.9, 0.0], 96)
    assert endpoint([0.9, 0.9, 0.0, 0.0, 0.0], 96)
}
```

`audio.Ring` is not thread-safe.
Use it only after samples have left the C ring.
`LiveVadEndpoint` flips on a single loud frame, so feed it sherpa's speech flag, not raw levels.

---

## Processes, pipes, polling - ran

`paste_keys` is a blocking helper for a background worker only.
The pipe echo below uses blocking writes only for a tiny isolated test.
Production uses `std.sys.IoChild.write_some`, retains the unwritten suffix across `WouldBlock` and calls `read_stdout_within` with zero timeout.
Drain stderr too.
Use the 15/25 ms tick, 480,000-sample PCM bound and control queue limits in PLAN.md section 2.
The frame functions below belong to `nounn.contracts`.

```blood
/// Runs a helper program and reports whether it worked.
pub fn paste_keys() -> bool needs { std.sys.Process } {
    let cmd = std.sys.command("ydotool")
    cmd.args = ["key", "29:1", "47:1", "47:0", "29:0"]
    cmd.timeout_ns = 2_000_000_000
    try { let _ = std.sys.Process.run(cmd)?; true } catch {
        std.sys.Nonzero { .. } => false
        std.sys.IoError { .. } => false
    }
}
```

Key codes: Ctrl 29, V 47, Shift 42, Insert 110.
This is `ydotool` 1.0 syntax, the version installed here.

```blood
test "a child echoes a frame over pipes" {
    provide { std.sys.Host } {
        let child = std.sys.spawn_io(std.sys.command("cat"), std.sys.SpawnOptions.piped())?
        defer std.sys.IoChild.abort(move child)
        let out = std.bytes.Bytes.new()
        put_frame(mut out, 7, std.bytes.of_str("ping"))?
        child.write_all(out.view_of())?
        let got = std.bytes.Bytes.new()
        let n = child.read_stdout_within(mut got, 2_000_000_000)?
        assert n == 9
    }
}

test "a poller blocks until a waker fires" {
    provide { std.sys.Host } {
        let p = std.sys.Poll.open()?
        defer std.sys.Poll.close(mut p)?
        let events: Vec<std.sys.PollEvent> = []
        assert std.sys.Poll.wait(mut p, mut events, .Some(1_000_000))? == 0
        let w = p.waker(std.sys.Token { raw: 9 })?
        defer std.sys.Waker.release(move w)
        w.wake()
        assert std.sys.Poll.wait(mut p, mut events, .None)? == 1
        assert events[0].token.raw == 9
    }
}
```

Watch a descriptor: `std.sys.Poll.register(mut p, fd, std.sys.Token { raw: 1 }, std.sys.Interest.of(.Readable))?` (checked).

---

## Files and hashing - ran

```blood
namespace nounn.models

@derive(Copy, Eq, Show) pub enum StoreError { BadHash, BadSize }

/// Verify closed download bytes before staging.
pub fn verify_part(part: str, bytes: u64, sha256: str) needs { std.sys.Fs } fails { StoreError, std.sys.IoError } {
    let fd = std.sys.Fs.open(part, .Read)?
    defer std.sys.Fs.close_quiet(move fd)
    if std.sys.Fs.size(fd)? != bytes { fail .BadSize }
    let h = std.crypto.Sha256.new()
    let chunk = std.bytes.Bytes.new()
    loop {
        chunk.clear()
        if std.sys.Fs.read_some(fd, mut chunk)? == 0 { break }
        h.update(chunk.view_of())
    }
    if std.enc.hex_32(h.finish()) != sha256 { fail .BadHash }
}
```

```blood
namespace nounn.models

test "verification never publishes a model" {
    provide { std.sys.MemFs } {
        std.sys.write_text("m.part", "abc")?
        assert try { verify_part("m.part", 3, "00")?; false } catch { StoreError.BadHash => true, _ => ? }
        verify_part("m.part", 3, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")?
        assert std.sys.Fs.exists("m.part")?
        assert !std.sys.Fs.exists("m.bin")?
    }
}
```

C5S owns cleanup and publication.
Delete mismatches, stream validated archive entries under the exact root into a flat staging directory or stage one verified binary.
Rename the complete directory once.
Follow PLAN.md section 6 for archive limits, deletion, V0.2 Whisper gating and curl.
Always put `-q` first.
For POST keep the escaped header in stdin config, the JSON in an owner-only temporary file, disable redirects and cap both bytes and elapsed time.

`std.sys.Fs.write_atomic(path, bytes)` replaces a small file safely.
Use it for settings.

---

## Unicode - ran

```blood
test "word characters and simple folding" {
    assert std.text.eq_fold("ZÜRICH", "Zürich")
    assert !std.text.eq_fold("straße", "STRASSE")
    assert std.text.is_alphanumeric(std.text.Char(0x0660u32))
    assert !std.text.is_alphanumeric(std.text.Char(0x5Fu32))
    assert !std.text.is_alphanumeric(std.text.Char(0x1F600u32))
}
```

C3 explicitly adds underscore to the word set.
Compare complete scalar sequences without normalization.

---

## SQL - ran

```blood
@derive(sql.Row)
pub struct Note { pub body: str }

fn save(text: str) needs { sql.Db } fails { sql.Error } {
    sql.exec_script("CREATE TABLE IF NOT EXISTS notes(body TEXT)")?
    let n = sql"INSERT INTO notes(body) VALUES($text)".exec()?
    assert n == 1
    let rows = sql"SELECT body FROM notes WHERE body = $text".query_as<Note>()?
    assert rows.len() == 1
    assert rows[0].body == text
}

test "storage" {
    provide { std.sys.Clock.Live, std.sys.Random.Live, sql.sqlite.Memory } { save("hello")? }
}
```

`sql"...$x"` binds `x` as a parameter.
It is not string pasting.
For a real file, provide `std.sys.Host, sql.sqlite.Open("history.db", .{})`.

---

## JSON - ran

```blood
@derive(std.Json, Eq, Show)
pub struct Rule { pub from: str, pub to: str, pub enabled: bool = true }

let r = std.json.decode<Rule>("{\"from\":\"nounn\",\"to\":\"Nounn\"}")?
let text = std.json.encode(r)
```

Unknown keys are skipped.
A missing key uses the field default, or fails if there is none.

---

## HTTP - ran against the stub

`nounn` uses the system `curl`, because Blood's TLS is unaudited.
This is here for tests and local tools.

```blood
fn post(url: str, json: str) -> http.ClientResponse needs { http.Client } fails { http.ClientError } {
    let req = http.ClientRequest.post(url).with_json_body(json)
    http.Client.execute(req)?.filter_status_ok()?
}

test "http" {
    provide { http.Client.Stub(.empty()) } {
        http.ClientStubCtrl.on_get("/model", 200, "data")
        let req = http.ClientRequest.get("/model")
        let (status, _, body) = http.OpenedResponse.into_parts(http.Client.open(req)?)
        defer http.Client.close_body_quiet(move body)
        assert status == 200
        let chunk = http.Client.read_body(mut body, 65536)?
        assert chunk.data.len() == 4
    }
}
```

The default policy refuses plain HTTP and private IP addresses.
`execute` buffers up to 8 MiB.

---

## Tasks - ran

```blood
provide { std.tasks.PoolTasks } {
    scope {
        let job = fork { 42u64 }
        assert std.tasks.Task.join_ok(move job) == 42
    }
}
```

`scope` waits for every child, so never open one inside a UI callback.
`std.tasks.sleep` can fail with `Cancelled`.
Handle it: `std.tasks.sleep(std.time.millis(20)) ?? ()`.

---

## Gotchas

| Trap | What happens | Do this |
|---|---|---|
| `$ORIGIN` in `ld_flags` | Refused on Linux, also when written `$$ORIGIN` | Link static, or use a fixed `-Wl,-rpath,/usr/lib/nounn` |
| Headers in a custom prefix | `outside package root` for fetched packages, even with `-isystem` | Install under `/usr/local/include` |
| `?` in a layer | A service declaration alone does not propagate failures | Repeat `fails { ... }` on each fallible layer operation |
| Parallel Blood commands in one store | One cancels another with "source was superseded" | Give each worktree its own `blood --db DIR` and set `NOUNN_DB=DIR` for the gate |
| `blood check` as a boundary | Undeclared workspace packages still pass | `tools/boundaries.py` |
| `caps: []` as a sandbox | A function with `needs { std.sys.Fs }` still passes | In review, question every `needs` naming a `std.sys` service |
| Your `caps` and a dependency's | `blood pkg lock` refuses `audio` (needs `.Fs`) in a package with `caps: []` | Your own `caps` must cover every `Dep` cap |
| A test named like a function | `test "level"` beside `fn level` is a `duplicate_definition` | Name tests as sentences |
| Integer conversion | `-4` to `u64` wraps silently | Check the sign first |
| `+ - *` | Trap on overflow | Use `std.u32.saturating_add` and friends |
| `s[a..b]` on `str` | Traps inside a character | Use `s.floor_char_boundary(i)` |
| `Runner` with no windows on Linux | Cannot be woken, `sh.fd` becomes 4 ms polling | Keep a bounded timer until the 10 s exit deadline |
| Hidden window (`visible: false`) | Keeps its renderer | Do not declare the window |
| GNOME and HUDs | Placement and stacking belong to the compositor | Tray and notification |
| `ui.desktop` on Linux | Returns `Unsupported` | D-Bus |
| `unwired_export` lint | Fails packages with no caller yet | Allowed in `blood-lint.json` until card A1 |
| `-Werror` with a `BLOOD_CC` wrapper that adds linker flags | Every C file fails | Put linker flags in the manifest, not in the wrapper |
| Docs from the `dev` branch | `dev` already differs from 0.0.28 | Read tag `v0.0.28`, or `blood guide` |
| Keywords inside paths | `test` is a keyword | Write `std.r#test.TempDir` |
