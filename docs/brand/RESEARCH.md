# vox — Design-Engineering, Competitive & Brand Research Report

> **Prepared for:** `@brand-director`, `@ui-craft`, `@web-brand`  
> **Subject:** `vox` (`/home/vedant/Projects/vox`) — MIT-licensed, native GPU voice-to-text desktop client built in Blood `0.0.25`  
> **Scope:** Live inspection of `designengineer.tools`, analysis of top design-engineered desktop utilities & OSS developer tools, audit of `vox`'s existing pill/settings UI, naming collision audit, and concrete handoff specs.

---

## Executive Thesis

**`vox` should not look like an "AI voice app." It should look and feel like a precision acoustic instrument built by systems engineers.**

Most AI dictation products fall into one of two traps:
1. **Cloud-AI Slop:** Purple/indigo neon gradients, glowing sparkle icons, bloated Electron wrappers, and vague "10× your productivity" copy.
2. **Utilitarian Linux Grey:** Default toolkit widgets, raw config text fields, and zero visual feedback on state transitions.

`vox` already has a rare technical and visual foundation hiding inside `ui/pill/pill.blood` and `ui/pill/motion.blood`: a **60 Hz GPU-rendered obsidian capsule** with a 270 ms spring (`ω = 23 rad/s, ζ = 0.78`), studio VU-meter ballistics (`35 ms` attack / `150 ms` release), 16-layer quadratic-alpha shadows, and a Teenage Engineering–style coral recording LED paired with a cyan→mint live waveform.

The brand, desktop Settings window (`ui/main/`), website (`site/`), Wasm demo (`ui/web/`), and GitHub `README.md` should all radiate outward from that pill: **Ghostty/Zed systems rigor + Linear/Raycast surface craft + Braun/Teenage Engineering hardware tactility + `designengineer.tools` micro-interaction discipline.**

---

## 1. Deep-Dive Audit: `designengineer.tools`

