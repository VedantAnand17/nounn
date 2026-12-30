# Exclusive shortcuts on Linux

On Wayland a bare modifier such as Right Alt uses exclusive keyboard forwarding.
X11 grabs that one key itself and needs none of this.
While armed, the key belongs to Nounn even when idle, including taps and combinations such as AltGr.
Choose F8 for desktop shortcuts without keyboard forwarding.

**Hold both Shift keys and press Escape to release every keyboard.**
After that nothing is armed until you ask: use Advanced, Permissions, Input monitoring, Open settings.
A lock or a keyboard change also releases everything, and Nounn then keeps trying to bring the shortcut back.
A suspend does not by itself, but most desktops lock the screen for it.
The tray and `nounn --toggle` remain available when the shortcut is off.

## Requirements

Use a local, unlocked logind session on seat0 with readable evdev keyboards, writable /dev/uinput and a kernel with pidfds.
Install nounn-keys beside nounn.
The package grants no privileges and changes no keymaps.
Keyboard access exposes sensitive input and uinput allows arbitrary injection.
Do not enable these permissions system-wide.

The helper checks udev keyboard classification, physical ancestry, capabilities and identity.
It also needs evidence that the desktop has both the source and mirror open.
The desktop is the process that listens on the Wayland or X11 socket, whatever its name, or its direct parent or child if it opens no keyboard itself.
A keyboard that is also a pointer, or that cannot be opened, is left out and keeps typing by itself.
Inaccessible compositor descriptors or a failed grab can prevent activation.
Virtual keyboards, including ydotoold, stay independent.
Check the service log for device paths and the final exclusive readiness message.
Applications reading input outside the desktop, unsupported devices and the short handoff interval are outside the guarantee.
Per-device layouts, repeat and hardware LEDs can differ on a virtual keyboard.

## Process lifetime

The daemon passes one binding over a private socketpair.
One socket lifetime represents one generation.
The only replies are readiness and aggregate Down and Up edges.
On hangup the daemon discards pending edges and cancels a held recording.
A failed generation never becomes a passive listener.

The supervisor forks before any device opens.
The child owns all grabs and mirrors, and its forwarding loop renews a 500 ms lease every 50 ms.
The supervisor uses a pidfd to kill a stalled child.
It looks ten times per lease and kills after ten looks in a row without a beat.
All the time that passes while the supervisor itself is stopped counts as one look, so a suspend or a frozen session alone is not a stall.
Parent death also kills the owner.
Kernel close releases grabs after exit, including on SIGKILL.
Scheduler delays or uninterruptible kernel waits can extend the lease.
After lost input events the filter reads the real key state and releases stale keys.
A full socket, a mirror write error or an emergency chord disarms the filter.

The exit code tells why, see `../evdev/csrc/exits.h`.
Only a loss that passes is armed again, for as long as it takes, with waits from 0.5 to 32 seconds.
After five such tries the user is told once, and again only after the shortcut has held for a minute in between.
A crash of the filter, the emergency chord and missing access stay off until the user asks.
Refused access to all keyboards or to /dev/uinput counts as missing after 1.5 seconds in an active, unlocked session, and a session that does not belong to seat0 after about 5.
The daemon cancels a recording at the hangup and then waits up to 3 seconds for the exit code, not counting a pause of the daemon itself.
A supervisor that is still there after that is killed, and the shortcut stays off, because it may have been the emergency chord.
Logging never delays an end by more than 50 ms per line: a line that a full log does not take is dropped.
The service log gives the reason for every end that the supervisor lives to report.

A locked screen or a silent logind is waited out inside the helper with nothing open, and a held key for up to 10 seconds with nothing grabbed.
After a wake the desktop or a keyboard may need several tries to come back.
A desktop that never opens the mirrors cannot be told from one that is late, so it is tried for good and gets a new virtual keyboard about every 34 seconds.
Choose F8 there.
The supervisor remembers the emergency chord even if the filter then hangs, so it never leads to a new grab.

## Testing

Run `python3 tools/gate os/linux/evdev os/linux/keys` with the Hotkeys card.
The tests use pipes, socketpairs and a stopped child.
Use an isolated guest for kernel grab and recovery tests.
Never exercise live key presses or grabs from the test suite on a desktop.
