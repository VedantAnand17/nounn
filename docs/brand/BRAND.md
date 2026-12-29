# vox — Open-Source Brand Book & Design System

> **Version:** `1.0` · **Applies to:** Desktop App (`ui/main/`, `ui/pill/`), Linux/macOS/Windows Packaging, Website (`site/`), Wasm Demo (`ui/web/`), and `README.md`  
> **Source of Truth:** Harmonized 1:1 with [`ui/pill/pill.blood`](../../ui/pill/pill.blood) and [`ui/pill/motion.blood`](../../ui/pill/motion.blood).

---

## 1. Positioning, Story & Naming

### 1.1 Core Positioning
**`vox` is the Ghostty / Zed of local voice dictation.**

It is a native, MIT-licensed, GPU-accelerated push-to-talk dictation client written in Blood `0.0.25`. Visually and experientially, `vox` rejects both "cloud-AI purple sparkle slop" and "unstyled toolkit grey." Its aesthetic anchor is an **anodized obsidian acoustic instrument**:
- **Systems rigor** of Ghostty and Zed (native metal, `14.5 MiB` idle RAM, `50 MiB` on disk, zero Electron, disposable inference workers).
- **Surface precision** of Linear, Raycast, and `designengineer.tools` (perceptual dark slate hierarchy, `1px` architectural hairlines, tabular numerals, `0 ms` snap-in hover interactions).
- **Hardware tactility** of Braun and Teenage Engineering (physical keycap affordances, surgical coral live-REC LED, center-out studio VU-meter acoustics).

### 1.2 Tagline & Copy Hierarchy

| Slot | Approved Copy | Usage |
|---|---|---|
| **Primary Tagline** | **Hold a key. Speak. It types.** | Website hero `<h1>`, `social-og.svg`, `readme-hero.svg`, `ui/web/index.html` |
| **Product Descriptor** | Native GPU push-to-talk dictation — 100% local, zero Electron. | Hero subhead, GitHub repository description, package metadata |
| **One-Line OSS Bio** | `vox` — MIT-licensed native voice-to-text in `14.5 MiB` idle RAM, built in Blood `0.0.25`. | Package descriptions (`.deb`, `.rpm`, AppImage), social bios |

### 1.3 Naming Story & Distribution Strategy
- **Name:** **`vox`** (always set in **lowercase** `vox` in prose, CLI, UI, and wordmark — never `VOX`, rarely `Vox` except OS desktop entry title-case requirements).
- **Etymology & Phonetics:** Latin *vōx* ("voice, sound, utterance"). One syllable, three letters, immediate phonetic punch, effortless CLI ergonomics (`vox`, `vox-ui`, `vox-asr`, `vox-keys`).
- **Namespace & Collision Discipline:** Because bare `vox` is crowded on GitHub (`app-vox/vox`, `rtk-ai/vox`, `jeffrichley/vox`), Homebrew Cask (`VOX Music Player`), and AUR:
  1. **Always pair** the `vox` wordmark with the **V-Crest Acoustic Mark** and explicit descriptor (`vox — Local GPU push-to-talk dictation`).
  2. **Scope crowded distribution registries** (`vox-dictate` for Homebrew cask/AUR/web domain if needed) while keeping the local CLI binary and UI brand `vox`.
  3. **Pre-vetted v1.0 fallback candidates** (verified low-collision in voice dictation, documented in [`RESEARCH.md`](RESEARCH.md)): **`voco`** (closest phonetic twin — Latin *"I call/speak"*), **`takt`** (German *"beat/cadence/tactility"* — peak Braun/Teenage Engineering fit), **`lilt`**, and **`timbre`**.

---

## 2. Voice & Tone

`vox` speaks like a calm systems engineer who measured the hardware before writing the sentence. Short declarative clauses, concrete units (`MiB`, `ms`, `µs`), honest platform boundaries, zero hype.

