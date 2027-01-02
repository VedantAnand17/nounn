<p align="center">
  <img src="branding/readme-hero.svg" alt="Nounn. The key that types what you say." width="100%">
</p>

Hold a key, talk, let go.
Nounn is a push-to-talk desktop dictation app for writers, developers and anyone who wants offline voice typing.
Hold your hotkey, speak, then release it to type into the focused app.
Local speech-to-text works without an account or an internet connection.
We've [verified live dictation](#platform-support) on Linux and checked the macOS and Windows builds in CI.
Optional text polish is off by default and sends raw transcript text to your configured provider only if you enable it.

[Install](#install) · [Build from source](#build-from-source) · [Benchmarks](#benchmarks) · [Site](site/index.html) · [Browser demo](ui/web/README.md) · [How it is built](PLAN.md) · [Brand](docs/brand/BRAND.md) · [Contributing](TASK_CARDS.md)

![The General page of the Nounn window](site/window-general.webp)

## Why Nounn

- **9.6 MiB PSS including swap** for the whole idle process tree on GNOME Wayland.
- **294 ms median** from key release to visible text with Parakeet v3 on a Ryzen 7 6800H under Xvfb.
- **Right Alt works on its own** without changing your keymap.
  It is the default on plain US layouts where Nounn can use it.
  Layouts that type with AltGr start with F8, so characters such as `€`, `@` and `₹` keep working.

[See the test conditions and results](#benchmarks).

## The pill

| Pill | Looks like | Means |
| --- | --- | --- |
| Starting | Grey, already down | The microphone is opening |
| Listening | Red, down, glowing, a pen that loops as loud as you talk | It is recording at 16 kHz |
| Transcribing | Grey, back up, the pen writes two small words | The model is writing |
| Done | A return arrow draws itself | The text is in your app |
| Could not transcribe | Yellow | Nothing was typed |

Try it on the [site](site/index.html), or run the browser demo locally.

```sh
blood pkg fetch
ui/web/build.sh
python3 -m http.server 8000 --bind 127.0.0.1 --directory ui/web/dist
# Open http://127.0.0.1:8000
```

## Install

[**Download Nounn 0.2.1**](https://github.com/VedantAnand17/nounn/releases/latest) for your system.

| System | Download |
| --- | --- |
| Ubuntu 26.04, x86-64 | [`nounn_0.2.1_amd64.deb`](https://github.com/VedantAnand17/nounn/releases/download/v0.2.1/nounn_0.2.1_amd64.deb) |
| Fedora 44, x86-64 | [`nounn-0.2.1-1.fc44.x86_64.rpm`](https://github.com/VedantAnand17/nounn/releases/download/v0.2.1/nounn-0.2.1-1.fc44.x86_64.rpm) |
| Other Linux with glibc 2.43 or newer, x86-64 | [`nounn-0.2.1-x86_64.AppImage`](https://github.com/VedantAnand17/nounn/releases/download/v0.2.1/nounn-0.2.1-x86_64.AppImage) |
| macOS 15 or later, Apple Silicon | [`nounn-0.2.1-macos-arm64.dmg`](https://github.com/VedantAnand17/nounn/releases/download/v0.2.1/nounn-0.2.1-macos-arm64.dmg) or [`.zip`](https://github.com/VedantAnand17/nounn/releases/download/v0.2.1/nounn-0.2.1-macos-arm64.zip) |
| Windows 10 or 11, x64 | [`nounn-0.2.1-windows-x64.zip`](https://github.com/VedantAnand17/nounn/releases/download/v0.2.1/nounn-0.2.1-windows-x64.zip) |

Check a download against [`SHA256SUMS.txt`](https://github.com/VedantAnand17/nounn/releases/download/v0.2.1/SHA256SUMS.txt).

```sh
sha256sum --check --ignore-missing SHA256SUMS.txt
```

**On macOS**, drag `Nounn.app` to Applications and open it.
The app is not notarized, so macOS blocks it the first time.
Choose Open Anyway in System Settings, Privacy & Security.
Then allow Accessibility in Nounn's Settings, Advanced, and the microphone when macOS asks.

**On Windows**, extract the whole ZIP and start `nounn.exe`.
Releases are unsigned until SignPath Foundation approves Nounn for free code signing.
SmartScreen may stop them the first time.
Choose More info, then Run anyway.
On Windows 11, Smart App Control may block them too, and it cannot allow a single app.
See the [code signing policy](CODE_SIGNING.md).

See [what we have verified](#platform-support) on each system.
Nobody has dictated with the macOS or Windows app on a real computer yet.

| | Guide | Default key |
| --- | --- | --- |
| **macOS** | [`app/macos/README.md`](app/macos/README.md) | Right Option |
| **Windows** | [`app/windows/README.md`](app/windows/README.md) | Right Alt |

## Benchmarks

Measured on December 29, 2026, on one laptop with an AMD Ryzen 7 6800H, NVIDIA RTX 3050 Laptop GPU (4 GiB), 14.86 GiB RAM and Ubuntu 26.04.1 LTS running GNOME on Wayland.
The X11 tests used an isolated Xvfb display on the same machine.

### From key release to visible text

We timed 25 recordings of people speaking for 5–10 seconds each, with the worker already warm, on X11 under Xvfb.

| Model | Median | 95th percentile |
| --- | ---: | ---: |
| Parakeet v3 (CPU) | **294 ms** | 423 ms |
| Whisper Large v3 Turbo (Vulkan GPU) | **707 ms** | 859 ms |

After you install a Whisper model, `nounn-whisper --warmup` runs once in the background to compile GPU shaders.
It stops immediately if you start dictating.
With the shaders cached, the first dictation on a fresh Turbo worker took about **0.9 s**, down from **3.3 s**.
Some of that work overlaps with speaking.

### Accuracy and speed

We ran local, quantized models on 85 LibriSpeech utterances from 51 speakers (539.5 seconds).
These are small samples of English read speech, with 60 clips from `test-clean` and 25 from `test-other`.
Lower word error rate (WER) is better.
Speed is seconds of audio processed per second.
A dash means no result is reported.

| Model | Compute | Clean WER | Clean speed | Other WER | Other speed |
| --- | --- | ---: | ---: | ---: | ---: |
| Whisper Large v3 Turbo Q5_0 | Vulkan GPU | 2.58% | 15.5× | 5.87% | 17.4× |
| Parakeet TDT 0.6B v3 INT8 | CPU | 4.06% | 23.7× | 5.63% | 19.7× |
| Qwen3-ASR 0.6B INT8 | CPU | 2.68% | 4.9× | 8.92% | - |
| Whisper Base Q5_1 | Vulkan GPU | 5.15% | 62.5× | 13.38% | - |
| Moonshine Tiny | CPU | 6.84% | 56.3× | 14.55% | - |

**What the glossary changed.**
We ran the same 15 Earnings22 clips twice with `whisper-large-v3-turbo-q5_0`, changing only the glossary.
Recall for target names and technical terms rose from **72.7% (16/22)** without the glossary to **90.9% (20/22)** with it.
The four extra matches were TeamViewer twice, APAC and EBITDA.
Overall WER fell from 14.10% to 13.25% on those clips.

### Memory

With the window closed and the model unloaded, the live Nounn process tree used **9.6 MiB PSS + VmSwap**.
Even counting shared pages in full for each process, the total was **17.22 MiB RSS + VmSwap**, under 20 MiB.
Idle CPU ranged from below 0.1% to 0.3%.

| Program and state | Processes | Threads | PSS | RSS |
| --- | ---: | ---: | ---: | ---: |
| Nounn, idle on GNOME Wayland | 3 | 5 | 9.6 MiB | 17.22 MiB |
| Handy 0.10.3, onboarding without a model | 4 | 73 | 253.7 MiB (26.4×) | 552.3 MiB (32.1×) |
| Wispr Flow 1.6.1959, sign-in | 17 | 242 | 794.1 MiB (82.7×) | 1,622.7 MiB (94.2×) |

PSS divides shared pages among processes.
The Nounn figures include swap for `nounn`, `nounn-keys` and `nounn-filter`.
The multiples compare each column with Nounn.
Handy and Wispr Flow had windows open under Xvfb with Mesa software rendering, so their numbers describe those screens only.

| Active worker | RSS | GPU memory |
| --- | ---: | ---: |
| Moonshine Tiny | 121–149 MiB | CPU only |
| Whisper Large v3 Turbo | 265 MiB | 832 MiB |
| Parakeet v3 | 728 MiB | CPU only |
| Qwen3-ASR | 1,402 MiB | CPU only |

The worker exits after 60 seconds idle by default, freeing its RAM and VRAM.

### Linux packages without speech models

| Program | Download | Installed |
| --- | ---: | ---: |
| Handy 0.10.3 | 34.9 MB | 88 MiB + system WebKitGTK |
| **Nounn 0.2.0** | **32.7 MB** (.deb) | **122.9 MiB** |
| Superwhisper 1.5.1 | 47 MB | 200 MiB |
| Wispr Flow 1.6.1959 | 317 MB (AppImage, 9.7×) | 612 MiB (5.0×) |
| OpenWhispr 1.12.8 | 490 MB (.deb, 15.0×) | 1,179 MiB (9.6×) |

Handy has a similar download and takes less space on disk.
Multiples are relative to Nounn.
We measured the 0.2.0 package on December 30.
The Nounn install totals 128.9 MB (122.9 MiB) and includes six native binaries.
Three statically linked speech workers account for 108.6 MB (84.2%).
The others are `nounn` (7.1 MB), `nounn-ui` (2.5 MB) and `nounn-keys` (0.13 MB).
There is no Electron, Chromium or WebView.

### Checks and cost

On December 29, all 382 Linux tests passed (344 default Blood tests, 7 model tests, 22 tooling tests and 9 packaging tests).
We reran 126 tests under AddressSanitizer and audited the ELF link dependencies of all 6 release binaries.
Boundary checks passed for all 25 packages.
Lint reported zero findings.

The [MIT license](LICENSE) costs $0.
At the subscription rates compared on December 29, three years of Wispr Flow Pro, Willow or Monologue cost $432–$540.
An optional text polish provider may charge separately.

## Written in Blood

Nounn uses [Blood](https://github.com/anomalyco/blood) 0.0.28 from the first keypress to text delivery.

| Part | Blood source |
| --- | --- |
| App shell | [Main loop](app/shell/app.blood) |
| Dictation engine | [Events and actions](core/engine/engine.blood) |
| Recording sessions | [Session lifecycle](core/session/session.blood) |
| wgpu interface | [Main window](ui/main/main.blood) and [recording pill](ui/pill/pill.blood) |
| SQLite storage | [History, settings and dictionary](core/store/store.blood) |
| Speech workers | [Worker selection and lifecycle](native/asr_client/asr_client.blood) |

C, C++ and Objective-C handle audio capture, local speech inference and OS integration.

After [setting up the build dependencies](#build-from-source), check the workspace and run the text tests.

```sh
blood check
blood test core/text
```

## Build from source

These steps build the Linux packages.
For the other systems follow the [macOS](app/macos/README.md#build) and [Windows](app/windows/README.md#build) guides.
The Linux x86-64 packages require **glibc 2.43** (Ubuntu 26.04, Fedora 44 or newer).

Start in the repository root.
Install the [Ubuntu build dependencies from CI](.github/actions/linux-toolchain/action.yml) or their equivalents on your distribution.
Both package formats need `patchelf` and `binutils`.
Install `dpkg-dev` on Ubuntu or `rpm-build` on Fedora.
The following commands use the pinned Blood 0.0.28 and wgpu-native v29.0.1.1 archives.

```sh
python3 tools/fetch-native --ci-assets
(
  cd vendor/native &&
  sh install.sh --version 0.0.28 \
    --archive "$PWD/blood-0.0.28-linux-x86_64.tar.gz" --checksums "$PWD/SHA256SUMS.txt"
)
export PATH="$HOME/.blood/bin:$PATH"
sudo install -d /usr/local/include/webgpu
sudo install -m644 vendor/native/webgpu.h vendor/native/wgpu.h /usr/local/include/webgpu/
sudo install -m755 vendor/native/libwgpu_native.so /usr/local/lib/
sudo ldconfig
mkdir -p vendor/native/blood
for file in LICENSE THIRD-PARTY-NOTICES.md UNICODE-LICENSE.txt; do
  cp "$HOME/.blood/toolchains/v0.0.28/$file" vendor/native/blood/
done
python3 native/whisper/build-native
blood pkg fetch
```

Build all six programs expected by [the package staging script](packaging/linux/stage.py).

```sh
mkdir -p dist/linux-x64
blood build nounn.app.linux.main --release -o dist/linux-x64/nounn
blood build nounn.linux.keys.main --release -o dist/linux-x64/nounn-keys
blood build nounn.asr_worker.main --release -o dist/linux-x64/nounn-asr
blood build nounn.whisper.main --release -o dist/linux-x64/nounn-whisper
blood build nounn.qwen_asr.main --release -o dist/linux-x64/nounn-qwen-asr
blood build nounn.ui.app.main --release -o dist/linux-x64/nounn-ui
```

### Install a locally built package

Run the pair of commands for your distribution.

```sh
# Ubuntu 26.04
packaging/linux/build-deb.sh 0.2.1 dist/linux-x64 dist/packages
sudo apt install ./dist/packages/nounn_0.2.1_amd64.deb

# Fedora 44
packaging/linux/build-rpm.sh 0.2.1 dist/linux-x64 dist/packages
sudo dnf install ./dist/packages/nounn-0.2.1-1.fc44.x86_64.rpm
```

## Speech models

Every model in [`core/models/models.json`](core/models/models.json) is downloaded over HTTPS with strict size bounds, verified by SHA-256 before extraction, and published atomically.
**Silero VAD** (`644 KB`, MIT) ships bundled to filter silence locally.
Whisper runs on the GPU through Vulkan on Linux and Windows and through Metal on macOS.

| Model | Worker | Compute | Languages | Download | Installed | License |
| --- | --- | --- | --- | ---: | ---: | --- |
| **Whisper Large v3 Turbo** (`q5_0`) | `nounn-whisper` | GPU | Multilingual + Dictionary prompt | 574 MB | 574 MB | MIT |
| **Whisper Small** (`q5_1`) | `nounn-whisper` | GPU | English + Dictionary prompt | 190 MB | 190 MB | MIT |
| **Whisper Base** (`q5_1`) | `nounn-whisper` | GPU | English + Dictionary prompt | 60 MB | 60 MB | MIT |
| **NVIDIA Parakeet TDT v3** (`int8`) | `nounn-asr` | Static ONNX CPU | 25 European languages | 488 MB | 672 MB | CC-BY-4.0 |
| **NVIDIA Parakeet TDT v2** (`int8`) | `nounn-asr` | Static ONNX CPU | English | 482 MB | 661 MB | CC-BY-4.0 |
| **Qwen3-ASR 0.6B** (`int8`) | `nounn-qwen-asr` | ONNX CPU | Multilingual | 879 MB | 987 MB | Apache-2.0 |
| **Moonshine Tiny English** (`v2`) | `nounn-asr` | Static ONNX CPU | English | 30 MB | 44 MB | MIT |

## How it runs

The desktop program talks to the window and speech workers over length-prefixed binary pipes.
Each frame starts with a little-endian 32-bit length and an 8-bit tag.

| Program | Job | Lifetime |
| --- | --- | --- |
| `nounn` | Microphone, history, tray and text delivery | Resident |
| `nounn-keys` | Supervises the keyboard filter | While exclusive forwarding is enabled |
| `nounn-ui` | Window and pill | Exits after 10 seconds with neither visible |
| `nounn-asr`, `nounn-whisper` or `nounn-qwen-asr` | Runs the selected model | Exits after 60 seconds idle by default |

On a first run, Nounn picks Right Alt if the layout is plain US, the language is English and the desktop allows it.
Otherwise it picks F8.
Layouts that use Right Alt as AltGr get F8, so characters such as `€`, `@` and `₹` keep working.

| Desktop | How a bare Right Alt works |
| --- | --- |
| X11 | Nounn grabs the key directly and needs no extra permissions |
| Wayland | `nounn-keys` forwards the keyboard through `evdev` and `/dev/uinput`, and your user needs access to both |

While `nounn-keys` forwards the keyboard, its filter renews a **500 ms pidfd watchdog lease**.
**Hold both Shift keys and press Escape** to release every keyboard.
On Wayland, choose a portal shortcut such as F8 to avoid exclusive forwarding.

If you enable text polish, Nounn sends the transcript to the address you choose using the system `curl`.
A remote address must use HTTPS and needs an API key.
A model on this computer may use `http://localhost`, `http://127.0.0.1` or `http://[::1]`, and works without a key.
Nounn stores the API key in the desktop keyring or an owner-only file and passes it to `curl` through standard input.
If the request fails or times out after four seconds, Nounn uses the raw transcript.

### Platform support

| Platform | What we have verified |
| --- | --- |
| GNOME Wayland | Tested live on Ubuntu 26.04.1 |
| X11 | Automated tests under Xvfb |
| KDE, Sway and Hyprland | No live verification yet |
| macOS | Built, tested, packaged and started in CI on macOS 15 (Apple Silicon), with Whisper on the GPU through Metal. Nobody has dictated with it yet. |
| Windows | Built, tested, packaged and started in CI on Windows Server (x64). Whisper uses the GPU through Vulkan and falls back to the CPU. CI has no GPU there and transcribes no speech on Windows. Nobody has dictated with it yet. |

**On Wayland, clipboard delivery replaces your clipboard with the transcript.**
Nounn [does not restore the previous contents yet](app/linux/desk.blood#L62).

## Contributing

- **[`PLAN.md`](PLAN.md)** - Complete architecture, wire protocol, process model, and OS findings.
- **[`BLOOD_CHEATSHEET.md`](BLOOD_CHEATSHEET.md)** - Blood `0.0.28` syntax, linear types, and standard library guide.
- **[`TASK_CARDS.md`](TASK_CARDS.md)** - Modular vertical work orders with strict ownership boundaries and `<= 400` line file caps.
- **[`CONTRACTS.md`](CONTRACTS.md)** & **`contracts.lock`** - Frozen cross-layer wire types and C ABI hashes.
- **[`docs/brand/BRAND.md`](docs/brand/BRAND.md)** - Logo, color, type and words.

Run the full local gate (contracts hash check, vertical boundary check, `blood check`, `blood lint`, `blood test`, and ASan C tests) before opening a PR.

```sh
python3 tools/gate
# Or target a single package:
python3 tools/gate core/text
```

## Security and code signing

- **[Code signing policy](CODE_SIGNING.md)** - What gets signed on Windows, who approves it, privacy, and how to check a download.
- **[Security policy](SECURITY.md)** - How to report a vulnerability in private.

## Acknowledgments and licenses

Nounn is distributed under the **[MIT License](LICENSE)**.
No AGPL or GPL source is copied, translated, or linked.
Full provenance, upstream versions, and SHA-256 digests live in [`THIRD_PARTY.md`](THIRD_PARTY.md).

- **[Handy](https://github.com/cjpais/Handy)** (MIT) - inspiration for isolated inference workers, recording-while-loading, compact HUD, and timed model unload.
- **[OpenWhispr](https://github.com/OpenWhispr/openwhispr)** (MIT) - inspiration for dictionary, history, permission recovery, and model registry ergonomics.
- **[whisper.cpp](https://github.com/ggml-org/whisper.cpp)** (MIT) - Whisper inference on Vulkan and Metal.
- **[sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx)** (Apache-2.0) - static ONNX Runtime speech recognition and int8 model conversions.
- **[miniaudio](https://github.com/mackron/miniaudio)** (MIT-0) - zero-dependency cross-platform audio capture.
- **[NVIDIA Parakeet TDT](https://huggingface.co/nvidia/parakeet-tdt-0.6b-v3)** (CC-BY-4.0), **[Qwen3-ASR](https://huggingface.co/Qwen/Qwen3-ASR-0.6B)** (Apache-2.0), **[Moonshine Tiny English](https://huggingface.co/UsefulSensors/moonshine-tiny)** (MIT), and **[Silero VAD](https://github.com/snakers4/silero-vad)** (MIT).
- **[Blood](https://github.com/anomalyco/blood)** (`0.0.28`, MIT) - native language, `wgpu` UI framework, `bsqlite`, and WebAssembly toolchain.
