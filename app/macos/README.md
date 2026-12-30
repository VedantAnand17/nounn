# Nounn on macOS

> [!IMPORTANT]
> **Overwrite any older or text-only overlay.**
> If your checkout or installed app shows a plain text pill, delete that overlay code and replace it with the pill described here.
> Do not restyle it, and do not ship it as a placeholder.
>
> These labels are the anti-pattern:
> `"Opening microphone..."`, `"Listening / Release Right Option"`, `"Transcribing..."` and `"Sent to app"`.

This is what the pill looks like while it listens.
It is a red key that is held down, with a pen that writes your voice.

![The listening pill: a red key, a white looping pen line, a black pen, the time and a cancel button](../../fixtures/ui/pill/listening.png)

## Do this first

1. Run `git status` and commit or stash your own work.
   Then pull `main`.
2. Find the old overlay: `git grep -n -e "Opening microphone" -e "Release Right Option" -e "Sent to app" -- ':!*.md'`.
3. Delete its window, its drawing code and its labels.
   Keep working microphone, speech and text delivery code.
4. Show the shared `nounn-ui` pill as described in [Preferred: launch `nounn-ui`](#preferred-launch-nounn-ui).
   Draw it natively only if `nounn-ui` cannot run, and then match [the exact spec](#fallback-draw-the-same-pill-natively).
5. Quit the running app and replace the installed files, or you will keep seeing the old overlay.
6. Go through the [checklist](#before-you-call-it-done).

## What exists today

The [macOS workflow](../../.github/workflows/build-macos.yml) runs the full gate on `macos-15`, then builds, packages, starts and quits the app.
**Nobody has dictated with it on a Mac yet.**
The shortcut, the microphone and pasting need permissions that only a person can give.

| Part | State |
| --- | --- |
| [`app/macos`](.) | The `nounn` program: wiring, first key and file locations |
| [`app/shell`](../shell) | The main loop, settings, history, models and command line that Linux, macOS and Windows share. Its tests pass on all three. |
| [`os/macos/hotkeys`](../../os/macos/hotkeys) | Active event tap for one key. State and binding tests pass on both. |
| [`os/macos/inject`](../../os/macos/inject) | Pasteboard, Cmd+V, then the old pasteboard comes back. Its rules are tested against a fake pasteboard, and on macOS against a private one. |
| [`os/macos/tray`](../../os/macos/tray) | Menu bar icon, notifications and the wait of the main loop. Tested on macOS. |
| [`os/macos/permissions`](../../os/macos/permissions) | Microphone, Input Monitoring and Accessibility. Tested on macOS. |
| [`ui/app`](../../ui/app) (`nounn-ui`) | Linked on macOS, where it lays out the pill. Its window has not been looked at there. |
| [`packaging/macos`](../../packaging/macos) | `Nounn.app`, the `.dmg` and the `.zip`, signed ad hoc. A Developer ID signature and notarization are missing. |

## Install

Nounn needs macOS 15 or later on Apple Silicon.
It is signed ad hoc and not notarized, so macOS blocks the first start.

1. Download the `.dmg` or the `.zip` from the [latest release](https://github.com/VedantAnand17/nounn/releases/latest).
   Open it and drag `Nounn.app` to Applications.
2. Open Nounn, and close the warning with Done.
3. In System Settings, Privacy & Security, scroll down and press Open Anyway.
4. Open Nounn from its menu bar icon, then Settings, Advanced, and allow Accessibility for the shortcut and for pasting.
5. Allow the microphone when macOS asks.

After an update, remove Nounn from the Accessibility list and add it again.
An ad hoc signature changes with every build, so macOS takes the new version for another app.

## Build

You need Xcode 16.3 or later, whose Metal compiler is not in the Command Line Tools.
Xcode 26 downloads it with `xcodebuild -downloadComponent MetalToolchain`.

```sh
blood pkg fetch
python3 tools/fetch-native
python3 os/net/build-native
python3 native/whisper/build-native
python3 tools/boundaries.py
blood check
blood test os/macos app/macos app/shell
blood build nounn.app.macos.main --release -o dist/macos-arm64/nounn
GGML_METAL_PATH_RESOURCES="$PWD/native/whisper/lib" blood test native/whisper --skip-tag model
```

To package the app, follow the `package` job of the workflow.

`nounn-whisper` looks for `default.metallib`, its compiled Metal shaders, in `Contents/Resources`, then beside itself, then in `GGML_METAL_PATH_RESOURCES`.
`tools/gate` sets that variable.

| Where | What |
| --- | --- |
| `~/Library/Application Support/Nounn` | Database, models and command socket |
| `secrets.kv` in that folder | The polish key, readable by its owner only. It is not in the Keychain yet. |
| `Contents/Resources` | Must hold `models.json`, `archive-policy.json`, `silero_vad.onnx` and `default.metallib` |

## Preferred: launch `nounn-ui`

`nounn-ui` is the program in [`ui/app`](../../ui/app).
It draws both the pill and the settings window, so there is nothing to redraw.

```text
nounn (hotkey, microphone, text delivery)
 ├─ stdin  of nounn-ui ◀─ 32 Pill, 33 OpenMain, 34 Snapshot, 35 Reply
 └─ stdout of nounn-ui ─▶ 48 Cancel, 49 Command
```

```sh
blood pkg fetch
blood build nounn.ui.app.main --release -o dist/macos-arm64/nounn-ui
```

Sign `nounn-ui` and the other helpers first and the app last, all with the same identity.

### Frames

The protocol is frozen in [`contracts/wire.blood`](../../contracts/wire.blood) and [`contracts/codec.blood`](../../contracts/codec.blood).
Each frame is a little-endian `u32` payload length, a `u8` tag, then the payload.
The length does not count the five header bytes, and it is at most 1,048,576.

| Tag | Message | To | Payload |
| ---: | --- | --- | --- |
| 32 | `Pill` | `nounn-ui` | `{"session_id":1,"face":"Listening","level":0.5}` |
| 33 | `OpenMain` | `nounn-ui` | `{"tab":"Settings"}` |
| 34 | `Snapshot` | `nounn-ui` | JSON, every field of `Snapshot` in [`contracts/ui.blood`](../../contracts/ui.blood) |
| 35 | `Reply` | `nounn-ui` | `{"command_id":1,"error":null}` |
| 48 | `Cancel` | `nounn` | The session ID as eight bytes, `u64` little-endian. Not JSON. |
| 49 | `Command` | `nounn` | `{"command_id":1,"action":"Download","args":{"id":"..."}}` |

- `face` is `Hidden`, `Listening`, `Working` or `Error`.
  `Starting` and `Done` are not on the wire.
- `level` is 0 to 1.
- Session IDs start at 1 and only grow.
- Send every field, with `null` for an empty option.
  Unknown and missing fields are refused, and `nounn-ui` exits on a frame it cannot read.
- Stdout carries frames only.
  Diagnostics go to stderr.

### One dictation, frame by frame

| When | Send | The pill shows |
| --- | --- | --- |
| Key down, before the microphone opens | `Listening`, level `0` | Starting |
| The first samples arrive, then on every change | `Listening`, level `max(meter, 0.01)` | Listening |
| Key up | `Working`, level `0` | Transcribing |
| The text is delivered and saved | `Snapshot` with the new history row, **then** `Hidden` | Done |
| Cancelled, or nothing was said | `Hidden` | Fades out in 180 ms |
| Something failed | `Error`, then `Hidden` after 1,500 ms | Could not transcribe |

**Keep the 0.01 floor.**
Level 0 means that the microphone is still starting.
With a quiet microphone the pill would stay on Starting for the whole recording.
`LIVE = 0.01` in [`core/session/capture.blood`](../../core/session/capture.blood) prevents that, and [`display.blood`](../../core/session/display.blood) applies it.

**Done needs proof.**
`nounn-ui` draws Done only if a snapshot with a higher history ID arrives while the pill says Transcribing.
It must also have received an earlier snapshot to compare with, so send one right after it starts.

`nounn-ui` exits by itself after 10 seconds with nothing on screen.
Start it again for the next session.

### Fonts

Ship all three files from [`ui/fonts`](../../ui/fonts): `FamiljenGrotesk-Regular.ttf`, `FamiljenGrotesk-SemiBold.ttf` and `FamiljenGrotesk-Bold.ttf`.
Include [their license](../../docs/licenses/familjen-grotesk.txt).

```text
Nounn.app/Contents/
├─ MacOS/              nounn, nounn-ui and the speech workers
└─ Resources/          models.json, archive-policy.json and silero_vad.onnx
   └─ fonts/           the three .ttf files
```

`nounn-ui` looks in `Contents/Resources/fonts` by itself, so this layout needs no setup.
If `NOUNN_DATA_DIR` is set, its `fonts` folder comes first.

`nounn-ui` uses the first folder that has all three.
Without them it falls back to the system font, which is wrong.

### The settings window

Send `OpenMain` and `nounn-ui` opens the real window.
Do not build another one.

| | |
| --- | --- |
| Size | 760×520, at least 560×400 |
| Left side | Five keys: General, Models, Dictionary, History, Advanced |
| The open page | Its key is down and red, `#d83a12` over `#8f2309` |
| The other keys | `#f7f7f5` over `#a9a8a3`, on a `#d9d9d5` panel |
| Page | A `#f7f7f5` sheet with 10 px corners |
| Bottom left | A black `#171615` display with the state and the key to hold |

On the wire the five tabs are `Settings`, `Models`, `Dictionary`, `History` and `Permissions`.
The window's code is in [`ui/main/main.blood`](../../ui/main/main.blood), [`theme.blood`](../../ui/main/theme.blood) and [`settings.blood`](../../ui/main/settings.blood).

## Fallback: draw the same pill natively

Use this only if `nounn-ui` cannot run.
Use Core Graphics, Metal or `CALayer`.
The result must match `nounn-ui` one to one.

| Reference | Use it for |
| --- | --- |
| [`ui/pill/pill.blood`](../../ui/pill/pill.blood) | Colors, layers, layout, labels |
| [`ui/pill/pen.blood`](../../ui/pill/pen.blood) | The pen, its ink and the two small words |
| [`ui/pill/motion.blood`](../../ui/pill/motion.blood) | Springs, smoothing and every duration |
| [`site/index.html`](../../site/index.html) | A running JavaScript version: `hand`, `writeVoice` and `writeNote` |

**The Blood files win.**
The site shares the pen math, but approximates the rest in CSS.
Its text size, gaps, dots, return arrow, shadow and glow differ from the numbers below.

All lengths are logical pixels with y pointing down.
All times are milliseconds.
Mix colors in sRGB, without converting to linear light.

### Colors

| Name | Hex | Job |
| --- | --- | --- |
| `INK` | `#1c1a19` | Text and the pen |
| `PAPER` | `#ffffff` | Ink, time and × on the red key |
| `KEY` | `#f1f1ee` | Top of the grey key |
| `KEY_SIDE` | `#a9a8a3` | Side of the grey key |
| `SIGNAL` | `#d83a12` | Top of the red key |
| `SIGNAL_SIDE` | `#8f2309` | Side of the red key |
| `GLOW` | `#ff4a1c` | Light around the red key |
| `FAULT` | `#f2b417` | Top of the yellow key |
| `FAULT_SIDE` | `#9c6f04` | Side of the yellow key |

### Window

| | |
| --- | --- |
| Pill node | 220×40, always. Only the painted key inside it changes width. |
| Halo | 28 pt on every side for the shadow and glow, so the window is 276×96 |
| Position | The node is centered on the screen, with its bottom 48 pt above the Dock |
| Screen | The one with the pointer |
| Class | `NSPanel` |
| Style mask | `NSWindowStyleMaskBorderless` with `NSWindowStyleMaskNonactivatingPanel` (`.nonactivatingPanel` in Swift) |
| Level | `NSStatusWindowLevel` |
| Collection behavior | Can join all spaces, full screen auxiliary, stationary, ignores cycle |

- Return `NO` from `canBecomeKeyWindow`, and show it with `orderFrontRegardless`.
  It must never take the keyboard.
- Set `opaque = NO`, a clear background, `hasShadow = NO` and `hidesOnDeactivate = NO`.
  The shadow is part of the drawing.
- Center on `frame` and take the bottom from `visibleFrame`, so a Dock at the side does not move the center.
  AppKit's y points up, so the window's origin is at `visibleFrame.origin.y + 20`.
- Draw at the screen's `backingScaleFactor`.
- Clicks in the halo must reach the app below.
  Set `ignoresMouseEvents = YES` on the panel that paints, and put a small non-activating panel over the × to take its clicks.

The shared `nounn-ui` already uses such a panel with this level.
It takes the mouse so that × works, and its halo has not been tested for click-through.

### The key

`down`, `lit` and `fault` run from 0 to 1.
`w` is the animated width and `drop = 3 * down`.
Paint these from back to front, each centered across the 220×40 node.

| Layer | Width | Top | Height | Radius | Fill |
| --- | --- | --- | --- | --- | --- |
| Shadow, 10 layers | `w + 2*out` | `-out` | `44 + 2*out` | `11 + out` | Black, alpha `0.055 * near²` |
| Glow, 14 layers | `w + 2*out` | `drop - out` | `40 - drop + 2*out` | `11 + out` | `GLOW`, alpha `0.2 * glow * near²` |
| Edge | `w + 2` | `drop - 1` | `42 - drop` | 12 | `INK`, alpha 0.16 |
| Side | `w` | `drop` | `40 - drop` | 11 | Side color |
| Top | `w` | `drop` | 35 | 11 | Top color, 1 px `PAPER` border at alpha `0.75 * (1 - lit)` |

- For layer `i` of `n`, counted from 0, `near = (i + 1) / n`.
- Shadow: `out = (18 - 8*down) * (1 - near)`.
- Glow: `glow = lit * min(1, energy * 1.6)` and `out = (10 + 16*glow) * (1 - near)`.
  Skip it when `glow <= 0.01`.
- Top color: mix `KEY` to `SIGNAL` by `lit`, then to `FAULT` by `fault`.
  The side color does the same with the three side colors.

A raised key shows 5 px of its side.
A key that is down shows 2 px.
The content moves down with the top, by `drop`.

### Motion

Limit a late frame to 100 ms and step the springs by at most 4 ms.
In the formulas `s` is the step in seconds.

| What | How |
| --- | --- |
| Width | Spring, ω = 23, ζ = 0.78: `v += (23² * (target - w) - 2*0.78*23*v) * s`, then `w += v * s` |
| Key down | Linear, 0 to 1 in 75 ms |
| Key up | Spring, ω = 34: `v += (-34² * down - 34*v) * s`, then `down += v * s`. It overshoots a little. |
| Red | `lit` follows its target with τ = 40 ms |
| Yellow | `fault` follows its target with τ = 30 ms |
| Arrival | Opacity over 90 ms, ease-out cubic. Scale is `0.94 + 0.06 * opacity`. |
| New content | Fades in over 140 ms, ease-out cubic, once the key is wide enough to hold it |

"Follows with τ" means `x += (target - x) * (1 - exp(-dt / τ))`.
Ease-out cubic is `1 - (1 - t)³`.
The first frame starts at its target width, red and yellow without animating.

**Loudness.**
Keep the last 24 levels.
Smooth the newest 12 into `wave`, newest first:

- `target[d] = level[d] * (1 - 0.72 * (d / 12)²)`, or 0 when not listening.
- Rise with τ = 35 ms and fall with τ = 150 ms.
- `energy = min(1, sum(wave) / 5)` drives the glow.
- `loud = sqrt(min(1, (wave[0] + ... + wave[4]) / 4))` drives the pen.
  The sum has five terms and the divisor is 4.

### The five faces

Text is Familjen Grotesk SemiBold, 14 px, `INK`.
Content is centered with 10 px gaps.

| Face | Width | Key | Content, left to right |
| --- | ---: | --- | --- |
| **Starting** | 148 | Grey, down | `Starting`, three dots, × |
| **Listening** | 220 | Red, down, glowing | Pen canvas 118×32, time, × |
| **Transcribing** | 184 | Grey, up | Note canvas 40×26, `Transcribing`, × |
| **Done** | 92 | Grey, strikes once | Return arrow 18×16, `Done` |
| **Error** | 176 | Yellow, up | `Could not transcribe` |

The × is a 24×24 button with 7 px corners and a 16 px Regular glyph.
It is `INK`, or `PAPER` on the red key, at alpha 0.75.
Under the pointer it goes to alpha 1 over a background of the same color at alpha 0.14.
A click cancels the dictation.

#### Starting

The dots sit in a 15×12 box.
Each is 3×3 with radius 1.5, at x = 0, 6 and 12.
Dot `i` has alpha `0.22 + 0.68 * b`, where `b = 0.5 - 0.5*cos(2π * ((now + 1200 - 180*i) mod 1200) / 1200)`.

#### Listening

The time is `m:ss` since the pill appeared, in a 36×18 box, right-aligned, 13 px SemiBold, `PAPER`.

The pen stays in place and the paper moves left.

| Constant | Value | Meaning |
| --- | ---: | --- |
| `GRID_MS` | 24 | One loudness is stored per step |
| `INKED` | 104 | Steps kept, about 2.5 seconds |
| `LOOP_MS` | 312 | One loop of the hand |
| `PACE` | 0.04 | Paper speed in px per ms |
| `TIP_X` | 101 | Where the tip rests |
| `LINE_Y` | 18 | The line it writes around |

```text
hand(turn, wide, high):
  up = -high * cos(2π * turn)
  dx = wide * sin(2π * turn) + 0.3 * up
  dy = -up

point(at, loud):
  (dx, dy) = hand((at mod 312) / 312, 0.3 + 5.2*loud, 0.6 + 8.4*loud)
  x = 101 - 0.04 * (now - at) + dx
  y = 18 + dy
```

1. Every 24 ms, store the current `loud` and drop the oldest beyond 104.
2. Compute one point per stored step, oldest first, using that step's own time and loudness.
   Add the tip: `point(now, loud)`.
3. Join them with quadratic Bézier curves.
   Each point is a control point, and each curve ends halfway to the next point.
   The last curve ends at the tip.
4. Stroke 1.8 px with round caps.
5. Color each curve by its end: mix `SIGNAL` to `PAPER` by `clamp(x / 34, 0, 1)`.
   The oldest ink sinks back into the red.

The pen is three `INK` strokes with round caps, going up and right from the tip.
A stroke from `a` to `b` runs from `tip + 0.7*(a, -a)` to `tip + 0.7*(b, -b)`.

| From | To | Width |
| ---: | ---: | ---: |
| 0.6 | 3.5 | 1.3 |
| 3 | 5 | 2.7 |
| 5 | 11 | 4 |

On arrival the pen comes down from 9 px above the line in 160 ms, ease-out cubic.

#### Transcribing

A pen writes two small words on a ruled line, then starts over every 1,400 ms.

- The rule goes from (0, 21) to (39, 21), 1 px, `INK` at alpha 0.22.
- `turn = (time since this face appeared mod 1400) / 1400` and `head = min(1, turn / 0.8) * 38`.
- The words start at x = 1 and x = 18, and are 13 and 19 px long.
  Each is drawn up to `head` in steps of at most 0.5 px.
- At `along` px into a word at `x` with length `w`:
  `edge = min(1, min(along, w - along) / 2)`, `tall = 0.62 + 0.38*sin(x + 1.1*along)`, `(dx, dy) = hand(along / 6.2, 2.5*edge, 5*tall*edge)`.
  The point is `(x + along + dx, 15.8 + dy)`.
- Stroke 1.4 px with round caps, mixing `INK` to `KEY` by `max(0, (turn - 0.85) / 0.15)`.
- The pen is the same at 0.8 of its size and its stroke widths.
  It touches the end of the word it writes.
  Between words and after the last one it hovers 2 px above y = 18.

#### Done

The key strikes once like Return: it goes down 60 ms after the face appears and is let go at 140 ms.
The arrow draws itself from 60 to 360 ms, ease-out cubic, 2 px `INK` with round caps.

| Progress | Stroke |
| --- | --- |
| 0 to 0.25 | (16, 3) to (16, 9.5) |
| 0.25 to 0.75 | (16, 9.5) to (2.5, 9.5) |
| 0.75 to 1 | (2.5, 9.5) to (6.5, 5.5), and to (6.5, 13.5) |

Done stays for 840 ms and fades during the last 220 ms.

#### Error

The key is yellow and up, with no ×.
It stays for 1,500 ms and fades for 180 ms, still yellow.

## The key: Right Option

Right Option (`kVK_RightOption`, 61) is the default.
`app/macos` uses [`hotkeys.c`](../../os/macos/hotkeys/hotkeys.c) through [`hotkeys.blood`](../../os/macos/hotkeys/hotkeys.blood).
There a `VX_CANCEL` arrives as `TapStatus.cancelled()`, never as an `Up`.
Read [the notes](../../os/macos/hotkeys/README.md) before you call the C adapter from anywhere else:

```c
VxTap *tap = vx_tap_open(kVK_RightOption);   /* NULL without the Accessibility permission */
if (!tap) return;
int fd = vx_tap_fd(tap);                     /* when readable, drain vx_tap_next to VX_EMPTY */
```

| Event | Do |
| --- | --- |
| `VX_DOWN` | Start listening |
| `VX_UP` | Stop and transcribe |
| `VX_CANCEL` | Drop the recording, hide the pill and type nothing. Then check `vx_tap_enabled`. |

The adapter already handles these cases, so do not write another tap:

| Case | What it does |
| --- | --- |
| macOS switches the tap off | Cancels, then turns it on again, at most 5 times in 10 seconds |
| Secure Input starts during a press | Cancels within about 0.5 seconds |
| Accessibility is revoked during a press | Cancels within about 0.5 seconds and stops |
| A remapper reports Option without its side | Falls back to the general Option bit |
| F1 to F20 | Work too. macOS has no key codes for F21 to F24. |

- When `vx_tap_enabled` is false, close the tap.
  Open a new one once `vx_tap_trusted(false)` is true.
- Call `vx_tap_trusted(true)` only when the user asks to set up Accessibility.
- Set `kCGEventSourceUserData` to `VX_INJECTION_TAG` on every event Nounn sends.
  Otherwise Nounn hears itself.
- Store the chord as `Right Option`.
  `Alt_R` would show up as `Right Alt` in the settings window.
- Left Option keeps typing special characters.
  Offer F8 to people who type them with the right one.
- F1 to F12 only arrive when they are not acting as media keys.
- Paste with Cmd+V.
  The settings window still offers Ctrl+V, Ctrl+Shift+V and Shift+Insert, which mean nothing on a Mac.

## Microphone and speech

- [ ] Recommend **Parakeet v3** (`parakeet-tdt-0.6b-v3-int8`) on the CPU, or **Whisper Large v3 Turbo** (`whisper-large-v3-turbo-q5_0`) on a GPU.
      On the harder LibriSpeech clips [we measured](../../README.md#accuracy-and-speed), they got 5.6% and 5.9% of words wrong.
      Whisper Base got 13.4% wrong and Moonshine Tiny 14.6%.
      Do not make a tiny model the default.
      We have no measurements with background music yet, so test with some.
- [ ] Keep `suppress_nst = true` for Whisper, as in [`voice_whisper.cpp`](../../native/whisper/csrc/voice_whisper.cpp).
      Otherwise music and noise come out as brackets and notes.
- [ ] Record mono `f32` at 16 kHz.
- [ ] Ignore miniaudio's `rerouted` notification.
      The stream already runs on the new device by then.
      Only `stopped` and `interruption_began` lose the microphone, as in [`voice_mic.c`](../../native/mic/csrc/voice_mic.c).
- [ ] If the chosen microphone is unplugged, use the default one and tell the user once.
      Keep the setting for when it returns, as in [`mic.blood`](../../core/session/mic.blood).
- [ ] Fail a session whose microphone delivers nothing within 5 seconds.
- [ ] Send `level >= 0.01` from the first samples on.
      The meter is `clamp((20*log10(rms) + 50) / 40, 0, 1)` over the last 200 ms.
- [ ] Add `NSMicrophoneUsageDescription` and the `com.apple.security.device.audio-input` entitlement to the app that records.
- [ ] Measure Parakeet on the CPU before any work on Metal.
      Whisper uses Metal.

## Before you call it done

- [ ] `git grep` finds none of the old overlay's labels outside Markdown files.
- [ ] `nounn-ui --headless-pill` prints `pill 220x40 pen 118x32`.
- [ ] Holding the key shows Starting, then the red key with the moving pen, even in a quiet room.
- [ ] Louder speech makes bigger loops and a stronger glow.
- [ ] Letting go shows Transcribing with the two small words, then Done.
- [ ] × cancels, and nothing is typed.
- [ ] The app you dictate into keeps the keyboard focus the whole time.
- [ ] A screenshot matches [`listening.png`](../../fixtures/ui/pill/listening.png), with the shadow and glow not cut off.
- [ ] The settings window has its five keys and shows `Right Option`.
- [ ] Focusing a password field during a dictation cancels it, and the key works again afterwards.
- [ ] Turning Accessibility off and on again brings the key back without a restart.
- [ ] The pill shows over full-screen apps, on every space, and on a second display.