| Principle | Say This | Never Say This |
|---|---|---|
| **Empirical over magical** | `356 ms on RTX 3050 · 14.5 MiB idle RAM` | `Blazing-fast AI-powered magic!` |
| **Direct over verbose** | `Hold a key. Speak. It types.` | `Unlock 10× productivity with next-gen voice AI.` |
| **Honest over vague** | `Text leaves this computer only when Polish is enabled.` | `Military-grade private AI assistant.` |
| **Specific states** | `Starting`, `Transcribing`, `Done`, `Could not transcribe` | `Warming up the neural engine...`, `Oops! Something went wrong!` |
| **Honest platform status** | `Linux (Wayland & X11) verified live; macOS/Windows native adapters built, awaiting hardware verification.` | `Seamless everywhere on all platforms!` |

---

## 3. Design Token System

`vox` operates a **dual-polarity neutral system** anchored to cool ~250° low-chroma obsidian/alabaster neutrals. Over **92% of any interface stays neutral**; chromatic color is reserved strictly for **functional dictation telemetry and semantic state**.

### 3.1 Surface Hierarchy

| Token | Role | Dark Obsidian (Primary) | Blood `u32` | Light Alabaster (Secondary) |
|---|---|---|---|---|
| `bg.canvas` | App window backdrop, page background | `#090a0e` | `0x090a0e` | `#fafafa` |
| `bg.pill` | Floating 60 Hz HUD capsule (`97%` alpha in `pill.blood`) | `#0c0d12` | `0x0c0d12` | `#0c0d12` *(pill stays obsidian)* |
| `bg.surface1` | Primary cards, sidebar, bento tiles | `#0f1117` | `0x0f1117` | `#ffffff` |
| `bg.surface2` | Elevated controls, inputs, segments, hover fills, keycap face | `#151821` | `0x151821` | `#f1f2f6` |
| `bg.surface3` | Pressed states, active segment pill, keycap hover | `#1c202c` | `0x1c202c` | `#e6e8ef` |
| `bg.well` | Recessed tracks (progress bar trough, input well, icon dish) | `#0a0b10` | `0x0a0b10` | `#eaecf2` |

> **Pill Glass Rule:** The floating HUD pill (`ui/pill/pill.blood`) **always** renders in obsidian glass (`#0c0d12` at `97%` alpha) even over light desktop apps or the Alabaster light website mode, providing guaranteed high contrast for the luminous Cyan→Mint waveform across any wallpaper or editor theme.

### 3.2 Hairline Borders & Specular Rims

| Token | Role | Dark Obsidian | Light Alabaster |
|---|---|---|---|
| `border.subtle` | Structural grid lines, card dividers | `rgba(255, 255, 255, 0.06)` (`#1a1d27`) | `rgba(17, 19, 24, 0.07)` (`#e8e9ee`) |
| `border.default` | Card edges, input outlines, bento tiles | `rgba(255, 255, 255, 0.09)` (`#212533`) | `rgba(17, 19, 24, 0.10)` (`#dfe1e8`) |
| `border.strong` | Hover borders, tactile keycap rim, active controls | `rgba(255, 255, 255, 0.16)` (`#313647`) | `rgba(17, 19, 24, 0.18)` (`#c9cdd8`) |
| `border.specular` | Pill outer rim (`pill.blood` `0xffffff` @ `16%`) | `rgba(255, 255, 255, 0.16)` | `rgba(255, 255, 255, 0.16)` |
| `border.inset` | Pill inner top sheen (`pill.blood` `0xffffff` @ `5%`) | `rgba(255, 255, 255, 0.05)` | `rgba(255, 255, 255, 0.05)` |
| `border.focus` | Keyboard focus ring | `rgba(79, 216, 240, 0.65)` | `rgba(12, 108, 135, 0.55)` |

### 3.3 Text Hierarchy & Verified WCAG 2.1 Contrast

Every foreground token is mathematically verified to pass **WCAG AA (≥ 4.5:1)** on Canvas, Surface 1, AND Surface 2 in both modes; primary and secondary text pass **WCAG AAA (≥ 7.0:1)**.