Direct inspection of the live production HTML, stylesheets, and curated directory at [`https://designengineer.tools/`](https://designengineer.tools/) (curated by James Warner, 20 categories, 130+ tools) reveals both **ecosystem positioning** and **exact implementation craft**:

### 1.1 Category & Peer Placement
`designengineer.tools` maintains a curated **Desktop Utility (7 tools)** category:
- **Wispr Flow**, **Granola**, **Raycast**, **Warp**, **LocalSend**, **Deskflow**, **Claude Cowork**.

Notice two things immediately:
1. **Voice/audio desktop utilities (`Wispr Flow`, `Granola`) sit directly alongside `Raycast` and `Warp`** as flagship examples of design-engineered desktop software.
2. There is **no open-source, Linux-native, GPU-accelerated local dictation tool** in that tier yet. That is `vox`'s exact cultural opening.

### 1.2 Philosophy & Production Craft Standards (Extracted Directly from `designengineer.tools` CSS/HTML)

| Craft Dimension | Exact Implementation on `designengineer.tools` | Concrete Rule for `vox` |
|---|---|---|
| **Typography** | `Geist Sans` + `Geist Mono` with calibrated fallback font metrics (`ascent-override`, `descent-override`, `line-gap-override`, `size-adjust`) to eliminate layout shift (CLS). `text-wrap: pretty` globally. | Use **Geist Sans** (or **Inter Variable**) + **Geist Mono** (web) and Blood `ui.FACE_MEDIUM` / `ui.FACE_TABULAR_MONO` (desktop). Always apply `font-variant-numeric: tabular-nums` to latency, RAM, VRAM, and timer readouts. |
| **Monochrome Discipline** | Light: `#ffffff` bg / `#171717` fg (`75%` secondary opacity). Dark: `#000000` bg / `#ededed` fg (`60%` secondary opacity). Single tactical accent (`#8be9fd` dark / `#036a96` light). | Keep 92%+ of the UI calm neutral obsidian/alabaster. Reserve color strictly for **functional state telemetry** (Amber = Starting, Coral = Live Mic/Error, Cyan→Mint = Voice Energy, Emerald = Pasted/Ready). Zero decorative purple gradients. |
| **Architectural Hairlines** | Structural `1px` grid via `outline: 1px solid color-mix(in srgb, var(--foreground) 8%, var(--background))` — crisp, mathematical, zero drop-shadow mud. | Use crisp `1px` hairlines (`rgba(255,255,255,0.08)` dark / `rgba(15,17,22,0.08)` light) to frame cards, bento benchmarks, and architecture diagrams. |
| **Zero-Latency Hover Micro-Interaction** | `--speed: 250ms; --curve: cubic-bezier(0, 0.55, 0.45, 1)` (easeOutCirc), **AND** `a:hover, a:hover * { transition: none !important; }` — **0 ms instant hover-in, smooth 250 ms hover-out**. | Adopt the **0 ms snap-in / 200–250 ms release-out** interaction rule on web links, install copy buttons, pill playground controls, and nav items. Software feels 2× faster when hover entry has zero lag. |
| **Zero-FOUC Theme & Motion Prefs** | Synchronous pre-hydration `<script>` resolves `localStorage`, `prefers-color-scheme`, and `prefers-reduced-motion` onto `documentElement.dataset` and `colorScheme` before first paint. | Ship the same pre-paint `<script>` on `site/index.html` and `ui/web/index.html` for Obsidian/Alabaster theme toggle + reduced-motion compliance. |
| **Optical Touch & Layout Hygiene** | Golden-ratio padding (`1.618em`), `max-width: 60rem`, CSS Subgrid alignment, invisible `44×44px` hit-target expansion (`::after`) on coarse pointers, favicon-to-arrow swap on hover. | Maintain strict `4/8/12/16/24` px grid, generous click targets on small pills/copy buttons, and clean icon swaps (e.g., Copy icon → Emerald Check on install command copy). |

### 1.3 High-Signal Craft References Listed on `designengineer.tools`
- **Components & Motion:** `NumberFlow` (rolling tabular digits — ideal inspiration for benchmark/latency displays), `Motion Primitives`, `shadcn/ui`, `Easing Editor`, `Easing Gradients` (note: `vox`'s 16-layer quadratic alpha capsule shadow in `pill.blood` already applies easing-gradient principles natively on GPU!).
- **Color & Visual Systems:** `OKLCH Color Picker`, `Color.review` (WCAG contrast verification), `SVGOMG` (mandatory hygiene for `branding/*.svg`).
- **Inspiration Indexes:** `HUDS+GUIS`, `60fps`, `Design Spells`, `Mobbin`, `Minimal Gallery`, `Saaspo`.

---

## 2. Benchmark Analysis: Desktop Utilities, Design Systems & Direct Competitors

### 2.1 Design-Engineered Systems & Tool Benchmarks

| Benchmark | Signature Craft Patterns | What `vox` Should Adopt | What `vox` Should Reject |
|---|---|---|---|
| **Linear** | Perceptual LCH/OKLCH dark surface ladder (`#08090a` canvas → `#0f1011` surface → `#191a1b` elevated), cool ~250° low-chroma slate neutrals, `1px` hairlines (`rgba(255,255,255,0.06)`), Inter `510` semi-medium weight, tight negative display tracking (`-0.03em`), calm authoritative copy. | Exact multi-step Obsidian surface ladder + low-chroma cool slate undertone + restrained display tracking (`-0.025em` to `-0.035em`) + calm, factual engineering voice. | Linear's signature `#5e6ad2` indigo-violet brand accent (too overused across AI startups; `vox` already owns acoustic cyan/mint + hardware coral). |
| **Raycast** | Near-black blue-tinted canvas (`#07080a`), sharp `1px` structural borders (`#242728`), tactile `<kbd>` keycap affordances, scannable compact list rows (icon + title + muted detail + trailing badge/keycap), high-density keyboard-first ergonomics, single-color accent punctuation. | **Tactile keycap component** for `Right Alt` / shortcut display in Settings & website hero; dense, zero-fluff model/dictionary/history list rows with right-aligned action clusters. | Heavy marketing diagonal red-stripe gradients. |
| **Zed** | Uncompromising native-metal speed ethos (Rust + GPUI), sparse UI chrome that gets out of the way, crisp structural system diagrams on `zed.dev`, transparent open-source README (clear license matrix, architecture overview, contributor onboarding). | **Architecture-first technical credibility**: show the 4-process isolation diagram (`vox` · `vox-ui` · `vox-asr`/`vox-whisper`/`vox-qwen-asr` · `vox-keys`) cleanly as a first-class brand proof point. | Overly dense editor chrome (dictation settings should stay calm and focused). |
| **Ghostty** | Gold standard for native systems-language OSS branding (Zig, GPU-accelerated). Dark-first retro-modern precision, stark gridlines, monospace + grotesk hierarchy, "fast, feature-rich, native" clarity, crisp binary-vs-source install flow. | **OSS positioning & website/README cadence**: lead with verifiable engineering facts, not hype; clear install bar; honest platform support matrix (Linux Tier 1 live, macOS/Windows native adapters built & awaiting hardware verification). | Pure terminal-only aesthetic (dictation touches every desktop app, so keep the UI approachable beyond terminal-only users). |
| **Vercel Geist** | Swiss grid minimalism, `Geist Sans` + `Geist Mono`, high-contrast Obsidian/Alabaster theme parity, tabular numerals, crisp hairline bento borders, typography acting as interface structure. | Strict dual-theme Obsidian + Alabaster parity on the website; hairline bento grid for measured benchmarks and system specs. | Stark `#000000` pure-black background everywhere (soften slightly to `#090a0f` / `#0c0d12` so `vox`'s obsidian glass pill and subtle borders keep depth). |
| **Nothing / Teenage Engineering** | Dieter Rams / Braun "constraints as aesthetic": exposed engineering honesty, tactile hardware switches, LED status dots, VU-meter bar arrays, monochrome body with surgical signal color (`#D71921` / `#ff5a3c` / `#ff6b61`). | **Core visual metaphor for `vox`**: treat the floating pill and Settings window like a Dieter Rams / OP-1 desktop voice instrument—anodized obsidian housing, surgical coral REC indicator, live cyan→mint acoustic meter, physical keycap feel. | Gimmicky dot-matrix body text (hurts long transcript legibility in History/Dictionary; keep dot-matrix out and use crisp grotesk + tabular mono). |
| **Stripe / Stripe Press** | Micro-interactions as **trust signals**: zero layout shift on state change, instant inline validation, clear destructive-action affordances, interactive physical-feeling product demos right in the hero. | Make the **Hero Interactive Pill Playground** feel genuinely physical (hold `Right Alt` or click/hold a tactile keycap button to watch the exact 60 fps spring morph, 24-bar liquid waveform, 9-bar comet, and emerald stroke-draw check). | Heavy 3D WebGL shaders that bloat page weight or drop frames. |
| **Mobbin (macOS / Desktop Utility Patterns)** | `MenuBarExtra` tray anchor, global non-modal floating HUD (`16–24pt` / full-pill radius + `0.5–1px` specular rim + `Esc` dismiss), structured Settings sidebar/header + grouped preference cards, thin inline progress bars without layout shift, clear permission/readiness status badges. | Apply Mobbin's proven desktop-utility layout patterns across all 5 tabs of `ui/main/` (compact header with live status pill, grouped preference cards with clear visual hierarchy, inline model download bar, hover Copy button on History rows, green/amber/coral readiness pills on Advanced/Permissions). | macOS-only `NSVisualEffectView` assumptions that break Linux Wayland/X11 portability. |

### 2.2 Direct Voice Dictation & Open-Source Competitors

| Product | Positioning & Aesthetic | Strengths | Gaps `vox` Exploits (Verified Data) |
|---|---|---|---|
| **Wispr Flow** (Commercial) | *"Don't type, just speak."* Invisible dock-anchored pill, clean SaaS hero showing pill floating over Cursor/VS Code/Slack. | Frictionless floating HUD UX; strong consumer polish; featured on `designengineer.tools`. | Proprietary, cloud-dependent, subscription, no native Linux Wayland support. |
| **Superwhisper** (Commercial) | Offline-capable macOS dictation. Bento grids highlighting local models, custom vocabularies, speed. | Strong visual storytelling around local models & custom vocabulary. | Proprietary, macOS-only, heavier runtime footprint. |
| **Granola** (Commercial) | Ambient floating audio pill over live calls; gentle waveform cues, zero jarring alerts. | Best-in-class ambient non-intrusive pill restraint; featured on `designengineer.tools`. | Meeting notes SaaS, not a universal low-latency OS dictation engine. |
| **Handy** (`cjpais/handy`, MIT) | *"Free, open source, extensible speech-to-text completely offline."* Minimalist, hackable, Tauri/Rust. | Respected OSS simplicity; small codebase ethos (`88 MiB` disk). | WebView/Tauri overhead vs native GPU; `1.76×` larger disk footprint than `vox` (`50 MiB`). |
| **OpenWhispr** (MIT) | *"Open-source alternative to Wispr Flow and Granola."* Electron + React + AI agents + meetings. | Broad feature checklist, cross-platform + mobile ambitions. | Electron bloat: **`1,179 MiB` disk** (`23.6×` larger than `vox`); kitchen-sink scope. |
| **Vocalinux** (OSS) | *"100% offline voice dictation for Linux (X11 + Wayland)."* Python/C++ multi-engine. | Strong Linux distro packaging matrix and Wayland/X11 awareness. | **`1,242 MiB` idle RAM+swap** (`85–93×` heavier than `vox`'s `14.5 MiB`) and **`464 MiB` disk** (`9.3×` larger). |

**`vox`'s Unclaimed Positioning Territory:**
> **The Ghostty / Zed of local voice dictation.**  
> Native Blood `0.0.25` GPU UI · `14.5 MiB` idle RAM · `50 MiB` on disk · `356 ms` RTX 3050 Whisper Turbo (`26×` real-time on long clips) · VRAM freed `811 → 26 MiB` in `108 ms` · `33 µs` native exclusive key swallowing · 100% local · MIT.

---

## 3. Audit of `vox`'s Current Visual & UI Codebase

Inspecting the actual repository files surfaces four immediate opportunities for `@brand-director` and `@ui-craft`:

1. **`ui/pill/pill.blood` & `ui/pill/motion.blood` are ALREADY flagship-grade craft** — do **not** discard them; **build the entire brand system around them**:
   - Shell capsule: `220 × 40 px` max (`Arming: 148`, `Listening: 220`, `Working: 184`, `Error: 176`, `Done: 92`), `radius = 20 px`.
   - Exact existing hex palette in `pill.blood`:
     - Obsidian Glass Body: `#0c0d12` (`97%` alpha, mixed `3%` toward state accent, `16%` on Error)
     - Specular Rim: `#ffffff` (`16%` alpha outer, `5%` inner inset sheen)
     - Primary Ink: `#f4f4f7`
     - Quiet Slate / Working Base: `#7f8ab8`
     - Starting Amber: `#f7b955`
     - Listening Live REC Orb & Error Coral: `#ff6b61`
     - Listening Waveform Energy Gradient: `#7f8ab8` → `#4fd8f0` (Cyan) → `#6ff5c0` (Mint)
     - Done Emerald: `#34d399` (progressive 2-leg `2.2px` round-cap stroke draw over `300 ms`)
   - Exact physics in `motion.blood`:
     - Width spring: `ω = 23.0 rad/s`, `ζ = 0.78`, `4 ms` fixed substep (~`270 ms` settle, single subtle overshoot).
     - Bar envelope follower: `τ_up = 35 ms`, `τ_down = 150 ms`, parabolic center-out taper `1.0 - 0.72*(d/12)^2`, `1800 ms` idle breathing ripple.
     - Content gating: `inside(p, reach)` reveals inner bars/timer/cancel only once the expanding spring capsule clears their x-position.
2. **`packaging/linux/vox.svg` currently clashes with the pill palette:**
   - Currently a minimal 5-bar icon on `#17191f` with `#ffffff` bars and `#ff5a3c` center bar. Note `#ff5a3c` is slightly off from the pill's `#ff6b61` coral, and it lacks the pill's luminous cyan→mint acoustic signature and layered obsidian bevel. `@brand-director` should unify the icon's obsidian ground (`#0c0d12`), subtle specular inner rim, and luminous acoustic mark so dock icon and floating pill feel cut from the exact same hardware chassis.
3. **`ui/main/` currently looks like an unstyled toolkit prototype:**
   - Uses stock `ui.Theme.dark()`, plain underline tab bar (`main.blood`), no brand mark/header/live status indicator, plain text input for the shortcut (`settings.blood`) instead of a tactile keycap preview + clean segmented control, and minimal model cards (`models.blood`) lacking hardware/speed tags (`RTX 3050 GPU`, `CPU Fast`, `Multilingual`).
   - All 5 tabs (`General`, `Models`, `Dictionary`, `History`, `Advanced`) have clean, minimal Blood code (`~45–145` lines each) — giving `@ui-craft` huge headroom under the `<= 400` line limit to elevate layout, hierarchy, cards, badges, and micro-details.
4. **`ui/web/index.html` is ultra-barebones (42 lines):**
   - Already has a killer tagline seed (`"Hold a key. Speak. It types."`) and crisp `#0b0b0d` dark ground, but uses `system-ui`, has no brand header, no theme toggle, no link to docs/install, and no visual framing around the live Blood Wasm canvas.

---

## 4. Open-Source Brand Naming & Collision Audit

### 4.1 Real-World Collision Audit for **`vox`**

A thorough search across GitHub, package registries, and web domains confirms **high namespace crowding** for the bare 3-letter word `vox`:

| Surface | Collision Status | Specific Conflicts Found |
|---|---|---|
| **GitHub (Exact Category)** | **High collision** | `app-vox/vox` (local `whisper.cpp` + LLM polish desktop voice-to-text!), `rtk-ai/vox` (Rust STT/TTS + MCP server for Cursor/Zed/Claude Code), `jeffrichley/vox` (system-wide `faster-whisper` voice input, PyPI `vox-core`), `aasis21/vox` (Copilot CLI `/vox`), `brngdsn/vox`, `cwdx/vox`. |
| **Homebrew (macOS)** | **Direct cask conflict** | `brew install --cask vox` is claimed by **VOX Music Player** (`vox.rocks`), a well-known commercial macOS Hi-Res audio player. |
| **Arch AUR** | **Direct conflict** | `vox` is already registered by a community audio/mic utility. |
| **PyPI / npm / Crates** | **Taken** | `vox` is taken across major registries (forcing `jeffrichley/vox` to publish as `vox-core`). |
| **Domains & Trademarks** | **Saturated** | `vox.com` (Vox Media), VOX Amplification (audio hardware trademark), `vox.rocks` (VOX Music Player), `vox.dev` / `vox.app` / `vox.sh` unavailable or collided. |

### 4.2 Evaluation of 4 Clean Alternative OSS Names

*Note: Before selecting these four, we checked and **eliminated** otherwise great names that ALREADY have direct open-source voice-dictation collisions on GitHub: `voxd` (`jakovius/voxd`, Linux `whisper.cpp` dictation!), `sotto` (`gevorggalstyan/sotto`, macOS local Whisper menu-bar dictation!), `steno` (`Ankit-Cherian/steno`, Apple Silicon `whisper.cpp` push-to-talk!), and `mora` (Kitsch Labs Tauri/Rust desktop dictation!).*

| Candidate | Etymology & Resonance | CLI Feel | Voice-Dictation Collision Risk | Assessment |
|---|---|---|---|---|
| **Keep `vox`** | Latin *"voice"*. Short, iconic, instantly understood, already embedded in binaries (`vox`, `vox-ui`, `vox-asr`, `vox-keys`), udev rules, systemd unit, and `contracts`. | `vox` (3 chars, unbeatable) | **High** (especially vs `app-vox/vox`, `rtk-ai/vox`, and Homebrew Cask `VOX Music Player`). | **Best for right now** (zero code churn), *provided* we disambiguate with a bespoke geometric mark, crisp subtitle (`vox — native local dictation`), and scoped package/domain names when publishing. |
| **`voco`** | Latin verb *"I call / I speak"* — direct twin of `vox`, action-oriented (holding a key invokes your voice). | `voco` (4 chars, fast, clean) | **Low** (no competing Whisper/dictation desktop repo found). | **#1 Rebrand Option** if the maintainer wants minimal phonetic distance from `vox` with dramatically cleaner searchability. |
| **`takt`** | German/musical *"beat, pulse, cadence, tactility"*. Pure Braun / Teenage Engineering / Ghostty industrial energy — links the physical key-press (*tactile*) with speech rhythm. | `takt` (4 chars, sharp) | **Low** (no competing voice-dictation tool found). | **#1 Hardware-Instrument Option** — maximally memorable among developers, zero generic "voice/whispr/vox" fatigue. |
| **`lilt`** | English *"spoken rhythm / crisp cadence"*. Human, light (`14.5 MiB` feel), memorable without sounding robotic. | `lilt` (4 chars, effortless) | **Low** (no competing dictation tool found). | **Strongest Human/Minimalist Option** — evokes effortless speech rather than heavy ML machinery. |
| **`timbre`** | Acoustic *"tone color"*. High studio-audio authority, resonates with custom dictionary + multi-model precision. | `timbre` (6 chars) | **Low** (no competing dictation tool found). | **Strongest Studio-Audio Option** — slightly longer for CLI typing, great visual gravitas. |

### 4.3 Opinionated Recommendation
1. **Stay on `vox` for this brand & UI release.** All code, IPC contracts, systemd units, udev rules, and repo paths are `vox`, and `vox` is an ultra-crisp 3-letter wordmark (`vox` lowercase, tight tracking).
2. **Defend `vox` visually & in distribution:**
   - Always pair the wordmark with a **distinctive, ownable geometric emblem** (an obsidian acoustic-capsule / waveform mark — never generic mic clip-art).
   - Lead every public surface (GitHub description, Open Graph card, `<title>`) with the clear descriptor: **`vox — Local GPU push-to-talk dictation`** (or *"Hold a key. Speak. It types."*).
   - When publishing to crowded registries (Homebrew Cask, AUR, domains), use clean scoped identifiers (e.g., `vox-dictate` / `getvox.dev` / GitHub org `vox-dictate` or `<maintainer>/vox`) while keeping the local user-facing binary `vox`.
   - **Keep `voco` and `takt` documented in `BRAND.md`** as pre-vetted v1.0 rename candidates if upstream packaging collisions with `app-vox/vox` or `VOX Music Player` ever become a distribution blocker.

---

## 5. Actionable Handoff Specifications

### 5.1 For `@brand-director` (`docs/brand/BRAND.md` & `branding/*.svg`)
1. **Visual Metaphor:** *"Anodized Obsidian Acoustic Instrument."* Harmonize 100% with `ui/pill/pill.blood` — do **not** invent a separate palette that fights the live GPU pill.
2. **Recommended Core Palette Anchor (build exact WCAG-verified scales around these):**
   - **Dark Obsidian Surfaces (Linear/Raycast ladder, cool ~250° slate cast):**
     - Canvas: `#090a0e` (or `#08090c`)
     - Surface 1 (Cards / Sidebar): `#0f1117`
     - Surface 2 (Hover / Controls / Pill Glass): `#151821` (with Pill shell at `#0c0d12` / `97%`)
     - Hairline Borders: `rgba(255, 255, 255, 0.08)` default, `rgba(255, 255, 255, 0.14)` elevated/active
     - Text: `#f4f4f7` primary · `#a1a7b8` secondary · `#6c7285` muted
   - **Light Alabaster Surfaces (Web & Brand Docs secondary mode):**
     - Canvas: `#fafafa` · Surface 1: `#ffffff` · Surface 2: `#f2f3f6`
     - Hairline Borders: `rgba(12, 13, 18, 0.09)` · Text: `#111318` primary · `#525866` secondary
   - **Semantic Acoustic State Palette (locked to `ui/pill/pill.blood`):**
     - **Idle / Quiet Slate:** `#7f8ab8`
     - **Starting / Loading Amber:** `#f7b955`
     - **Listening Waveform Cyan → Mint:** `#4fd8f0` → `#6ff5c0` (primary luminous signature!)
     - **Live REC Indicator / Error Coral:** `#ff6b61` (surgical Teenage Engineering accent — replaces the old mismatched `#ff5a3c` in `packaging/linux/vox.svg`)
     - **Transcribing Comet:** `#7f8ab8` → `#4fd8f0`
     - **Done / Active / Ready Emerald:** `#34d399`
3. **Typography System:**
   - **Web / Brand Docs:** `Geist` (or `Inter Variable` with `cv01`, `ss03`, `510` medium weight) + `Geist Mono` (`tabular-nums`). Tight display tracking (`-0.03em`).
   - **Desktop (`ui/main/`):** Blood `ui.FACE_REGULAR` / `ui.FACE_MEDIUM` + `ui.FACE_TABULAR_MONO` for shortcuts, timers, byte counts, and timestamps.
4. **Logo Mark & App Icon Direction (`branding/logo-mark.svg`, `app-icon.svg`):**
   - Evolve the 5-bar waveform motif into a **razor-sharp, optically balanced geometric emblem** inside an obsidian squircle/capsule: e.g., symmetric 5-bar (or 3-bar + center resonance pulse) acoustic waveform subtly echoing a rounded pill/keycap silhouette, using luminous Cyan→Mint (`#4fd8f0` → `#6ff5c0`) or crisp white + Coral (`#ff6b61`) live center resonance, with a `1px` top specular rim on the obsidian chassis (`#0c0d12`).
   - Must pass the **16 px monochrome tray test** (crisp silhouettes with generous inter-bar gaps, zero thin hairlines that blur at 16 px) AND look jewel-like at **512 px macOS squircle / Linux dock**.
5. **Voice & Tone:** Calm, clipped, empirical (Ghostty + Linear). Lead with `"Hold a key. Speak. It types."` No "AI-powered magic," no exclamation spam, no fake numbers.

### 5.2 For `@ui-craft` (`ui/main/` & `packaging/linux/vox.svg`)
1. **Upgrade Shell & Navigation (`main.blood`, `parts.blood`):**
   - Replace bare stock `ui.Theme.dark()` background + plain underline tabs with a cohesive **Obsidian Surface Ladder** (`#090a0e` window bg, `#0f1117` cards, `#151821` elevated controls, `1px` crisp hairlines).
   - Add a refined **top header or left rail** showing the `vox` wordmark/emblem + a compact **live status pill** (e.g., emerald dot `Ready` / active model chip / version in `ui.FACE_TABULAR_MONO`).
   - Enforce a strict **`4 / 8 / 12 / 16 / 24 px`** spacing grid across every card and row.
2. **Tab-by-Tab High-Craft Patterns (Mobbin + Raycast + Linear):**
   - **General (`settings.blood`):** Display the active shortcut inside a **tactile keycap badge** (`Right Alt` in mono with `1px` top-lit bevel border + subtle bottom shadow depth) alongside the editable field; clean segmented controls for `Hold / Toggle / Double-tap lock` and `Unload after`; clean radio rows for microphones with clear disconnect warning callout.
   - **Models (`models.blood`):** Scannable hardware-conscious cards with crisp pill badges (`RTX 3050 GPU` / `Whisper` / `Parakeet` / `Qwen3` / `Moonshine`, `Multilingual` / `English`, `MIT` / `CC-BY-4.0`), right-aligned tabular mono size (`MB`), emerald `Active` badge, smooth inline progress bar during downloads with zero vertical jump, and clear primary/secondary/danger action buttons.
   - **Dictionary (`dictionary.blood`):** Clean inline `"From → To"` rule-add row with arrow cue, crisp list rows with hover delete affordance, and a status chip showing Whisper prompt/bias readiness.
   - **History (`history.blood`):** Scannable transcript cards with `ui.FACE_TABULAR_MONO` timestamps, subtle hover surface lift, crisp one-click `Copy` action, and a crafted minimal empty state (*"Hold Right Alt and speak — transcripts appear here."*).
   - **Advanced / Permissions (`permissions.blood`):** Clean BYOK Polish configuration card + **System Readiness checklist** with crisp semantic status pills (`Exclusive Key Swallow`, `Paste Backend`, `System Tray` — Emerald = Active, Amber = Fallback/Warn, Coral = Action Needed) + clean OSS credits footer.
3. **Code Hygiene Guardrails:** Every `.blood` file `<= 400` lines, `contracts.lock` untouched, `0` lint findings (`blood lint`), all `ui/main` + `ui/pill` + `ui/app` tests green.

### 5.3 For `@web-brand` (`site/index.html`, `ui/web/index.html`, `README.md`)
1. **Landing Page Section Architecture (`site/index.html`) — 6 Tight Sections:**
   1. **Top Bar:** Geometric `vox` mark + wordmark, concise anchors (`Playground`, `Benchmarks`, `Architecture`, `GitHub`), and instant **Obsidian / Alabaster theme toggle** (zero-FOUC inline script).
   2. **Hero + Interactive Pill Playground:**
      - Headline: **`Hold a key. Speak. It types.`**
      - Subhead: Native GPU push-to-talk dictation in `14.5 MiB` idle RAM. 100% local, zero Electron, MIT open source.
      - **Live 60 fps Pill Playground:** Interactive Canvas/SVG mirror implementing `pill.blood` & `motion.blood` physics verbatim (`W=220, H=40`, spring `ω=23, ζ=0.78`, `35ms/150ms` bar envelope, 24-bar Cyan→Mint waveform, 9-bar comet, emerald 2-leg stroke-draw check) triggered by holding a tactile `Right Alt` keycap button (or real keyboard `AltRight`!) + link to the real compiled Blood `surface.wasm` demo (`ui/web/`).
      - **One-click Copy Install Bar** (tabular mono command + 0ms hover-in + Copy→Emerald Check swap).
   3. **Measured Benchmarks (Hairline Bento Grid — Verified Numbers Only):**
      - Idle RAM bar chart: **`14.5 MiB`** (`vox`) vs **`1,242 MiB`** (`Vocalinux` RAM+swap — `85–93×` smaller).
      - Disk footprint (no models): **`50 MiB`** (`vox`) vs **`88 MiB`** (`Handy`) vs **`464 MiB`** (`Vocalinux`) vs **`1,179 MiB`** (`OpenWhispr`).
      - RTX 3050 GPU Whisper Turbo telemetry card: **`356 ms`** (3.85 s clip) · **`3.4 s`** (88 s clip, `26×` real-time) · **`16.7% WER`** w/ custom dictionary vs **`28.1%`** Parakeet v3 · VRAM **`811 → 26 MiB`** released in **`108 ms`**.
      - Native Key Swallowing card: **`33 µs`** passthrough latency · **`502 ms`** `pidfd` watchdog recovery · zero `gsettings`/XKB hacks.
   4. **4-Process Isolation & Cross-OS Matrix:**
      - Clean architectural diagram: `vox` (resident daemon, `14.5 MiB`) ↔ `vox-ui` (on-demand wgpu renderer) ↔ `vox-asr` / `vox-whisper` / `vox-qwen-asr` (disposable inference workers) ↔ `vox-keys` (supervised `pidfd` key interceptor).
      - Honest OS support table: **Linux (Wayland + X11)** Tier 1 verified live; **macOS** & **Windows** native adapters implemented, awaiting hardware verification.
   5. **Models & Privacy Strip:** Whisper Turbo (GPU), NVIDIA Parakeet v3, Qwen3-ASR, Moonshine Tiny (English) + optional BYOK LLM Polish + 100% offline default.
   6. **Open-Source Community & Footer:** MIT license, built in Blood `0.0.25`, modular vertical `TASK_CARDS.md` workflow for human contributors & coding agents, GitHub / `PLAN.md` / `THIRD_PARTY.md` links.
2. **Micro-Interaction Checklist (from `designengineer.tools` + Stripe):**
   - `0 ms` hover-in / `220–250 ms cubic-bezier(0, 0.55, 0.45, 1)` hover-out.
   - `font-variant-numeric: tabular-nums` on every metric & timer.
   - Full `prefers-reduced-motion` fallback (static crisp pill states without continuous animation).
   - Responsive clean stacking at `1440 px` desktop and `390 px` mobile.
3. **Showstopper `README.md` Blueprint (Ghostty + Zed + Handy benchmark):**
   - Centered `branding/readme-hero.svg` banner + concise badges (`MIT`, `Blood 0.0.25`, `Linux Wayland & X11`, `100% Local GPU`).
   - 1-sentence value prop (`"Hold a key. Speak. It types."`) + link to live Wasm pill demo & landing page.
   - **Verified Benchmarks Table** right above the fold (RAM, Disk, Latency, VRAM release, Key Swallow).
   - **Quick Install** (`.deb`, `.rpm`, `AppImage`, build from source) in crisp copyable blocks.
   - **Supported Models Table** (engine, hardware target, speed/accuracy notes, license).
   - **4-Process Architecture** (clean diagram + why zero-Electron/disposable-worker isolation matters).
   - **Contributing & Agent-Friendly Docs** (`PLAN.md`, `BLOOD_CHEATSHEET.md`, `TASK_CARDS.md`, `CONTRACTS.md`).
   - **Acknowledgments & Licenses** (`Handy`, `OpenWhispr`, `whisper.cpp`, `sherpa-onnx`, `miniaudio`, `NVIDIA Parakeet`, `Silero VAD`, `Blood`).
