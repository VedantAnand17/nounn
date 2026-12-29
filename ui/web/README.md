# Nounn web demo

A scripted dictation in the browser, drawn by the real `nounn.ui.pill` and `nounn.ui.main` through WebAssembly.
It uses no microphone and no speech model.

```text
script.blood ──▶ nounn.contracts.Pill ──▶ nounn.ui.pill ─┐
     │                                                   ├─▶ ui.web.Surface ─▶ surface.wasm ─▶ host.js ─▶ canvas
     └───────▶ nounn.contracts.Snapshot ─▶ nounn.ui.main ┘
```

## Build and open

Needs Blood 0.0.25 and `wasm-ld` from LLVM.
Run from the repository root, with `ui/web` in `workspace.blood` and `package.lock` up to date.

```sh
blood pkg fetch
ui/web/build.sh
python3 -m http.server 8000 --bind 127.0.0.1 --directory ui/web/dist
```

Open <http://127.0.0.1:8000>.
A `file://` page cannot load the module.

`ui/web/dist` is git-ignored and self-contained, so any static host can serve it.
Serve `.wasm` as `application/wasm` and turn on compression.
Set `NOUNN_DB` to use a separate Blood store.

## Test

```sh
blood test ui/web
blood run nounn.ui.web.main
```

The second command plays one session without a window and exits 0 once its text lands.

## Files

| File | Holds |
|---|---|
| `script.blood` | The lines, sound levels and starting data |
| `demo.blood` | State and messages, standing in for `nounn` |
| `view.blood` | The page layout |
| `main.blood`, `planes.blood` | The Wasm exports `host.js` calls |
| `index.html` | The host page |
| `build.sh` | The Wasm build, plus the browser host from the locked `ui.web` package |

## Limits

- The browser host measures text at a fixed width per character. `index.html` condenses labels that the font draws wider.
- The host paints a wrapped line as one clipped row, so keep scripted lines within 28 characters.
- Pages narrower than 680 px show the note and pill without the main window.
