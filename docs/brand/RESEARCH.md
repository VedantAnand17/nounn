# What the brand was checked against

Looked at on 29 December 2026.
Visual ideas only: no code, image or font was taken from any of these sites.

| Source | What was looked at |
| --- | --- |
| [rebrand.gallery](https://www.rebrand.gallery/) | 236 rebrands as thumbnails, 32 opened |
| [21st.dev](https://21st.dev/) | 55 voice entries, 49 dictation matches, 51 live previews. Its `inspiration` pages were blocked |
| [Cosmos](https://www.cosmos.so/search/elements/voice) | About 250 elements over 8 searches |
| [60fps.design](https://60fps.design/shots/filter/voice), [Layers](https://layers.to/layers/clupja6h1001vld0d0dqwnta5-voice-memo-concept-for-knob1) | Voice shots, and the Knob1 recorder frame by frame |
| Dictation products | 20 home pages with their logos and recording indicators |

## What is taken, what is open

| | Taken by other dictation tools | Open |
| --- | --- | --- |
| Color | Blue, cream, near-black, green, violet | Vermilion as a whole ground, equipment grey |
| Type | Neo-grotesk, editorial serif, all mono | A grotesk with odd corners |
| Picture | Waveform bars, microphone, orb | The key, the caret |
| Indicator | A dark capsule with white bars | Anything else |

## What was taken from 21st.dev

| Kept | Left |
| --- | --- |
| Near-black does every primary action | A bordered card around each block |
| Hairline rows: label and help left, one control right | Icon in a grey tile over a centered title |
| The control shows its own state | Orbs, glow and particles |
| Silence is drawn as dots | A lone microphone button |
| Fixed control heights, small radii | Uppercase mono labels |

## Logos that were drawn and dropped

| Idea | Why not |
| --- | --- |
| A "v" on the key | A white V on a red rounded square is Vivaldi's icon |
| An "x" that opens into a text cursor | Reads as a close button at 16 px |
| A long "o", from Latin vōx | Too close to Oura |
| Two quote marks leaning into a "v" | Rabbit ears |
| A disc with a "v" cut out | Pac-Man |

No trademark search was run.

## The name

The name is `Nounn`, with lowercase `nounn` for commands, packages, namespaces, and paths.
It was `vox` until December 2026.
That name was too crowded, so it was dropped.
The notes below are kept as the reason.

### Who else is called vox

A thorough search across GitHub, package registries, and web domains confirms **high namespace crowding** for the bare 3-letter word `vox`:

| Surface | Collision Status | Specific Conflicts Found |
|---|---|---|
| **GitHub (Exact Category)** | **High collision** | `app-vox/vox` (local `whisper.cpp` + LLM polish desktop voice-to-text!), `rtk-ai/vox` (Rust STT/TTS + MCP server for Cursor/Zed/Claude Code), `jeffrichley/vox` (system-wide `faster-whisper` voice input, PyPI `vox-core`), `aasis21/vox` (Copilot CLI `/vox`), `brngdsn/vox`, `cwdx/vox`. |
| **Homebrew (macOS)** | **Direct cask conflict** | `brew install --cask vox` is claimed by **VOX Music Player** (`vox.rocks`), a well-known commercial macOS Hi-Res audio player. |
| **Arch AUR** | **Direct conflict** | `vox` is already registered by a community audio/mic utility. |
| **PyPI / npm / Crates** | **Taken** | `vox` is taken across major registries (forcing `jeffrichley/vox` to publish as `vox-core`). |
| **Domains & Trademarks** | **Saturated** | `vox.com` (Vox Media), VOX Amplification (audio hardware trademark), `vox.rocks` (VOX Music Player), `vox.dev` / `vox.app` / `vox.sh` unavailable or collided. |

### Other names that were free when checked

*Note: Before listing these four, we checked and **eliminated** otherwise great names that ALREADY have direct open-source voice-dictation collisions on GitHub: `voxd` (`jakovius/voxd`, Linux `whisper.cpp` dictation!), `sotto` (`gevorggalstyan/sotto`, macOS local Whisper menu-bar dictation!), `steno` (`Ankit-Cherian/steno`, Apple Silicon `whisper.cpp` push-to-talk!), and `mora` (Kitsch Labs Tauri/Rust desktop dictation!).*

| Candidate | Etymology & Resonance | CLI Feel | Voice-Dictation Collision Risk | Assessment |
|---|---|---|---|---|
| **Keep `vox`** (rejected) | Latin *"voice"*. Short, iconic, instantly understood, then embedded in binaries (`vox`, `vox-ui`, `vox-asr`, `vox-keys`), udev rules, systemd unit, and `contracts`. | `vox` (3 chars, unbeatable) | **High** (especially vs `app-vox/vox`, `rtk-ai/vox`, and Homebrew Cask `VOX Music Player`). | **Rejected.** Keeping it meant zero code churn, but the package names, search results and domains were already taken. |
| **`voco`** | Latin verb *"I call / I speak"* - direct twin of `vox`, action-oriented (holding a key invokes your voice). | `voco` (4 chars, fast, clean) | **Low** (no competing Whisper/dictation desktop repo found). | **Not chosen.** Minimal phonetic distance from `vox` with dramatically cleaner searchability. |
| **`takt`** | German/musical *"beat, pulse, cadence, tactility"*. Pure Braun / Teenage Engineering / Ghostty industrial energy - links the physical key-press (*tactile*) with speech rhythm. | `takt` (4 chars, sharp) | **Low** (no competing voice-dictation tool found). | **Not chosen.** The hardware-instrument option: maximally memorable among developers, zero generic "voice/whispr/vox" fatigue. |
| **`lilt`** | English *"spoken rhythm / crisp cadence"*. Human, light (`14.5 MiB` feel), memorable without sounding robotic. | `lilt` (4 chars, effortless) | **Low** (no competing dictation tool found). | **Not chosen.** The human, minimalist option: evokes effortless speech rather than heavy ML machinery. |
| **`timbre`** | Acoustic *"tone color"*. High studio-audio authority, resonates with custom dictionary + multi-model precision. | `timbre` (6 chars) | **Low** (no competing dictation tool found). | **Not chosen.** The studio-audio option: slightly longer for CLI typing, great visual gravitas. |