| Token | Dark Hex (`u32`) | Contrast vs `#090a0e` / `#0f1117` / `#151821` | Light Hex | Contrast vs `#fafafa` / `#ffffff` / `#f1f2f6` | WCAG |
|---|---|---|---|---|---|
| `text.primary` | `#f4f4f7` (`0xf4f4f7`) | **18.02** / **17.19** / **16.15** | `#111318` | **17.80** / **18.58** / **16.61** | AAA |
| `text.secondary` | `#a1a7b8` (`0xa1a7b8`) | **8.23** / **7.85** / **7.37** | `#4b5263` | **7.49** / **7.82** / **6.99** | AAA / AA+ |
| `text.muted` | `#7b8299` (`0x7b8299`) | **5.18** / **4.94** / **4.64** | `#636b7e` | **5.11** / **5.34** / **4.77** | AA |
| `text.disabled` | `#52586c` (`0x52586c`) | Decorative / disabled only | `#8d94a5` | Decorative / disabled only | — |

### 3.4 Semantic Dictation State Colors (Locked to `ui/pill/pill.blood`)

| State / Telemetry Role | Dark Hex (`u32`) | Dark Contrast (vs `#0c0d12` / `#151821`) | Light Hex | Light Contrast (vs `#fafafa` / `#f1f2f6`) | Usage |
|---|---|---|---|---|---|
| **Idle / Quiet Slate** | `#7f8ab8` (`0x7f8ab8`) | **5.76** / **5.26** (AA) | `#55608a` | **5.87** / **5.48** (AA) | Silent waveform baseline, idle pill rim, subtle badges |
| **Starting / Arming Amber** | `#f7b955` (`0xf7b955`) | **11.11** / **10.15** (AAA) | `#a34806` | **5.77** / **5.38** (AA) | `Arming` orb, model loading, warning callouts, fallback readiness |
| **Listening Cyan** | `#4fd8f0` (`0x4fd8f0`) | **11.47** / **10.48** (AAA) | `#0c6c87` | **5.73** / **5.35** (AA) | Primary acoustic accent, mid-energy waveform bars, links, GPU stats, primary button/focus |
| **Listening Mint** | `#6ff5c0` (`0x6ff5c0`) | **14.32** / **13.08** (AAA) | `#047857` | **5.25** / **4.90** (AA) | Peak voice energy (`bar_ink` top stop), headline RAM telemetry |
| **Transcribing Indigo → Cyan** | `#7f8ab8` → `#4fd8f0` *(web hi `#818cf8`)* | **5.76–11.47** (AA–AAA) | `#4a55a2` → `#0c6c87` | **6.46 / 5.73** (AA) | 9-bar `Working` comet sweep (`draw_comet`), inference worker status |
| **Done / Active Emerald** | `#34d399` (`0x34d399`) | **10.10** / **9.22** (AAA) | `#057a55` | **5.13** / **4.79** (AA) | `Done` stroke-draw checkmark, active model badge, granted permissions, copied state |
| **Live REC / Error Coral** | `#ff6b61` (`0xff6b61`) | **6.96** / **6.36** (AA+) | `#c72c22` | **5.28** / **4.92** (AA) | Live mic REC orb (`draw_orb`), brand crown dot, transcription error, destructive actions |

**Subtle Semantic Badge Tints (Surface Fills):**
- Dark mode badge fill: mix state color at `12%` opacity over `#0f1117`, with `28%` opacity `1px` border.
- Light mode badge fill: mix state color at `10%` opacity over `#ffffff`, with `24%` opacity `1px` border.

### 3.5 Copy-Paste Reference: Blood `0.0.25` Constants (for `ui/main/`)

