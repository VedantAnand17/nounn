<p align="center">
  <img src="branding/readme-hero.svg" alt="vox. The key that types what you say." width="100%">
</p>

Hold a key, talk, let go.
vox turns speech into text on your own computer and types it where your cursor is.
Native, MIT licensed, no account and no cloud.

[Site](site/index.html) · [Browser demo](ui/web/README.md) · [How it is built](PLAN.md) · [Brand](docs/brand/BRAND.md) · [Contributing](TASK_CARDS.md)

![The General page of the vox window](site/window-general.webp)

## Why vox

- **14.5 MiB while idle.** The window and the models are separate programs that exit when you stop.
- **356 ms for a 3.85 s clip** with Whisper large turbo on an RTX 3050. The graphics memory is back 108 ms after it unloads.
- **Any key, even Right Alt.** No change to your keymap, and 33 µs added to every other key.

## The pill

| Pill | Looks like | Means |
| --- | --- | --- |
| Starting | Grey, already down | The microphone is opening |
| Listening | Red, down, glowing, a pen that loops as loud as you talk | It is recording at 16 kHz |
| Transcribing | Grey, back up, the pen writes two small words | The model is writing |
| Typed | A return arrow draws itself | The text is in your app |
| Could not transcribe | Yellow | Nothing was typed and your clipboard is as it was |

Try it on the [site](site/index.html), or run the real code in a browser:

```sh
blood pkg fetch
ui/web/build.sh
python3 -m http.server 8000 --bind 127.0.0.1 --directory ui/web/dist
# Open http://127.0.0.1:8000
```

## Verified Benchmarks

All figures below were measured directly on **AMD Ryzen 7 6800H + NVIDIA RTX 3050** running **Ubuntu 26.04 LTS (GNOME Wayland)**.

| Metric | `vox` (Measured) | Comparison / Baseline | Notes |
| --- | ---: | --- | --- |
| **Idle resident memory** | **14.5 MiB** | `1,242 MiB` (Vocalinux RAM + swap) | **85–93× smaller**; UI and ASR workers exit when idle |
| **Installed disk size (no models)** | **50 MiB** | `88 MiB` Handy · `464 MiB` Vocalinux · `1,179 MiB` OpenWhispr | 5 native binaries; zero Electron/WebView |
| **GPU Whisper Turbo (3.85 s clip)** | **356 ms** | Vulkan `whisper.cpp` (`q5_0`) | Measured on RTX 3050 |
| **GPU Whisper Turbo (88 s clip)** | **3.4 s** | **26× real-time** | Sustained local GPU decode |
| **Dictionary-guided accuracy** | **16.7% WER** | `28.1% WER` (Parakeet v3) | Custom glossary written to `whisper-prompt.txt` |
| **GPU VRAM release on unload** | **811 → 26 MiB** | Reclaimed in **108 ms** | Disposable worker process exits after 60 s idle |
| **Exclusive key swallowing** | **33 µs** | **502 ms** `pidfd` watchdog recovery | Zero `gsettings` / XKB edits; `LShift+RShift+Esc` panic release |

## Quick Install

### Linux Packages (x86_64)

Build or install the native `.deb`, `.rpm`, or portable `AppImage` packages from `packaging/linux/`:

```sh
# Ubuntu / Debian (.deb)
sudo apt install ./vox_0.1.0_amd64.deb

# Fedora / RHEL (.rpm)
sudo dnf install ./vox-0.1.0-1.x86_64.rpm

# Portable AppImage
chmod +x vox-0.1.0-x86_64.AppImage
./vox-0.1.0-x86_64.AppImage
```

Packaging scripts:
```sh
packaging/linux/build-deb.sh 0.1.0 dist/linux-x64 dist/packages
packaging/linux/build-rpm.sh 0.1.0 dist/linux-x64 dist/packages
packaging/linux/build-appimage.sh 0.1.0 dist/linux-x64 dist/packages
```

### Build from Source (Blood `0.0.25`)

