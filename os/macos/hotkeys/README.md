# macOS hotkeys

Build the native adapter with `clang -std=c11 -Wall -Wextra -Werror -c hotkeys.c` using the macOS SDK.
Link ApplicationServices, Carbon and CoreFoundation.
Build the isolated test with `clang -std=c11 test.c -framework ApplicationServices -framework Carbon -framework CoreFoundation -o test`.
Run `./test` without posting events.

Call `vx_tap_trusted(true)` only in response to a user selecting Accessibility setup.
Open `vx_tap_open(kVK_RightOption)` for key 61 or `vx_tap_open(kVK_Function)` for key 63.
A NULL result means exclusive input is unavailable.
The adapter requests an active session tap and owns a dedicated run loop.
The injector must set kCGEventSourceUserData to VX_INJECTION_TAG.

Monitor the borrowed `vx_tap_fd` and drain `vx_tap_next` to VX_EMPTY on every wake.
VX_CANCEL invalidates the old generation and must abort capture without delivering text.
Check `vx_tap_enabled` after cancellation.
A disabled tap attempts recovery once while authorized.
On session changes or shutdown, cancel capture, unregister the descriptor and call `vx_tap_close` on the consumer thread.

A successful open does not prove live coverage.
Require a hold and release test, especially for Fn and Globe.
Verify simultaneous Option sides, dead keys, mouse flags, Secure Input, permission revocation and timeout recovery on a Mac.
System actions and applications querying physical device state can precede or bypass a session event tap.