```blood
// Obsidian Surface Ladder (vox Brand System v1.0)
const BG_CANVAS: u32     = 0x090a0e
const BG_PILL: u32       = 0x0c0d12
const BG_SURFACE_1: u32  = 0x0f1117
const BG_SURFACE_2: u32  = 0x151821
const BG_SURFACE_3: u32  = 0x1c202c
const BG_WELL: u32       = 0x0a0b10

// Text Hierarchy (WCAG AA/AAA verified on all obsidian surfaces)
const INK_PRIMARY: u32   = 0xf4f4f7
const INK_SECONDARY: u32 = 0xa1a7b8
const INK_MUTED: u32     = 0x7b8299
const INK_DISABLED: u32  = 0x52586c

// Semantic Acoustic States (1:1 with ui/pill/pill.blood)
const STATE_QUIET: u32   = 0x7f8ab8
const STATE_AMBER: u32   = 0xf7b955
const STATE_CYAN: u32    = 0x4fd8f0
const STATE_MINT: u32    = 0x6ff5c0
const STATE_INDIGO: u32  = 0x818cf8
const STATE_EMERALD: u32 = 0x34d399
const STATE_CORAL: u32   = 0xff6b61

// Hairline Borders (pass alpha to ui.Color.from_rgb(0xffffff, alpha))
// subtle = 0.06 | default = 0.09 | strong = 0.16 | inset = 0.05
```

### 3.6 Copy-Paste Reference: CSS Custom Properties (for `site/` & `ui/web/`)

```css
:root,
[data-theme="dark"] {
  color-scheme: dark;
  --vox-canvas: #090a0e;
  --vox-pill: #0c0d12;
  --vox-surface-1: #0f1117;
  --vox-surface-2: #151821;
  --vox-surface-3: #1c202c;
  --vox-well: #0a0b10;

  --vox-border-subtle: rgba(255, 255, 255, 0.06);
  --vox-border: rgba(255, 255, 255, 0.09);
  --vox-border-strong: rgba(255, 255, 255, 0.16);
  --vox-focus: rgba(79, 216, 240, 0.65);

  --vox-text: #f4f4f7;
  --vox-text-secondary: #a1a7b8;
  --vox-text-muted: #7b8299;
  --vox-text-disabled: #52586c;

  --vox-quiet: #7f8ab8;
  --vox-amber: #f7b955;
  --vox-cyan: #4fd8f0;
  --vox-mint: #6ff5c0;
  --vox-indigo: #818cf8;
  --vox-emerald: #34d399;
  --vox-coral: #ff6b61;
}

[data-theme="light"] {
  color-scheme: light;
  --vox-canvas: #fafafa;
  --vox-pill: #0c0d12;
  --vox-surface-1: #ffffff;
  --vox-surface-2: #f1f2f6;
  --vox-surface-3: #e6e8ef;
  --vox-well: #eaecf2;

  --vox-border-subtle: rgba(17, 19, 24, 0.07);
  --vox-border: rgba(17, 19, 24, 0.10);
  --vox-border-strong: rgba(17, 19, 24, 0.18);
  --vox-focus: rgba(12, 108, 135, 0.55);

  --vox-text: #111318;
  --vox-text-secondary: #4b5263;
  --vox-text-muted: #636b7e;
  --vox-text-disabled: #8d94a5;

  --vox-quiet: #55608a;
  --vox-amber: #a34806;
  --vox-cyan: #0c6c87;
  --vox-mint: #047857;
  --vox-indigo: #4a55a2;
  --vox-emerald: #057a55;
  --vox-coral: #c72c22;
}
```

---

## 4. Typography System

### 4.1 Font Families
- **UI Grotesk (Web & Brand Docs):** `'Geist', 'Inter', -apple-system, BlinkMacSystemFont, 'Segoe UI', sans-serif` (enable OpenType `cv01`, `ss03` when Inter is active; apply `text-wrap: balance` on display headings and `text-wrap: pretty` on body copy).
- **Tabular Mono (Web & Brand Docs):** `'Geist Mono', 'JetBrains Mono', ui-monospace, SFMono-Regular, Menlo, monospace` with `font-variant-numeric: tabular-nums`.
- **Desktop Native (Blood `0.0.25`):**
  - Body & controls: `ui.FACE_REGULAR`
  - Headings, buttons, tabs, pill status: `ui.FACE_MEDIUM`
  - Shortcuts, timers, timestamps, byte counts, telemetry: `ui.FACE_TABULAR_MONO`