Requires Ubuntu/Linux build libraries (`clang`, `lld`, `libwayland-dev`, `libxkbcommon-dev`, `libharfbuzz-dev`, `libxcb-randr0-dev`, `libdbus-1-dev`, `libarchive-dev`, `libxtst-dev`, `libx11-dev`), `wgpu-native v29.0.1.1`, and Blood `0.0.25` (full SHA-256 verified setup steps are in [`PLAN.md`](PLAN.md#this-machine)):

```sh
# 1. Fetch SHA-256 verified native dependencies (miniaudio, sherpa-onnx, Silero VAD)
python3 tools/fetch-native

# 2. Build Vulkan whisper.cpp worker libraries (optional GPU acceleration)
native/whisper/build-native

# 3. Fetch locked Blood packages and run the verification gate
blood pkg fetch
python3 tools/gate

# 4. Build the desktop binaries
blood build vox.app.linux.main --release
```

> **Bare-modifier shortcuts (`vox-keys`):** Choosing a bare modifier like `Right Alt` opts into supervised exclusive keyboard forwarding (`evdev` + `/dev/uinput`) with zero desktop keymap changes. **Hold both Shift keys and press Escape (`LShift + RShift + Esc`)** at any time to immediately release every keyboard. Choose `F8` or a portal chord if you prefer shortcuts without keyboard forwarding.

## Speech Models

Every model in [`core/models/models.json`](core/models/models.json) is downloaded over HTTPS with strict size bounds, verified by SHA-256 before extraction, and published atomically. **Silero VAD** (`644 KB`, MIT) ships bundled to filter silence locally.

| Model | Worker | Compute | Languages | Download | Installed | License |
| --- | --- | --- | --- | ---: | ---: | --- |
| **Whisper Large v3 Turbo** (`q5_0`) | `vox-whisper` | Vulkan GPU | Multilingual + Dictionary prompt | 574 MB | 574 MB | MIT |
| **Whisper Small** (`q5_1`) | `vox-whisper` | Vulkan GPU | English + Dictionary prompt | 190 MB | 190 MB | MIT |
| **Whisper Base** (`q5_1`) | `vox-whisper` | Vulkan GPU | English + Dictionary prompt | 60 MB | 60 MB | MIT |
| **NVIDIA Parakeet TDT v3** (`int8`) | `vox-asr` | Static ONNX CPU | 25 European languages | 488 MB | 672 MB | CC-BY-4.0 |
| **NVIDIA Parakeet TDT v2** (`int8`) | `vox-asr` | Static ONNX CPU | English | 482 MB | 661 MB | CC-BY-4.0 |
| **Qwen3-ASR 0.6B** (`int8`) | `vox-qwen-asr` | ONNX CPU | Multilingual | 879 MB | 987 MB | Apache-2.0 |
| **Moonshine Tiny English** (`v2`) | `vox-asr` | Static ONNX CPU (`157 MiB` RSS) | English | 30 MB | 44 MB | MIT |

**Optional BYOK Polish:** Disabled by default. When enabled, `vox` posts transcripts over HTTPS via system `curl` (API keys stored in OS keyring or `0600` file, passed only via stdin, 4 s timeout, automatic fallback to raw transcript on error). Audio never leaves your computer.

## Architecture

Closing a GPU window leaves ~110 MiB in driver allocations; keeping ASR weights loaded pins gigabytes of RAM/VRAM. `vox` isolates responsibilities into four processes communicating over length-prefixed binary pipes (`u32` LE length + `u8` tag):

```text
                       ┌─────────────────────────────────────────────┐
                       │  vox  (resident daemon · 14.5 MiB idle)     │
                       │  std.sys.Poll · miniaudio SPSC ring ·       │
                       │  Engine · bsqlite history · inject · tray   │
                       └───────┬─────────────┬───────────────┬───────┘
                               │             │               │
                 framed pipes  │             │ framed pipes  │ socketpair
                               ▼             ▼               ▼
 ┌────────────────────────────────┐ ┌──────────────────┐ ┌──────────────────────────┐
 │ vox-asr / vox-whisper /        │ │ vox-ui           │ │ vox-keys                 │
 │ vox-qwen-asr  (disposable)     │ │ (on-demand wgpu) │ │ (supervised evdev+uinput)│
 │ Vulkan GPU or static ONNX CPU  │ │ 60 Hz pill + UI  │ │ 33 µs passthrough        │
 │ Exits after 60 s idle          │ │ Exits +10 s idle │ │ 502 ms pidfd watchdog    │
 │ VRAM 811 → 26 MiB in 108 ms    │ │                  │ │ Zero XKB/gsettings hacks │
 └────────────────────────────────┘ └──────────────────┘ └──────────────────────────┘
```

### Platform Support

| Platform | Status | Hotkey & Swallow | Text Delivery | HUD & Tray |
| --- | --- | --- | --- | --- |
| **Linux (Wayland & X11)** | **Tier 1 · Verified Live** | GlobalShortcuts Portal, X11 `XGrabKey`, or `vox-keys` (`33 µs`) | `wl-copy` + `ydotool`, `wtype`, or XTest | Floating pill + StatusNotifierItem |
| **macOS 15+ (Apple Silicon)** | **Native Adapters Built · Awaiting Hardware Verification** | Active `CGEventTap` (`Right Option` / `Fn`) in `os/macos/hotkeys` | `NSPasteboard` + `Cmd+V` (`changeCount` restore) | `OverlayHud` (`NSPanel`) + `NSStatusItem` |
| **Windows 10/11 (x64)** | **Native Adapters Built · Awaiting Hardware Verification** | `WH_KEYBOARD_LL` (`Right Alt` / `F8`) in `os/windows/hotkeys` | `SendInput` Unicode + clipboard | `OverlayHud` + `Shell_NotifyIcon` |

## Contributing

`vox` is structured for clean vertical collaboration by both human contributors and coding agents:

- **[`PLAN.md`](PLAN.md)** - Complete architecture, wire protocol, process model, and OS findings.
- **[`BLOOD_CHEATSHEET.md`](BLOOD_CHEATSHEET.md)** - Blood `0.0.25` syntax, linear types, and standard library guide.
- **[`TASK_CARDS.md`](TASK_CARDS.md)** - Modular vertical work orders with strict ownership boundaries and `<= 400` line file caps.
- **[`CONTRACTS.md`](CONTRACTS.md)** & **`contracts.lock`** - Frozen cross-layer wire types and C ABI hashes.
- **[`docs/brand/BRAND.md`](docs/brand/BRAND.md)** - Logo, color, type and words.

Run the full local gate (contracts hash check, vertical boundary check, `blood check`, `blood lint`, `blood test`, and ASan C tests) before opening a PR:

```sh
python3 tools/gate
# Or target a single package:
python3 tools/gate core/text
```

## Acknowledgments & Licenses

`vox` is distributed under the **[MIT License](LICENSE)**. No AGPL or GPL source is copied, translated, or linked. Full provenance, upstream versions, and SHA-256 digests live in [`THIRD_PARTY.md`](THIRD_PARTY.md).

Built on the shoulders of great open-source work:
- **[Handy](https://github.com/cjpais/Handy)** (MIT) - inspiration for isolated inference workers, recording-while-loading, compact HUD, and timed model unload.
- **[OpenWhispr](https://github.com/OpenWhispr/openwhispr)** (MIT) - inspiration for dictionary, history, permission recovery, and model registry ergonomics.
- **[whisper.cpp](https://github.com/ggml-org/whisper.cpp)** (MIT) - Vulkan-accelerated Whisper inference.
- **[sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx)** (Apache-2.0) - static ONNX Runtime speech recognition and int8 model conversions.
- **[miniaudio](https://github.com/mackron/miniaudio)** (MIT-0) - zero-dependency cross-platform audio capture.
- **[NVIDIA Parakeet TDT](https://huggingface.co/nvidia/parakeet-tdt-0.6b-v3)** (CC-BY-4.0), **[Qwen3-ASR](https://huggingface.co/Qwen/Qwen3-ASR-0.6B)** (Apache-2.0), **[Moonshine Tiny English](https://huggingface.co/UsefulSensors/moonshine-tiny)** (MIT), and **[Silero VAD](https://github.com/snakers4/silero-vad)** (MIT).
- **[Blood](https://github.com/anomalyco/blood)** (`0.0.25`, MIT) - native language, `wgpu` UI framework, `bsqlite`, and WebAssembly toolchain.
