# Windows hotkeys

Build with MinGW-w64 or Clang in C11 mode and link user32.
Run the isolated callback test with `gcc -std=c11 -Wall -Wextra -Werror test.c -luser32 -o test.exe` and `test.exe`.
The test never installs a hook or generates input.

Call `vx_hook_open(VK_RMENU)` for Right Alt or `vx_hook_open(VK_F8)` for the alternative.
NULL means unavailable.
Right Alt requires the verified stock US keyboard layout on both the hook thread and the foreground thread.
An unknown layout, including an AltGr layout, disables the binding until explicit rearm.
An earlier Left Ctrl may already have been delivered when Right Alt arrives.
The hook never buffers Ctrl, fabricates a release, or treats matching timestamps as proof of AltGr.

Wait on the borrowed auto-reset HANDLE from `vx_hook_wake` with the native Windows event loop.
Never narrow it to an integer file descriptor.
Drain `vx_hook_next` to VX_EMPTY on every wake.
VX_CANCEL invalidates earlier edges and must cancel dictation without delivering a transcript.
On session lock, desktop transition or shutdown, cancel capture, stop waiting and call `vx_hook_close` on the consumer thread.
Open a fresh instance when rearming.

The hook applies to the caller's desktop.
Windows can silently remove a slow hook.
Keep a recording limit and provide a visible retest action.
Before application integration, exercise foreground layout changes, pre-held Ctrl, both release orders, SendInput, secure desktops, keyboard lock and Electron menus on native Windows.
Measure the callback and wake delay separately under load.
