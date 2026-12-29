# macOS hotkeys

| File | Purpose |
|---|---|
| `state.h` | Key table, press state and recovery budget. No Apple headers. |
| `hotkey_queue.h` | Queue between the tap and the app. A test keeps it equal to the copy for Windows. |
| `state_test.c` | Every transition, on any host |
| `hotkeys.c` | Event tap thread and Apple calls |
| `test.c` | The native callback, without posting events |
| `hotkeys.blood` | The binding: chord names, waiting for the permission, and cancels |
| `hotkeys_tests.blood` | The binding's rules against a fake tap, on any host |

Run the state test with `cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined state_test.c -o state_test && ./state_test`.
On a Mac, build the adapter with `clang -std=c11 -Wall -Wextra -Werror -c hotkeys.c`.
Link ApplicationServices, Carbon and CoreFoundation.
Build the callback test with `clang -std=c11 test.c -framework ApplicationServices -framework Carbon -framework CoreFoundation -o test` and run `./test`.

## Keys

`vx_tap_open` accepts left and right Option, Command and Control, Fn, and F1 to F20.
macOS assigns no key codes to F21 to F24.
F1 to F12 arrive as function keys only when they are not acting as media keys.
A side bit in the event flags decides which modifier is down.
Remappers may omit both side bits, and then the generic modifier flag decides.

Call `vx_tap_trusted(true)` only in response to a user selecting Accessibility setup.
A NULL result means exclusive input is unavailable.
The adapter requests an active session tap and owns a dedicated run loop.
The injector must set kCGEventSourceUserData to VX_INJECTION_TAG.

## Events

Monitor the borrowed `vx_tap_fd` and drain `vx_tap_next` to VX_EMPTY on every wake.
VX_CANCEL invalidates the old generation and must abort capture without delivering text.
Check `vx_tap_enabled` after cancellation.
On session changes or shutdown, cancel capture, unregister the descriptor and call `vx_tap_close` on the consumer thread.

| Cause | Result |
|---|---|
| macOS disables the tap | VX_CANCEL, then the tap is enabled again |
| More than 5 recoveries in 10 seconds | VX_CANCEL, and the tap stops |
| Secure Input starts during a press | VX_CANCEL within about 0.5 seconds |
| Accessibility trust is lost during a press | VX_CANCEL within about 0.5 seconds, and the tap stops |

After a cancel, auto-repeat cannot start a new press and the release passes through so the key cannot stay stuck.
Any application can hold Secure Input, and holds are cancelled for as long as it does.

## Limits

A successful open does not prove live coverage.
Require a hold and release test, especially for Fn and Globe.
Verify simultaneous Option sides, dead keys, mouse flags, Secure Input, permission revocation and timeout recovery on a Mac.
System actions and applications querying physical device state can precede or bypass a session event tap.
