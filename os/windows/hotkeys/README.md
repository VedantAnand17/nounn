# Windows hotkeys

| File | Purpose |
|---|---|
| `state.h` | Key table and press state. No Windows headers. |
| `hotkey_queue.h` | Queue between the hook and the app. A test keeps it equal to the copy for macOS. |
| `state_test.c` | Every transition, on any host |
| `hotkeys.c` | Hook thread and Win32 calls |
| `test.c` | The native callbacks, without installing a hook or generating input |

Run the state test with `cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined state_test.c -o state_test && ./state_test`.
On Windows, build with MinGW-w64 or Clang in C11 mode and link user32.
Run the callback test with `gcc -std=c11 -Wall -Wextra -Werror test.c -luser32 -o test.exe` and `test.exe`.

## Keys

`vx_hook_open` accepts sided Shift, Ctrl, Alt and Windows keys, F1 to F24, Pause and Insert.
It refuses typing keys, including the Insert on numpad 0.
NULL means unavailable.
Some keyboards release Pause at once, so it may not work as a hold key.

## Right Alt and AltGr

Windows adds a synthetic Left Ctrl, marked by scan code bit `0x200`, directly before a Right Alt that acts as AltGr.
The hook checks each press for that marker, so it follows layout switches without checking the layout.

| Press | `take_altgr` false | `take_altgr` true |
|---|---|---|
| Plain Right Alt | Consumed, VX_DOWN and VX_UP | Same |
| AltGr | Passes to the application | All four events consumed, VX_DOWN and VX_UP |

`vx_hook_last_was_altgr` reports the latest Right Alt press.
The wake event also fires, with an empty queue, when that answer becomes true.
Use it to tell the user that Right Alt is AltGr on their layout.
Ownership is decided on key down and does not change during the press.

## Events

Wait on the borrowed auto-reset HANDLE from `vx_hook_wake` with the native Windows event loop.
Never narrow it to an integer file descriptor.
Drain `vx_hook_next` to VX_EMPTY on every wake.
VX_CANCEL invalidates earlier edges and must cancel dictation without delivering a transcript.
On shutdown, stop waiting and call `vx_hook_close` on the consumer thread.

A lock, UAC prompt or Ctrl+Alt+Del hides the key release from the hook.
A desktop switch during a claimed press therefore sends VX_CANCEL.
After the switch, auto-repeat cannot start a new press and the release passes through so the key cannot stay stuck.
A new press within 500 ms of returning may be taken for auto-repeat and ignored.

Nounn's injector must set `dwExtraInfo` to `VX_INJECT_TAG`.
All other injected keys count, so PowerToys and AutoHotkey remaps work.

## Limits

The hook applies to the caller's desktop.
It gets no keys while an elevated window has focus, unless Nounn is elevated too.
Windows can silently remove a slow hook.
Keep a recording limit and provide a visible retest action.
Before application integration, exercise layout changes, pre-held Ctrl, both release orders, SendInput, UAC, lock and Electron menus on native Windows.
Measure the callback and wake delay separately under load.
