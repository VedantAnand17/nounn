# Exclusive shortcuts on Linux

Choosing a bare modifier such as Right Alt opts into exclusive keyboard forwarding.
While armed, the key belongs to Vox even when idle, including taps and combinations such as AltGr.
Choose F8 for desktop shortcuts without keyboard forwarding.

**Hold both Shift keys and press Escape to release every keyboard.**
To rearm, use Advanced, Permissions, Input monitoring, Open settings.
The same retry applies after lock, suspend, or a keyboard change.
The tray and `vox --toggle` remain available when the shortcut is off.

## Requirements

Use a local, unlocked logind session on seat0 with readable evdev keyboards, writable /dev/uinput and a kernel with pidfds.
Install vox-keys beside vox.
The package grants no privileges and changes no keymaps.
Keyboard access exposes sensitive input and uinput allows arbitrary injection.
Do not enable these permissions system-wide.

The helper checks udev keyboard classification, physical ancestry, capabilities, identity, and evidence that a supported desktop process has both the source and mirror open.
A mixed pointer device, unexpected keyboard, inaccessible compositor descriptors or a failed grab can prevent activation.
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
Parent death also kills the owner.
Kernel close releases grabs after exit, including on SIGKILL.
Scheduler delays or uninterruptible kernel waits can extend the lease.
Loss of synchronization, a full socket, a mirror write error or an emergency chord disarms the filter.

## Testing

Run `python3 tools/gate os/linux/evdev os/linux/keys` with the Hotkeys card.
The tests use pipes, socketpairs and a stopped child.
Use an isolated guest for kernel grab and recovery tests.
Never exercise live key presses or grabs from the test suite on a desktop.
