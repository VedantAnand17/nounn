# Nounn - master plan

Local push-to-talk dictation: hold a key, speak, and the text lands in the focused app.

| | |
|---|---|
| Name | `Nounn`, or `nounn` in commands, packages and paths |
| License | MIT |
| Language | Blood, pinned to `0.0.25` (tag commit `427981f4`) |
| First target | Ubuntu 26.04, GNOME Wayland |
| Companion files | [BLOOD_CHEATSHEET.md](BLOOD_CHEATSHEET.md) for syntax, [TASK_CARDS.md](TASK_CARDS.md) for work orders |

**Evidence labels.** *Run here* means it was compiled or executed on this machine with Blood 0.0.25 while writing this plan.
*Reported* means one of the three research reports verified it.
*Unverified* means general knowledge, and a spike card must confirm it.

---

## 1. What we port, and what we never copy

| Source | License | Take | Leave out |
|---|---|---|---|
| [cjpais/Handy](https://github.com/cjpais/Handy/tree/cbde284ecdd9c157a9fea81ee7459b4967f9d840) | MIT | Shortcut state machine, isolated inference worker, recording while the model loads, compact pill, timed unload, transactional paste | Tauri and WebView, overlapping settings, engine migrations |
| [OpenWhispr/openwhispr](https://github.com/OpenWhispr/openwhispr/tree/2de8469db82c9fe6705e88946a08f7d62a67f137) | MIT | Guided mic demo, permission recovery, dictionary, history, model registry shape, per-platform paste fallback | Electron, accounts, meetings, agents, calendar, cloud sync |

**License boundary**

- No AGPL or GPL source is copied, translated or used as a reference while coding.
- Calling an installed program such as `ydotool` or `wtype` as a separate process is allowed.
  Linking or vendoring it is not.
- `THIRD_PARTY.md` lists every vendored or linked item with its license, version and SHA-256.

| Dependency | License | Obligation |
|---|---|---|
| NVIDIA Parakeet TDT [v2](https://huggingface.co/nvidia/parakeet-tdt-0.6b-v2), [v3](https://huggingface.co/nvidia/parakeet-tdt-0.6b-v3) | [CC-BY-4.0](https://creativecommons.org/licenses/by/4.0/) | Credit NVIDIA, link the originals and license, and identify [sherpa-onnx's int8 ONNX conversion](https://github.com/k2-fsa/sherpa-onnx/releases/tag/asr-models) and any further changes in About and `THIRD_PARTY.md` |
| [Silero VAD](https://github.com/snakers4/silero-vad) | MIT | Include copyright and license with the bundled model |
| Blood and linked runtime | Release licenses | Include `LICENSE`, `THIRD-PARTY-NOTICES.md` and `UNICODE-LICENSE.txt` from the pinned distribution |
| Transitive native dependencies | Per component | Audit link inputs and ship applicable notices for ONNX Runtime, Kaldi/FST, SQLite, wgpu-native, libarchive, bzip2 and other linked libraries |
| Moonshine Tiny **English** weights | MIT | Ship the notice. Other Moonshine languages are non-commercial: do not list them. |
| Whisper weights, whisper.cpp | MIT | Ship the notice |
| sherpa-onnx | Apache-2.0 | Ship license and notice |
| miniaudio | MIT-0 | None, credit anyway |

---

## 2. Process and memory architecture

```text
 nounn  (resident, no renderer linked)
 ┌──────────────────────────────────────────┐
 │ std.sys.Poll loop: hotkey, tray, socket  │
 │ Engine.step ─▶ [Action]                  │
 │ mic: C audio thread ─▶ SPSC ring         │
 │ inject, history, models, settings        │
 └───────┬──────────────────────────┬───────┘
         │ frames on pipes          │ frames on pipes
         ▼                          ▼
 nounn-asr  (disposable)    nounn-ui  (on demand)
 ┌──────────────────────┐   ┌──────────────────────┐
 │ sherpa-onnx, static  │   │ ui.app.Runner, wgpu  │
 │ VAD + one recognizer │   │ pill, main window    │
 │ exits after 60 s idle│   │ exits when not needed│
 └──────────────────────┘   └──────────────────────┘
```

### Why three processes

Measured *here* on a Ryzen 7 6800H, dev builds, offscreen pill surface:

| Process state | RSS |
|---|---:|
| Blood program blocked in `std.sys.Poll.wait`, no UI linked | **1 MiB** |
| `ui.app.Runner` with the pill open | 134 MiB |
| Same process after its last window closed | **110 MiB** |

Closing the window is not enough, so the renderer needs its own process.
A second reason, read from the v0.0.25 source: on Linux a `Runner` with zero windows sleeps in `poll(NULL, 0, t)`.
No descriptor can wake it, and a declared `Shell.fd` drops to 4 ms polling.

| Process | Lives | Ends by | Memory |
|---|---|---|---|
| `nounn` | Login to quit | User | Target 30 MiB or less. The full process is not measured yet: card A1 measures it. |
| `nounn-asr` | First key press to 60 s idle | Exit. Cancel and hang recovery are a kill. | Moonshine: 157 MiB peak, *run here*. Parakeet: 0.9-1.8 GiB estimate. |
| `nounn-ui` | While a pill or window is needed, plus 10 s | Exit | 134 MiB, plus wgpu's default 128 MiB device and 64 MiB host-visible blocks |

First pill turn took **221 ms** in that probe.
Start `nounn-ui` on key down, in parallel with the mic and `nounn-asr`.

### Idle behaviour of `nounn`

| State | Poll timeout |
|---|---|
| Recording, loading or any other active session | At most 15 ms |
| `nounn-ui` alive (including settings and grace period), pending pipe I/O, download, verification, injection/restore or polish | At most 25 ms |
| Only a ready, idle ASR worker remains | Time remaining to its 60 s unload |
| No work, children or timers | `.None` until a descriptor fires |

Take the minimum across these rows and all outstanding deadlines.
`std.sys.IoChild` exposes no pipe fd.
On each tick drain stdout and stderr fairly with zero-timeout reads, treating timeout as no data and EOF as closure.
Use `write_some` with an offset into the current frame, retrying the suffix on a later tick after a short write or `WouldBlock`.
Use the same discipline for child-side pipes, with a dedicated I/O worker wherever a platform call may wait.
Never block the capture loop on a pipe, process exit or model load.

Queue PCM in `nounn` from key down until the matching Ready, then send FIFO in chunks of at most 4,096 samples.
Limit unsent PCM to 480,000 samples (30 s at 16 kHz), including a partially sent chunk.
Reserve room for Finish after all PCM, even if key up came before Ready.
On overflow, ring drops, 30 s load timeout or broken ASR pipe, stop capture, kill and reap, fail the session visibly and discard its audio.
Keep at most 32 control frames per direction per child, including the in-flight frame.
Coalesce only unsent level updates and unsolicited snapshots for the same session.
On saturation stop accepting new commands, surface Busy and close a stalled peer if a required reply cannot queue.
An accepted cancellation purges queued session data and aborts the worker if it could still process that session.
Never splice a new frame into a partially written one.
Finish a pending UI frame before sending its replacement or close the pipe.

### Session flow

```text
Idle ─KeyDown▶ Arming ─MicReady▶ Recording ─KeyUp▶ Transcribing
  ▲              │KeyUp                               │      │polish on
  │◀─────────────┘            polish off ┌────────────┘      ▼
  └──────Injected────────── Injecting ◀──┴────────── PostProcessing
        pre-commit Cancel or fatal failure ▶ Idle   (polish failure uses raw text)
```

Rules that never bend:

1. Ignore old `session_id` values.
   `Injector.start` queues one operation, `poll` advances it and `cancel` succeeds only before the first irreversible typing or paste dispatch.
   Serialize that cutoff with cancellation.
   A successful cancel prevents delivery.
   A later request leaves delivery and cleanup running.
   Restore saved clipboard data only while still owning the same generation, including on early cancellation.
2. Each `StartMic` has exactly one `StopMic`.
3. Unload a retained model once after 60 s of idle time.
   A cancelled load is killed and reaped immediately.
4. If polish fails or times out, the raw transcript is injected.
5. No detected speech means no transcription and no paste.
6. If typing or pasting fails, retain history and leave the transcript on the clipboard if possible.
   Report clipboard failure explicitly and never overwrite a newer user copy.

### Pipe frames

`u32` little-endian payload length, `u8` tag, payload.
Reject payloads over 1,048,576 bytes before appending or narrowing a length on send and before allocation on receive.
Reject unknown tags, malformed lengths, invalid UTF-8 and invalid field values.
All binary numbers are little-endian.
Allocate a fresh nonzero `session_id: u64` per recording and send Warm even on reuse.
Only the current worker generation and current, uncancelled session can advance a matching phase.
Drop stale replies, level updates and cancellations without side effects.

| Direction | Tag | Payload |
|---|---:|---|
| nounn to asr | 1 Warm | JSON {session_id:u64, backend:Backend, dir:str, threads:u32} |
| | 2 Pcm | session_id:u64, then finite f32 samples at 16 kHz mono |
| | 3 Finish | session_id:u64 |
| asr to nounn | 16 Ready | session_id:u64 |
| | 17 Speech | session_id:u64, active:u8 (0 or 1) |
| | 18 Text | session_id:u64, remaining bytes UTF-8, possibly empty |
| | 19 Failed | session_id:u64, code:i32 |
| nounn to ui | 32 Pill | JSON {session_id:u64, face:Face, level:f32} |
| | 33 OpenMain | JSON {tab:Tab} |
| | 34 Snapshot | JSON Snapshot |
| | 35 Reply | JSON Reply |
| ui to nounn | 48 Cancel | session_id:u64 |
| | 49 Command | JSON Command |

#### Frozen UI schema

These are wire types, independent of Blood syntax.
Use UTF-8 JSON objects, exact case-sensitive strings for symbols, arrays for lists, integer JSON numbers for IDs and explicit null for absent values.
Reject duplicate, missing and extra fields.
Never serialize API keys, filesystem paths supplied by the UI or arbitrary SQL.
F1 owns typed codecs and round-trip fixtures for each variant.

| Type | Fields or allowed values |
|---|---|
| Backend, Face, Tab | Parakeet / Moonshine / Whisper, Hidden / Listening / Working / Error, Settings / Models / History / Dictionary / Permissions respectively |
| Pill | Level finite in [0,1], Hidden clears all bars and closes only the matching session |
| Settings | chord:str, mode:Hold/Toggle/Lock, device_id:str, unload_ms:u64 or null (never), polish:bool, paste:CtrlV/CtrlShiftV/ShiftInsert, active_model:str or null |
| Device, PermissionRow | {id:str,name:str,default:bool}, {kind:Microphone/InputMonitoring/Accessibility,state:Granted/Denied/Unknown/NotNeeded} |
| Progress | received:u64, total:u64 from the trusted catalog, received <= total |
| ModelState | id:str, name:str, backend:Backend, license:str, installed_bytes:u64, state:Absent/Partial/Downloading/Verifying/Installed/Failed, progress:Progress or null, error:i32 or null |
| HistoryRow | id:i64, at_ms:i64, raw:str, final:str, app:str, model:str, ms:i64 |
| Cursor, Rule | {at_ms:i64,id:i64}, {id:i64,from_text:str,to_text:str,enabled:bool} |
| Snapshot | revision:u64, settings:Settings, devices:Device[], permissions:PermissionRow[], models:ModelState[], history:HistoryRow[], next:Cursor or null, rules:Rule[] |
| Command | command_id:u64, action:ActionName, args:object as below |
| Reply | command_id:u64, error:null on success or {code:Invalid/Busy/Denied/Unavailable/TooLarge/Failed,message:str} with safe display text |

| ActionName | Exact args |
|---|---|
| SetSettings | {settings:Settings} |
| Download, CancelDownload, DeleteModel, Activate | {id:str} |
| ListHistory | {before:Cursor or null,limit:u32} |
| CopyHistory, DeleteHistory, DeleteRule | {id:i64} |
| SaveRule | {rule:Rule} with id 0 for insert |
| OpenPermission | {kind:Microphone/InputMonitoring/Accessibility} |

Use strictly increasing nonzero command IDs per UI connection.
The separate Cancel frame targets the session shown by the pill and requires no command ID.
Show Hidden only after the resident accepts cancellation or finishes the session.
Reject repeats without executing, correlate one Reply per accepted command and discard unknown or old-connection replies.
A successful mutation or page request sends its updated Snapshot before Reply.
Serialize page requests and discard stale revisions.
Bound page size by both rows and encoded bytes, returning TooLarge if even one row cannot fit.
Send progress snapshots during transfer, preserve received bytes on cancellation and expose an error code only for Failed.
V0.1 rejects Lock, polish, custom unload times, dictionary mutations and Whisper actions even if requested directly.

`nounn` is the only process that opens the database.

---

## 3. Features

| Area | V0.1 Core MVP | V0.2 Wispr-class polish | V0.3 Power |
|---|---|---|---|
| Activation | Hold, toggle, Escape cancels | Double-tap lock | Per-app shortcuts |
| Recognition | Parakeet v3 and v2, Moonshine Tiny English, Silero VAD | Whisper as a second worker | Per-app model |
| Models | Download, verify, cancel, resume, delete | Manual import | Signed remote catalog |
| Feedback | Tray states and notification. Pill where layer-shell or X11 allows it. | GNOME extension pill, timer, sounds | Live preview |
| Output | Paste, type, clipboard fallback, clipboard restore | Terminal paste setting, per-app delivery | Voice commands |
| Vocabulary | | Dictionary, replacements, Whisper prompts | Per-app vocabulary |
| History | Local, copy, delete | Search, retention | Export |
| Cleanup | | Your-key OpenAI-compatible endpoint, off by default, 4 s timeout | Per-app prompts |
| Memory | 60 s unload | Configurable: now, 60 s, 5 min, never | Memory-pressure eviction |
| Web | | | Wasm demo with scripted data |

V0.2 code may land early behind a disabled feature gate, including C6.

---

## 4. Flat C bridge: `voice_bridge.h`

The earlier bridge passed three binding tests and an ASan run against a stub.
The planned decode ABI below adds the input rate.
Rebuild both sides and rerun the binding and sherpa tests in N2.

```c
#ifndef VOICE_BRIDGE_H
#define VOICE_BRIDGE_H
#include <stddef.h>
#include <stdint.h>

#define VX_ABI_VERSION 1u
enum {
    VX_OK = 0, VX_E_DENIED = -1, VX_E_UNSUPPORTED = -2, VX_E_LOST = -3, VX_E_ARG = -4,
    VX_E_STATE = -5, VX_E_MODEL = -6, VX_E_INFER = -7, VX_E_NOMEM = -8
};
enum { VX_PARAKEET = 1, VX_MOONSHINE = 2, VX_WHISPER = 3 };

/* Rules: C never calls Blood. Handles are opaque; 0 is never valid; close(0) is a no-op.
 * Text is UTF-8 pointer plus length, never NUL-terminated. C keeps no pointer after return.
 * Text getters return the full byte length and copy min(len, cap), so a short buffer is visible. */
uint32_t vx_abi_version(void);

/* mic half: voice_mic.c, linked into `nounn` only */
int64_t  vx_mic_devices(uint8_t *out, size_t cap);            /* JSON [{id,name,default}] */
int32_t  vx_mic_open(const uint8_t *dev, size_t dev_len, uint64_t *out); /* "" = default */
int64_t  vx_mic_read(uint64_t mic, float *out, size_t cap);   /* never blocks; samples or VX_E_ */
uint64_t vx_mic_dropped(uint64_t mic);                        /* overflow is counted */
void     vx_mic_close(uint64_t mic);
uint64_t vx_test_push(uint64_t mic, const float *in, size_t n); /* what the audio callback does */

/* asr half: voice_asr.c, linked into `nounn-asr` only; calls may block */
int32_t  vx_asr_open(int32_t backend, const uint8_t *dir, size_t dir_len, int32_t threads, uint64_t *out);
int32_t  vx_asr_decode(uint64_t asr, const float *pcm, size_t n, int32_t sample_rate,
                       const uint8_t *lang, size_t lang_len, const uint8_t *prompt, size_t prompt_len);
int64_t  vx_asr_text(uint64_t asr, uint8_t *out, size_t cap);
void     vx_asr_close(uint64_t asr);
int32_t  vx_vad_open(const uint8_t *model, size_t model_len, uint64_t *out);
int32_t  vx_vad_feed(uint64_t vad, const float *pcm, size_t n); /* 1 speech, 0 silence, or VX_E_ */
void     vx_vad_reset(uint64_t vad);
void     vx_vad_close(uint64_t vad);
#endif
```

**Contract**

| Rule | Reason |
|---|---|
| No C-to-Blood callbacks, no function pointers. `boundaries.py` rejects `(*` in this file. | The audio thread must never enter the Blood runtime |
| The miniaudio callback only copies into a lock-free single-producer, single-consumer ring | No locks, allocation or logging on the audio thread |
| Blood polls `vx_mic_read` on the 15 ms tick | Never blocks |
| Ring is 131,072 samples, 8.2 s | Survives a stalled main loop. Overflow is counted by `vx_mic_dropped`. |
| Handles are opaque `u64`, 0 invalid, wrapped in a Blood `linear struct` | A leaked handle is a compile error |
| Strings go in as pointer plus length and come out through caller buffers | No allocator crosses the boundary |
| One recognizer thread, and calls may block | Cancellation is a process kill |

Blood refuses include paths outside a package.
So the header lives twice, in `native/mic/csrc/` and `native/asr/csrc/`, and `contracts.lock` pins both copies to one hash.

### What `pkg/audio` already does

| Need | Use | Do not write |
|---|---|---|
| Audio thread to Blood | **Our C ring** | `audio.Ring` is a plain struct with no atomics: not safe across threads |
| Pre-roll, last 200 ms | `audio.Ring.push_overwrite` | A second ring |
| Pill level | `audio.measure_chunk(pcm).rms` | A C level meter |
| End-of-speech timing | `audio.LiveVadEndpoint`, fed 1.0 or 0.0 from `vx_vad_feed` | A hysteresis state machine |
| WAV fixtures | `audio.decode_wav_mono`, `encode_wav_mono_i16` | A WAV parser |
| Live capture at 16 kHz mono `f32` | Ask miniaudio for that format | A resampler |

**Resampling caution, run here.** The same 24 kHz clip gave a clean transcript through sherpa's resampler.
Through `audio.MonoResampler` it gained a stray leading "1." and trailing "2.", with or without `flush`.
The cause is not known.
Pass 16,000 for live PCM and the actual positive WAV rate after downmix for direct decode.
Feed VAD only 16 kHz mono.
For every successful Finish return exactly one terminal Text, including `Text(session_id, "")` for silence, zero samples or an empty decode.
C7 leaves Transcribing for Idle without polish, history or paste on blank text.

---

## 5. Static linking

Blood refuses `$ORIGIN` in Linux `ld_flags`, so a private `.so` beside the binary cannot be found.
Linking sherpa-onnx statically into `nounn-asr` avoids the problem.

*Run here:* Blood built one 31.7 MB `nounn-asr` with no sherpa or ONNX `.so`.
It transcribed a 3.85 s clip in 0.50 s wall time at 157 MiB peak RSS, with Moonshine Tiny on 4 CPU threads.

```blood
linux: Link {
    lib_dirs: ["lib"]
    libs: [
        "sherpa-onnx-c-api", "sherpa-onnx-core", "kaldi-decoder-core", "kaldi-hmm-gmm-core"
        "kaldi-native-io-core", "sherpa-onnx-fstngram", "sherpa-onnx-fstlookahead"
        "sherpa-onnx-kaldifst-core", "sherpa-onnx-fstfar", "sherpa-onnx-fst"
        "kaldi-native-fbank-core", "kissfft-float", "ssentencepiece_core", "utf8proc"
        "onnxruntime", "stdc++", "m", "dl", "pthread"
    ]
}
```

`ssentencepiece_core` with a double `s` is correct: that is the archive's real name.

Pinned [sherpa-onnx v2.0.4](https://github.com/k2-fsa/sherpa-onnx/releases/tag/v2.0.4) archives, digests from the GitHub API:

| Target | Archive | SHA-256 |
|---|---|---|
| Linux x64 | `sherpa-onnx-v2.0.4-linux-x64-static-lib.tar.bz2` | `26b2dcc7d07885bf3d0662c656bd6f8bdd24f83dad024fead68b1571aba052ed` |
| Linux arm64 | `sherpa-onnx-v2.0.4-linux-aarch64-static-lib.tar.bz2` | `c0bf26fb6bee71201992fed8b331d5788041f95c5a38697f10d4926787502916` |
| macOS arm64 | `sherpa-onnx-v2.0.4-osx-arm64-static-lib.tar.bz2` | `9ad41dac6b0dec78a6750a494eb596c9eadce91e0f232bfe1b361b1ced7cd25e` |
| Windows x64 | `sherpa-onnx-v2.0.4-win-x64-static-MD-Release-lib.tar.bz2` | `c9afb449c896c823fe29fb46d1a7e05fb064258547b3496ad227fad9f8ddaf07` |

Only the Linux x64 archive was linked.
The archives carry no headers: fetch `sherpa-onnx/c-api/c-api.h` from the same tag.
Validate all downloads before use.
Missing pins, download errors or checksum failures stop the build before installation, extraction or execution.
Discard suspect files, including corrupt cached copies.

| Source | SHA-256 |
|---|---|
| [sherpa v2.0.4 c-api.h](https://raw.githubusercontent.com/k2-fsa/sherpa-onnx/v2.0.4/sherpa-onnx/c-api/c-api.h) | `584fab7e0a2e5efc2655fcf181f5949bf2fb506fbec0994c042cdf57b3ed277b` |
| [miniaudio 0.11.26 miniaudio.h](https://raw.githubusercontent.com/mackron/miniaudio/0.11.26/miniaudio.h) | `6b376c7fbb1352ba1e0e432ab66069b335ea9405e45cb6c30b97ef0f3c9c3e0e` |
| [Blood v0.0.25 installer](https://raw.githubusercontent.com/anomalyco/blood/v0.0.25/tools/install/install.sh) | `274a4dcb8b763c0f565110f77aa764f26b1d46dd071cbed569ecf195ede8adb3` |

Other pins: miniaudio `0.11.26`, whisper.cpp `v1.9.6` (V0.2, its own worker, so ggml symbols never meet sherpa's).

### Recognizer settings

Zero every sherpa config struct before setting fields.

| Backend | Fields |
|---|---|
| Parakeet | `transducer.{encoder,decoder,joiner}`, `tokens`, `model_type = "nemo_transducer"`, `decoding_method = "greedy_search"`, `provider = "cpu"`, 4 threads |
| Moonshine v2 | `moonshine.encoder = encoder_model.ort`, `moonshine.merged_decoder = decoder_model_merged.ort`, `tokens` |
| Silero VAD | 16 kHz, window 512, threshold 0.5, min speech 0.15 s, min silence 0.4 s, max speech 20 s, 1 thread |

---

## 6. Model catalog

All sizes and hashes below were matched against the GitHub and Hugging Face APIs while writing this plan.

| Model | Release | Download bytes | Installed | RAM |
|---|---|---:|---:|---:|
| Silero VAD | V0.1, bundled | 643,854 | same | 32 MiB, reported |
| Parakeet TDT v3 int8, 25 languages | V0.1 | 488,140,948 | ~680 MB | 0.9-1.8 GiB, estimate |
| Parakeet TDT v2 int8, English | V0.1 | 482,423,982 | ~650 MB | 0.9-1.8 GiB, estimate |
| Moonshine Tiny English v2 | V0.1 | 29,858,559 | 44.2 MB | 157 MiB, run here |
| Whisper base.en q5_1 | V0.2 | 59,721,011 | same | 200-400 MiB, estimate |
| Whisper small.en q5_1 | V0.2 | 190,098,681 | same | 400-750 MiB, estimate |
| Whisper large-v3-turbo q5_0 | V0.2 | 574,041,195 | same | 1-2 GiB, estimate |
| Qwen3-ASR 0.6B int8 | V0.2 | 878,702,423 | 987 MB | 1.4 GiB peak, run here |

Whisper publishes `base.en` and `small.en` as **q5_1**. Only `large-v3-turbo` is q5_0.

### `core/models/models.json`

*Run here:* this file decodes into the Blood types in card C5.
Silero is bundled with the app, pinned by `tools/fetch-native`.

```json
{
  "schema_version": 1,
  "models": [
    {
      "id": "parakeet-tdt-0.6b-v3-int8", "name": "Parakeet v3", "backend": "parakeet",
      "license": "CC-BY-4.0", "languages": "25 European languages", "installed_bytes": 680000000,
      "archive_root": "sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8",
      "files": ["encoder.int8.onnx", "decoder.int8.onnx", "joiner.int8.onnx", "tokens.txt"],
      "download": {
        "url": "https://github.com/k2-fsa/sherpa-onnx/releases/download/asr-models/sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8.tar.bz2",
        "bytes": 488140948, "format": "tar.bz2",
        "sha256": "45894326b0394a80b928be7f80dad937e94275acd0ebbd8de356c95f4d539f9d"
      }
    },
    {
      "id": "parakeet-tdt-0.6b-v2-int8", "name": "Parakeet v2", "backend": "parakeet",
      "license": "CC-BY-4.0", "languages": "English", "installed_bytes": 650000000,
      "archive_root": "sherpa-onnx-nemo-parakeet-tdt-0.6b-v2-int8",
      "files": ["encoder.int8.onnx", "decoder.int8.onnx", "joiner.int8.onnx", "tokens.txt"],
      "download": {
        "url": "https://github.com/k2-fsa/sherpa-onnx/releases/download/asr-models/sherpa-onnx-nemo-parakeet-tdt-0.6b-v2-int8.tar.bz2",
        "bytes": 482423982, "format": "tar.bz2",
        "sha256": "32138e576b4f074155bb3c51f3a7c242c741948b5fce2c6e670cfbf43ccd4775"
      }
    },
    {
      "id": "moonshine-tiny-en", "name": "Moonshine Tiny", "backend": "moonshine",
      "license": "MIT", "languages": "English", "installed_bytes": 44243206,
      "archive_root": "sherpa-onnx-moonshine-tiny-en-quantized-2026-02-27",
      "files": ["encoder_model.ort", "decoder_model_merged.ort", "tokens.txt"],
      "download": {
        "url": "https://github.com/k2-fsa/sherpa-onnx/releases/download/asr-models/sherpa-onnx-moonshine-tiny-en-quantized-2026-02-27.tar.bz2",
        "bytes": 29858559, "format": "tar.bz2",
        "sha256": "9ec31b342d8fa3240c3b81b8f82e1cf7e3ac467c93ca5a999b741d5887164f8d"
      }
    },
    {
      "id": "whisper-base-en-q5_1", "name": "Whisper base", "backend": "whisper",
      "license": "MIT", "languages": "English", "installed_bytes": 59721011,
      "archive_root": "", "files": ["ggml-base.en-q5_1.bin"],
      "download": {
        "url": "https://huggingface.co/ggerganov/whisper.cpp/resolve/5359861c739e955e79d9a303bcbc70fb988958b1/ggml-base.en-q5_1.bin",
        "bytes": 59721011, "format": "bin",
        "sha256": "4baf70dd0d7c4247ba2b81fafd9c01005ac77c2f9ef064e00dcf195d0e2fdd2f"
      }
    },
    {
      "id": "whisper-small-en-q5_1", "name": "Whisper small", "backend": "whisper",
      "license": "MIT", "languages": "English", "installed_bytes": 190098681,
      "archive_root": "", "files": ["ggml-small.en-q5_1.bin"],
      "download": {
        "url": "https://huggingface.co/ggerganov/whisper.cpp/resolve/5359861c739e955e79d9a303bcbc70fb988958b1/ggml-small.en-q5_1.bin",
        "bytes": 190098681, "format": "bin",
        "sha256": "bfdff4894dcb76bbf647d56263ea2a96645423f1669176f4844a1bf8e478ad30"
      }
    },
    {
      "id": "whisper-large-v3-turbo-q5_0", "name": "Whisper large turbo", "backend": "whisper",
      "license": "MIT", "languages": "Multilingual", "installed_bytes": 574041195,
      "archive_root": "", "files": ["ggml-large-v3-turbo-q5_0.bin"],
      "download": {
        "url": "https://huggingface.co/ggerganov/whisper.cpp/resolve/5359861c739e955e79d9a303bcbc70fb988958b1/ggml-large-v3-turbo-q5_0.bin",
        "bytes": 574041195, "format": "bin",
        "sha256": "394221709cd5ad1f40c46e6031ca61bce88931e6e088c188294c6d5a55ffa7e2"
      }
    }
  ]
}
```

Silero VAD: `silero_vad.onnx` from the same `asr-models` release, SHA-256
`9e2449e1087496d8d4caba907f23e0bd3f78d91fa552479bb9c23ac09cbb1fd6`.

Qwen3-ASR joined for V0.2 as `sherpa-onnx-qwen3-asr-0.6B-int8-2026-03-25.tar.bz2` from the same release, SHA-256
`393f8a14e2f5fb96746aaab342997a40641001fbd5bf9592a080a8329178ee96`.
Its `tokenizer` folder is the only one that an installed model may have.

### Install rules

1. Resolve only trusted catalog IDs under a private model directory and lock per ID.
   V0.1 hides Whisper and rejects its download, activation and loading.
   Treat bundled Silero as an immutable single file with its own pin.
2. Invoke the system client directly with separate arguments.
   For public assets use `curl -q --globoff --fail --location --max-redirs 5 --proto =https --proto-redir =https --max-time 1800 --max-filesize <bytes> --continue-at - --output <id>.part --url <url>`.
   Enforce the byte ceiling independently and require a matching range on resume.
   Restart from zero if ranges are unsupported.
   Keep bounded partials after cancellation or interruption.
3. Close the writer, check the exact byte count and stream SHA-256 before parsing.
   Delete invalid partials on size or digest mismatch.
   Create a fresh private same-filesystem staging directory `<id>.tmp/`.
4. For `tar.bz2` use libarchive's structured streaming API with only tar and bzip2 enabled.
   Inspect decoded entries before writing, including extended names.
   Allow extraction only from the exact root directory and unique regular files named `archive_root/<approved basename>`.
   Reject absolute, drive, backslash, empty, dot and parent components, links of either kind, devices, sparse entries, duplicates and unexpected files.
   Permit a trailing slash only on directory entries.
   F0 inventories pinned upstream extras and freezes explicit skip-only names and decompression limits in a trusted manifest before release.
   Never extract nested paths.
   Skip only validated, exactly allowlisted regular extras and their named directories.
   Bound entry count and actual expanded bytes, including skipped content.
   Write required bytes to exclusive no-follow files using just the approved basename under staging.
   Never apply archive permissions or use a textual listing.
5. For single-file format `bin`, copy the verified bytes to the sole approved basename in staging, retaining the original extension (`.bin` for Whisper, `.onnx` for Silero).
   Require exactly the expected nonempty files at the top level.
6. Close and flush staging, atomically rename the directory to an absent `<id>/`, then remove the partial.
   Only that rename publishes a model.
   On cancellation or crash remove stale staging under the lock and keep valid resumable partials.
7. Delete only inactive, unlocked catalog models.
   Reject bundled, selected, loaded or busy IDs.
   Atomically rename the installed directory to a private tombstone, remove it without following links and clear matching partials.
   Retry interrupted cleanup on startup.

### Authenticated polish

Blood's TLS is unaudited.
Use a separate direct invocation for POST, with `-q` first to disable ambient curl configuration.
Use `curl -q --config - --globoff --proto =https --max-redirs 0 --max-time 4 --max-filesize 1048576 --fail --header "Content-Type: application/json" --data-binary @<private-file> --write-out "%{http_code}" --url <endpoint>`.
Validate HTTPS authority and reject userinfo, control characters including CR/LF/NUL and invalid credentials.
Send only a quoted Authorization header through stdin, escaping backslash and double quote in config values.
Keep keys out of argv, files, diagnostics and logs.
Write the JSON body exclusively to an owner-only temporary file (0600 or equivalent ACL), deleting it on every exit.
Disable redirects and require a successful process exit.
Strip the final three ASCII status digits from stdout before JSON decoding and accept only 2xx.
Enforce a four-second wall deadline and independent streaming caps of 1 MiB response plus three status bytes and 16 KiB diagnostics.
Kill and reap on overflow, cancellation or timeout, returning the raw text on polish failure only if the session is still active.

---

## 7. OS availability

| Tier | Platform | Meaning |
|---|---|---|
| **1** | Linux x64: GNOME, KDE, Hyprland, Sway, X11 | Blocks a release |
| **1** | macOS 15+, Apple Silicon | Blocks a release, after Linux alpha |
| Best effort | macOS Intel | Cross-compile only. Blood has no CI or static libs for it. |
| **2, experimental** | Windows 10/11 x64 | Blood is experimental on Windows through 0.x. `pkg/ui` (Win32, D3D12) was not re-run after the compiler's store rewrite. |

### Implementation matrix

| | Hotkey | Text delivery | Pill | Tray |
|---|---|---|---|---|
| **GNOME Wayland** | GlobalShortcuts portal v1, live here | Clipboard, then `ydotool` paste | **No layer-shell.** Tray and notification. | StatusNotifierItem through the AppIndicator extension Ubuntu enables |
| **KDE Wayland** | GlobalShortcuts portal | Clipboard, then `ydotool` paste | `OverlayHud` on layer-shell | StatusNotifierItem |
| **Hyprland** | Portal, or `bind` to `nounn --start/--stop` | `wtype`, then clipboard paste | `OverlayHud` on layer-shell | StatusNotifierItem in the bar |
| **Sway** | `bindsym` to `nounn --start/--stop`, or evdev | `wtype`, then clipboard paste | `OverlayHud` on layer-shell | StatusNotifierItem in the bar |
| **X11** | `XGrabKey`, detectable auto-repeat | XTest for mapped keys, UTF8_STRING clipboard paste otherwise | `OverlayHud` | StatusNotifierItem |
| **macOS** | Active `CGEventTap`, so the held key does not type. Needs Accessibility. | `NSPasteboard` and Cmd+V, restore if `changeCount` is unchanged | `OverlayHud` (NSPanel) | `NSStatusItem` in a small `.m` |
| **Windows** | `WH_KEYBOARD_LL` on its own thread | `SendInput` Unicode, then clipboard | `OverlayHud` | `Shell_NotifyIcon` |

**Facts that shape this table**

- Blood's Linux hotkey function is a stub that returns 0.
  On macOS and Windows it reports press only, never release.
  All hotkeys are ours.
- `ui.app.Runner` never sets layer-shell anchors, so its HUD is centered.
  Only `ui.Window.open_layer` pins it to the bottom.
  Card U0 settles which loop the pill uses.
- `ui.desktop` returns `Unsupported` on Linux and has no notifications or stored credentials on Windows.
  We use D-Bus and the OS keychain directly.
- evdev lets every program run by that user read all keystrokes.
  It is opt-in, and the settings page says so.
- macOS blocks synthetic paste into secure fields, and Windows blocks it into elevated windows.
  Report `ClipboardOnly`.
- Every Linux desktop also gets `nounn --toggle`, `--start`, `--stop` and `--cancel` over a local socket.
- Compositor and OS API behaviour beyond the live GNOME probe is *unverified* until cards L0, M1 and W0.

### Platform prerequisites

- macOS needs Xcode Command Line Tools 16.3+ and a stable signing identity and bundle ID (proposed `com.vedant.nounn`).
  Add `NSMicrophoneUsageDescription` and the hardened-runtime `com.apple.security.device.audio-input` entitlement to the capturing app.
  Sign nested libraries and helpers first, then the app, verify, notarize and staple.
  Keep AppKit on the main thread and wake its run loop to drain queued hotkey edges.
- Windows needs LLVM/LLD, MSVC C++ Build Tools and the Windows SDK on PATH in an x64 developer shell.
  Enqueue each edge from the hook thread and signal a waitable event for the consumer.
  Both platforms preserve press/release order and synthesize release on device or queue loss.
- Run `python3 tools/gate` on Linux and macOS, `py -3 tools/gate` on Windows.
  The gate uses Python's hashlib and native subprocess argument lists.

### This machine

Verified by Report 1's live probe: Ubuntu 26.04.1, x86-64, GNOME Wayland, Radeon 680M and RTX 3050.

- **Present:** `ydotool` 1.0.4 with its daemon running, `wtype`, `wl-copy`, `xdotool`, writable `/dev/uinput`, membership of `input`, GlobalShortcuts portal v1, CMake, FreeType, Fontconfig, XCB.
- **Missing:** Blood, Clang, LLD, wgpu-native, and the headers below.

```sh
set -eu
sudo apt install clang lld libclang-rt-21-dev libwayland-dev libxkbcommon-dev \
  libharfbuzz-dev libxcb-randr0-dev libdbus-1-dev libarchive-dev libxtst-dev libx11-dev xvfb xauth dbus-daemon

curl -q --proto =https --proto-redir =https --max-time 300 -fLO https://github.com/gfx-rs/wgpu-native/releases/download/v29.0.1.1/wgpu-linux-x86_64-release.zip
echo "95a4d90c071005a98d03eab348beaa6b07e16eb00d1dcdb9f8348f75eb97ec5a  wgpu-linux-x86_64-release.zip" | sha256sum -c -
unzip -q wgpu-linux-x86_64-release.zip -d wgpu
sudo install -d /usr/local/include/webgpu
sudo install -m644 wgpu/include/webgpu/webgpu.h wgpu/include/webgpu/wgpu.h /usr/local/include/webgpu/
sudo install -m755 wgpu/lib/libwgpu_native.so /usr/local/lib/
sudo ldconfig

curl -q --proto =https --max-time 60 -fsS -o blood-install.sh https://raw.githubusercontent.com/anomalyco/blood/v0.0.25/tools/install/install.sh
echo "274a4dcb8b763c0f565110f77aa764f26b1d46dd071cbed569ecf195ede8adb3  blood-install.sh" | sha256sum -c -
sh blood-install.sh --version 0.0.25
export PATH="$HOME/.blood/bin:$PATH"
blood --version   # blood 0.0.25
```

`libclang-rt-21-dev` is for `blood test --asan`.
`libdbus-1-dev` is for the portal and tray cards.
Keep wgpu under `/usr/local`: Blood rejects headers from other custom prefixes in fetched packages.
These install commands were not run, because nothing on the system was changed.

---

## 8. Where the reports disagreed

| Topic | Options | Chosen | Why |
|---|---|---|---|
| Process count | R2: desktop and worker. R3: UI process and `nounn-asr`. | **Three processes** | Measured: 110 MiB stays after the last window closes, and a windowless Runner cannot be woken by a descriptor |
| Mic location | R2: in the worker. R3: in the main process. | **`nounn`** | Capture starts while the model loads and a worker crash leaves the resident process alive |
| C API shape | R2: `vb_*`, `void *`, C-owned strings. R3: `vx_*`, `u64`, caller buffers. | **R3's shape in R2's file name** | No allocator crosses the boundary. R2's device list, prompt and VAD calls are kept. |
| Ring buffer | R2: miniaudio `ma_pcm_rb`. R3: use `pkg/audio`. | **Small C11 atomic ring**, with `pkg/audio` for everything after it | `audio.Ring` has no atomics. The C ring is 20 lines and tested. |
| ASR linking | R2: shared libraries. R3: static. | **Static** | Built and run here. `$ORIGIN` is refused. |
| Whisper | R2: V0.1. R3: second worker in V0.2. | **V0.2 worker** | Keeps ggml and ONNX apart. Moonshine moves up to V0.1, since it shares the sherpa worker. |
| Idle unload | R2: 60 s. R3 spike: 300 s. | **60 s** | Key down warms the model while the user speaks |
| HTTPS | R1, R2: system client. R3: `pkg/http`. | **System `curl`** | Unaudited TLS must not carry API keys |
| VAD tuning | R2: sherpa segmenter. R3: `LiveVadEndpoint`. | **Both, in series** | sherpa rejects noise under 150 ms. `LiveVadEndpoint` has no such filter, so it only times the tail. |
| `caps` | R3 warns `caps: []` is not a sandbox | Agreed, plus review | A function with `needs { std.sys.Fs }` still passes |
| Install list | R1 omits D-Bus and the ASan runtime | **Added both** | Needed by L1, L5 and the gate |
| `String.new` in R3's template | R3's `AGENTS.md` recommends it | **Removed** | Blood 0.0.25 has no `String`. The compiler refuses it. |

R1 is the Blood syntax and host report, R2 the Handy and OpenWhispr blueprint, R3 the cross-OS playbook.

---

## 9. Decisions for you

1. **GNOME pill in v0.1.** Recommended: tray icon and notification first, extension in V0.2.
   GNOME gives apps no way to pin an overlay, and a normal window can steal focus from the target app.
   This is your own desktop, so you will feel it.
2. **First-run model.** Recommended: offer **Parakeet v3** as the default at 488 MB, with **Moonshine Tiny** at 30 MB as the "start now, English only" button.
   The alternative is Moonshine first with a later upgrade prompt.
3. **Apple Developer account.** Needed before any public macOS build. macOS ties permissions to the code signature, so pick one identity before the first test build.

## 10. Not measured yet

Microphone capture on real hardware, Parakeet and Whisper inference, GPU inference, full `nounn` idle memory, any real on-screen window, and everything on macOS and Windows.