### 4.2 Modular Type Scale

| Role | Size | Line Height | Weight / Blood Face | Tracking | Usage |
|---|---|---|---|---|---|
| **Display Hero** (Web) | `clamp(38px, 6vw, 60px)` | `1.06` | `600` | `-0.035em` | Landing hero (`Hold a key. Speak. It types.`) |
| **Section H2** (Web) | `clamp(24px, 3vw, 34px)` | `1.15` | `600` | `-0.025em` | Benchmarks, Architecture, Models |
| **Window Title** (Desktop) | `16px` | `22px` | `ui.FACE_MEDIUM` (`600`) | `-0.015em` | Settings shell header |
| **Card Title** (Desktop/Web) | `14px` | `20px` | `ui.FACE_MEDIUM` (`600`) | `-0.01em` | Grouped preference & model cards |
| **Body / Control** | `13px` (desktop) / `15px` (web) | `1.45–1.55` | `ui.FACE_REGULAR` (`400`) | `0` | Setting rows, descriptions, transcripts |
| **Pill Status** | `13px` | `18px` | `ui.FACE_MEDIUM` (`500`) | `0` | `Starting`, `Transcribing`, `Done` |
| **Compact Caption / Detail** | `12px` | `16px` | `ui.FACE_REGULAR` (`400`) | `0` | Helper notes, licenses, model sublines |
| **Mono Keycap / Telemetry** | `11–13px` | `16px` | `ui.FACE_TABULAR_MONO` (`500`) | `0.02em` | `Right Alt`, `0:04`, `14.5 MiB`, `356 ms`, History timestamps |
| **Eyebrow / Section Label** | `11px` | `14px` | Mono `500`, uppercase | `0.08em` | Bento headers, telemetry captions |

---

## 5. Spacing, Radii & Elevation

### 5.1 Spacing Grid
Strict **4 px base grid**: `4`, `8`, `12`, `16`, `24`, `32`, `48`, `64 px`.
- **Desktop (`ui/main/`):**
  - Window inner padding: `20px` horizontal, `16px` vertical
  - Card stack gap: `12px` or `16px`
  - Card internal padding: `16px` (`12px` vertical for compact rows)
  - Control cluster gap: `8px` · Label-to-detail gap: `4px` · Row label-to-control gap: `16px`
- **Web (`site/`):**
  - Max content measure: `1040px` (`65rem`)
  - Section vertical rhythm: `64px`–`96px` desktop, `48px` mobile
  - Coarse touch targets: expand small icon buttons/toggles to `44×44px` hit area via `::after`

### 5.2 Border Radii

| Token | Value | Usage |
|---|---|---|
| `radius.xs` | `4px` | Progress bar track, waveform bars (`1.5px` at 3px bar width) |
| `radius.sm` | `6px` | Text inputs, inline chips, tactile `<kbd>` badges |
| `radius.md` | `8px` | Buttons, segmented controls, interactive rows |
| `radius.lg` | `12px` | Desktop cards, callouts, tactile hero keycap |
| `radius.xl` | `16px` | Web bento containers, README hero panel (`18px`) |
| `radius.pill` | `20px` / `9999px` | 40px HUD capsule (`H / 2`), status pills, avatar/cancel buttons |
| `radius.squircle` | `24.1%` (`112/464`) | App icon chassis (`app-icon.svg`) |

### 5.3 Elevation & Shadow Philosophy
- **Inline surfaces (cards, tiles, inputs):** **Zero drop shadow.** Depth comes strictly from surface luminance steps (`#090a0e → #0f1117 → #151821`) and `1px` hairlines (`border.default`).
- **Floating HUD (`ui/pill/`):** 16-layer quadratic-alpha capsule shadow (`0x000000`, `0.075 * near^2`, `dy = +5px`, spread `22px`) + 16-layer quadratic state glow (`accent`, `0.030 * glow * near^2`, spread `20px`) + `1px` specular outer rim + `1px` inner sheen.

