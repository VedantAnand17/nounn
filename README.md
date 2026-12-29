<p align="center">
  <img src="branding/readme-hero.svg" alt="vox — Hold a key. Speak. It types." width="100%">
</p>

<p align="center">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-34d399?style=flat-square&labelColor=0f1117" alt="MIT License"></a>
  <img src="https://img.shields.io/badge/blood-0.0.25-4fd8f0?style=flat-square&labelColor=0f1117" alt="Built in Blood 0.0.25">
  <img src="https://img.shields.io/badge/linux-Wayland%20%26%20X11-6ff5c0?style=flat-square&labelColor=0f1117" alt="Linux Wayland and X11">
  <img src="https://img.shields.io/badge/inference-100%25%20Local%20GPU%20%26%20CPU-7f8ab8?style=flat-square&labelColor=0f1117" alt="100% Local GPU and CPU">
  <img src="https://img.shields.io/badge/idle%20RAM-14.5%20MiB-6ff5c0?style=flat-square&labelColor=0f1117" alt="14.5 MiB Idle RAM">
</p>

<p align="center">
  <strong>Hold a key. Speak. It types.</strong><br>
  Native GPU push-to-talk dictation — 100% local, zero Electron, MIT open source.
</p>

<p align="center">
  <a href="site/index.html">Landing Page &amp; Pill Playground</a> ·
  <a href="ui/web/README.md">Live Wasm Demo</a> ·
  <a href="PLAN.md">Architecture Plan</a> ·
  <a href="docs/brand/BRAND.md">Brand Book</a> ·
  <a href="TASK_CARDS.md">Contributing</a>
</p>

---

## Why `vox`?

Most desktop voice dictation tools either lock you into a cloud subscription, bundle a gigabyte of Electron/WebView runtime, or leave gigabytes of RAM and GPU VRAM pinned while idle.

`vox` is built from first principles in **Blood `0.0.25`** as an **anodized obsidian acoustic instrument**:
- **14.5 MiB idle RAM** — the resident daemon links zero GPU renderer and zero ML runtime.
- **356 ms GPU Whisper Turbo** — local Vulkan inference on an RTX 3050 (`26×` real-time on long clips), reclaiming VRAM (`811 → 26 MiB`) in `108 ms` when idle.
- **33 µs bare-modifier swallowing** — hold `Right Alt` without `gsettings` or XKB hacks via a supervised `pidfd` keyboard mirror (`vox-keys`).
- **60 Hz GPU HUD pill** — `270 ms` spring morphs, 24-bar studio VU waveform (`35 ms` attack / `150 ms` release), 9-bar transcribing comet, and progressive emerald stroke checkmark.

---

## Live Pill States & Wasm Demo

The floating pill (`ui/pill/pill.blood` + `ui/pill/motion.blood`) runs natively on `wgpu` and compiles straight to browser WebAssembly (`ui/web/`):

| State | Width | Visual Telemetry | Meaning |
| --- | ---: | --- | --- |
| **Starting** (`Arming`) | `148 px` | Amber breathing orb (`#f7b955`) + 3 staggered dots + cancel | Mic ring opened; worker warming |
| **Listening** | `220 px` | Coral REC orb (`#ff6b61`) + 24-bar Cyan→Mint VU waveform (`#4fd8f0` → `#6ff5c0`) + mono timer | Live 16 kHz capture |
| **Transcribing** (`Working`) | `184 px` | 9-bar asymmetric comet (`#7f8ab8` → `#4fd8f0`) + cancel | Local GPU/CPU decode |
| **Done** | `92 px` | 2-leg `300 ms` emerald stroke checkmark (`#34d399`) | Transcript landed in focused app |
| **Error** | `176 px` | Coral orb (`#ff6b61`) + `Could not transcribe` | Safe failure; clipboard preserved |

**Try it interactively:**
- Open [`site/index.html`](site/index.html) for the 60 fps **Hold `Right Alt` / Click-to-Test Pill Playground**.
- Or run the real compiled Blood `surface.wasm` demo locally:
  ```sh
  blood pkg fetch
  ui/web/build.sh
  python3 -m http.server 8000 --bind 127.0.0.1 --directory ui/web/dist
  # Open http://127.0.0.1:8000
  ```

---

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

---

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
blood build vox.app.linux --release
```

> **Bare-modifier shortcuts (`vox-keys`):** Choosing a bare modifier like `Right Alt` opts into supervised exclusive keyboard forwarding (`evdev` + `/dev/uinput`) with zero desktop keymap changes. **Hold both Shift keys and press Escape (`LShift + RShift + Esc`)** at any time to immediately release every keyboard. Choose `F8` or a portal chord if you prefer shortcuts without keyboard forwarding.

---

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

---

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

---

## Contributing

`vox` is structured for clean vertical collaboration by both human contributors and coding agents:

- **[`PLAN.md`](PLAN.md)** — Complete architecture, wire protocol, process model, and OS findings.
- **[`BLOOD_CHEATSHEET.md`](BLOOD_CHEATSHEET.md)** — Blood `0.0.25` syntax, linear types, and standard library guide.
- **[`TASK_CARDS.md`](TASK_CARDS.md)** — Modular vertical work orders with strict ownership boundaries and `<= 400` line file caps.
- **[`CONTRACTS.md`](CONTRACTS.md)** & **`contracts.lock`** — Frozen cross-layer wire types and C ABI hashes.
- **[`docs/brand/BRAND.md`](docs/brand/BRAND.md)** — Design tokens, WCAG contrast specs, iconography, and motion physics.

Run the full local gate (contracts hash check, vertical boundary check, `blood check`, `blood lint`, `blood test`, and ASan C tests) before opening a PR:

```sh
python3 tools/gate
# Or target a single package:
python3 tools/gate core/text
```

---

## Acknowledgments & Licenses

`vox` is distributed under the **[MIT License](LICENSE)**. No AGPL or GPL source is copied, translated, or linked. Full provenance, upstream versions, and SHA-256 digests live in [`THIRD_PARTY.md`](THIRD_PARTY.md).

Built on the shoulders of great open-source work:
- **[Handy](https://github.com/cjpais/Handy)** (MIT) — inspiration for isolated inference workers, recording-while-loading, compact HUD, and timed model unload.
- **[OpenWhispr](https://github.com/OpenWhispr/openwhispr)** (MIT) — inspiration for dictionary, history, permission recovery, and model registry ergonomics.
- **[whisper.cpp](https://github.com/ggml-org/whisper.cpp)** (MIT) — Vulkan-accelerated Whisper inference.
- **[sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx)** (Apache-2.0) — static ONNX Runtime speech recognition and int8 model conversions.
- **[miniaudio](https://github.com/mackron/miniaudio)** (MIT-0) — zero-dependency cross-platform audio capture.
- **[NVIDIA Parakeet TDT](https://huggingface.co/nvidia/parakeet-tdt-0.6b-v3)** (CC-BY-4.0), **[Qwen3-ASR](https://huggingface.co/Qwen/Qwen3-ASR-0.6B)** (Apache-2.0), **[Moonshine Tiny English](https://huggingface.co/UsefulSensors/moonshine-tiny)** (MIT), and **[Silero VAD](https://github.com/snakers4/silero-vad)** (MIT).
- **[Blood](https://github.com/anomalyco/blood)** (`0.0.25`, MIT) — native language, `wgpu` UI framework, `bsqlite`, and WebAssembly toolchain.