---

## 6. Motion & Acoustic Ballistics

### 6.1 Native Pill Physics (Verbatim from `ui/pill/motion.blood`)

| Parameter | Exact Value | Behavior |
|---|---|---|
| **Capsule Dimensions** | `H = 40px`, `W_max = 220px`, `HALO = 28px` | State widths: `Arming = 148`, `Listening = 220`, `Working = 184`, `Error = 176`, `Done = 92` |
| **Width Morph Spring** | `ω = 23.0 rad/s`, `ζ = 0.78`, `STEP_MS = 4 ms` | Settles in ~`270 ms` with one crisp, restrained overshoot |
| **Presence Entrance / Exit** | Entrance `180 ms` cubic ease-out (`1 - (1-x)^3`), scale `0.94 → 1.00`; Farewell `DONE_MS = 840 ms` (`FADE_MS = 220 ms`), `QUIET_MS = 180 ms` | Smooth non-jarring entry; `Done` stays readable before dissolving |
| **Content Gating** | `inside(p, reach) = clamp((width/2 - reach) / 8, 0, 1)` | Inner waveform bars, timer, and cancel button appear only once the expanding spring clears their x-coordinate |
| **24-Bar Acoustic VU Envelope** | `τ_up = 35 ms` attack, `τ_down = 150 ms` release; center-out mirror (`RINGS = 12`) with parabolic taper `1.0 - 0.72 * (d/12)^2` | Studio meter responsiveness: snaps up on consonants, glides smoothly down on silence |
| **Silence Breathing Ripple** | `period = 1800 ms`, phase lag `110 ms/ring`, amplitude `(0.12 + 0.11 * breath) * (1 - energy)` | Keeps silent mic visibly alive; disappears organically once voice energy arrives |
| **Transcribing Comet** | `9` bars (`2px` wide, `4px` pitch), `1100 ms` loop, asymmetric exponential crest (`exp(-x²·1.6)` front / `exp(-x·0.55)` tail) | Distinct directional "processing" feel, `QUIET → CYAN` |
| **Done Checkmark** | 2-leg `2.2px` round-cap emerald stroke (`300 ms` total, `60 ms` delay: `0–35%` down-stroke, `35–100%` up-stroke) | Confirms text actually landed in the focused app |

### 6.2 Web & Desktop Micro-Interactions
- **Zero-Latency Hover Entry (`designengineer.tools` rule):** Hover-in transitions fire at **`0 ms`** (`transition: none` on `:hover` for instant physical responsiveness); hover-out releases smoothly over **`220 ms cubic-bezier(0, 0.55, 0.45, 1)`** (`easeOutCirc`).
- **Tactile Keycap Press:** `translateY(2px)` depression on active hold with top-rim brightening and emerald indicator LED activation.
- **Reduced Motion (`prefers-reduced-motion: reduce`):** Disable continuous breathing ripples, comet loops, and spring overshoots; snap capsule width cleanly and display static high-contrast state indicators.

---

## 7. Logo, Iconography & Asset Usage Rules

### 7.1 Brand Asset Inventory (`/home/vedant/Projects/vox/branding/`)

| File | ViewBox | Purpose |
|---|---|---|
| [`branding/logo-mark.svg`](../../branding/logo-mark.svg) | `0 0 64 64` | Standalone V-Crest Acoustic Mark (favicons, badges, compact nav, avatar) |
| [`branding/logo-wordmark-dark.svg`](../../branding/logo-wordmark-dark.svg) | `0 0 160 64` | Primary full lockup (mark + custom pure-vector lowercase `vox`) for dark obsidian backgrounds |
| [`branding/logo-wordmark-light.svg`](../../branding/logo-wordmark-light.svg) | `0 0 160 64` | Full lockup with WCAG AA light-mode teal/emerald/coral palette for alabaster backgrounds |
| [`branding/app-icon.svg`](../../branding/app-icon.svg) | `0 0 512 512` | Anodized obsidian squircle + recessed keycap well + luminous V-Crest mark (Linux `.desktop`, dock, macOS squircle, Windows icon source) |
| [`branding/social-og.svg`](../../branding/social-og.svg) | `0 0 1200 630` | GitHub Social Preview & Open Graph card with verified measured telemetry |
| [`branding/readme-hero.svg`](../../branding/readme-hero.svg) | `0 0 1200 360` | Self-framed wide GitHub `README.md` hero banner (crisp on both GitHub Dark & Light) |

### 7.2 Anatomy of the V-Crest Acoustic Mark
Built on a mathematical **`64 × 64` master grid** (exact `4×` multiple of a `16 × 16` system tray icon):
- **Five vertical stadium bars** (`width = 8`, `rx = 4`, `4`-unit inter-bar gaps → exact **`2px` bars / `1px` gaps** at `16px`!) whose lengths follow the pill's parabolic voice curve (`20 → 28 → 31 → 28 → 20`) while stepping downward to form an unmistakable geometric **`V`**.
- **Crown Live-REC Orb** (`cx = 32, cy = 13, r = 4.2`) in surgical Coral (`#ff6b61` dark / `#c72c22` light), nestled inside the V cradle with `7.8` units of clean vertical separation (`~2px` at `16px`) so it never fuses with the center bar.

### 7.3 Context-Specific Iconography Rules

| Context | Target Size | Variant & Rules |
|---|---|---|
| **System Tray / Menu Bar** | `16×16 px` (`22×22 px` HiDPI) | Use **monochrome `currentColor` silhouette** (no gradients, no squircle frame). Optional single-dot state override: switch crown orb to `#ff6b61` when actively listening or `#f7b955` when arming. |
| **Linux Dock / `.desktop` / App Launcher** | `32×32 px` – `64×64 px` | Use `branding/app-icon.svg` (copied to `packaging/linux/vox.svg`). High-contrast rim keeps the dark chassis cleanly separated on both dark and light docks. |
| **macOS App Bundle / Big Sur+ Squircle** | `512×512 px` (`1024×1024 px` `@2x`) | Use `branding/app-icon.svg` directly — the `464×464` (`rx = 112`) chassis already includes macOS-compliant `24px` (`~4.7%`) optical margin. |
| **Favicon** | `16×16 px` / `32×32 px` SVG | Use `branding/app-icon.svg` (reads crisply against both light and dark browser tabs) or `branding/logo-mark.svg` on dark tabs. |

**Canonical 16px Monochrome System Tray SVG (`currentColor`):**
```xml
<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16" viewBox="0 0 64 64" fill="currentColor">
  <circle cx="32" cy="13" r="4.2"/>
  <rect x="4"  y="14" width="8" height="20" rx="4"/>
  <rect x="16" y="19" width="8" height="28" rx="4"/>
  <rect x="28" y="25" width="8" height="31" rx="4"/>
  <rect x="40" y="19" width="8" height="28" rx="4"/>
  <rect x="52" y="14" width="8" height="20" rx="4"/>
</svg>
```

### 7.4 Clearspace, Minimum Sizes & Don'ts
- **Minimum Clearspace:** Maintain at least `0.25×` the mark height (`16` units on the `64` grid) on all four sides of `logo-mark.svg` and `logo-wordmark-*.svg`.
- **Minimum Render Sizes:** `logo-mark.svg` ≥ `16px`; `logo-wordmark-*.svg` ≥ `24px` height (`60px` width); `app-icon.svg` ≥ `16px`.
- **Do Not:**
  - Do not replace the custom vector wordmark with generic unkerned uppercase `VOX`.
  - Do not apply purple/magenta "AI sparkle" gradients, neon drop shadows, or stock microphone clip-art.
  - Do not place `logo-wordmark-dark.svg` on light surfaces or `logo-wordmark-light.svg` on dark surfaces.
  - Do not use the legacy mismatched `#ff5a3c` red from the pre-brand icon; always use `#ff6b61` (dark) or `#c72c22` (light).
