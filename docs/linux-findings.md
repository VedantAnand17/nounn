# Linux desktop findings

Read-only probe on 2026-12-28 IST.
No shortcuts were bound, input devices opened, keys sent or grabbed, selections accessed, dialogs requested or settings changed.
The outputs below show selected rows with spacing condensed.

| L0 question | Finding for this session |
|---|---|
| 1. Held chord | Both APIs expose both edges, but delivery across a physical hold remains unverified. |
| 2. Triggers | GTK rejects bare Right Alt and accepts Super+V and F8 offline, subject to GNOME approval and conflicts. |
| 3. Host registration | Register first if the launcher cannot guarantee the required app ID. |
| 4. Paste | GNOME Terminal binds Ctrl+Shift+V and Firefox defines Ctrl+V, pending a four-app test with both selections. |
| 5. RemoteDesktop | Keyboard access is available with consent, but prompt frequency remains unmeasured. |
| 6. Restore | Skip restore with plain wl-copy because no delay proves ownership and generation. |

## Session and Wayland registry

```console
$ . /etc/os-release; echo "$PRETTY_NAME / $XDG_SESSION_TYPE / $XDG_CURRENT_DESKTOP / $WAYLAND_DISPLAY"
Ubuntu 26.04.1 LTS / wayland / ubuntu:GNOME / wayland-0
$ gnome-shell --version
GNOME Shell 50.1
$ dpkg-query -W xdg-desktop-portal xdg-desktop-portal-gnome
xdg-desktop-portal        1.21.1+ds-1ubuntu3.2
xdg-desktop-portal-gnome  50.0-0ubuntu1
```

`wayland-info` was absent.
This little-endian probe sent only `wl_display.get_registry` and `wl_display.sync` and exited on the callback.
It never bound a seat or created a surface.

```sh
python3 - <<'PY' | grep -E 'layer_shell|virtual_keyboard|data_control|data_device|primary_selection|text_input|xdg_wm_base|foreign_toplevel'
import os, socket, struct
s = socket.socket(socket.AF_UNIX)
s.settimeout(3)
s.connect(os.path.join(os.environ["XDG_RUNTIME_DIR"], os.environ["WAYLAND_DISPLAY"]))
s.sendall(struct.pack("=6I", 1, 12<<16|1, 2, 1, 12<<16, 3))
def read(n):
    return s.recv(n, socket.MSG_WAITALL)
while True:
    obj, opcode, size = struct.unpack("=IHH", read(8))
    data = read(size-8)
    if obj == 3:
        break
    if obj == 2 and opcode == 0:
        name, n = struct.unpack_from("=II", data)
        print(data[8:7+n].decode(), struct.unpack("=I", data[-4:])[0])
s.close()
PY
```

```text
wl_data_device_manager 3
zwp_primary_selection_device_manager_v1 1
xdg_wm_base 7
zwp_text_input_manager_v3 1
```

There is no `zwlr_layer_shell_v1` on this GNOME display.
An ordinary xdg-shell window cannot guarantee bottom placement, stacking or focus behavior for the recording pill.
Use the tray and notifications here.
On KDE, Hyprland and Sway, enable the layer-shell HUD only when the compositor advertises that global.
Those desktops were not tested.
L3 should run its X11 checks under Xvfb, even if XWayland provides a `DISPLAY` here.

## L1 - Portal shortcuts

The following shell variables are reused below.

```sh
desktop=org.freedesktop.portal.Desktop
portal_path=/org/freedesktop/portal/desktop
backend=org.freedesktop.impl.portal.desktop.gnome
```

```console
$ busctl --user introspect "$desktop" "$portal_path" org.freedesktop.portal.GlobalShortcuts
.BindShortcuts       method   oa(sa{sv})sa{sv} o
.ConfigureShortcuts  method   osa{sv}          -
.CreateSession       method   a{sv}            o
.ListShortcuts       method   oa{sv}           o
.version             property u                1
.Activated           signal   osta{sv}         -
.Deactivated         signal   osta{sv}         -
.ShortcutsChanged    signal   oa(sa{sv})       -
$ busctl --user introspect "$backend" "$portal_path" org.freedesktop.impl.portal.GlobalShortcuts
.version             property u                1
.Activated           signal   osta{sv}         -
.Deactivated         signal   osta{sv}         -
.ShortcutsChanged    signal   oa(sa{sv})       -
```

Both implementations report version 1 even though introspection also lists `ConfigureShortcuts`.
Use `CreateSession`, `ListShortcuts` and one `BindShortcuts` attempt per session.
The returned object paths identify requests.
Wait asynchronously for `org.freedesktop.portal.Request.Response` and inspect the granted shortcut IDs and `trigger_description`.
The [portal specification](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.GlobalShortcuts.html) treats `preferred_trigger` as a preference.
Filter both edge signals by session and shortcut ID, map them to Down and Up and suppress duplicate Down while held.
Release on session closure or lost service and reconnect.
A person still needs to verify press, hold across repeat, release and rebinding.

### Trigger validation

```console
$ nm -D /usr/libexec/gnome-control-center-global-shortcuts-provider | grep gtk_accelerator_valid
U gtk_accelerator_valid
$ gsettings get org.gnome.desktop.wm.keybindings show-desktop
['<Primary><Super>d', '<Primary><Alt>d', '<Super>d']
```

The following command checks GTK accelerator validity offline without opening a display.

```sh
python3 - <<'PY'
from ctypes import CDLL
gtk = CDLL('libgtk-4.so.1')
for name, mask in [('Alt_R', 0), ('v', 1 << 26), ('F8', 0)]:
    key = gtk.gdk_keyval_from_name(name.encode())
    print(name, mask, gtk.gtk_accelerator_valid(key, mask))
PY
```

```text
Alt_R 0 0
v 67108864 1
F8 0 1
```

`1 << 26` is the GDK Super mask.
Offer an unclaimed chord or function key for push-to-talk.
An accelerator can pass GTK validation and still conflict with the desktop, as Super+D illustrates.
Route modifier-only requests to opt-in L2.

### Host identity

```console
$ busctl --user introspect "$desktop" "$portal_path" org.freedesktop.host.portal.Registry
.Register method   sa{sv} -
.version  property u      1
$ zgrep 'Require a valid AppID.*Global Shortcuts' /usr/share/doc/xdg-desktop-portal/NEWS.md.gz
- Require a valid AppID from apps to use the Global Shortcuts Portal (#1817)
```

An unsandboxed app can already have a valid inferred ID.
For reliable terminal launches, install a matching desktop file and call [Registry.Register](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.host.portal.Registry.html) once with its basename minus `.desktop` and an empty options dictionary.
Use the same D-Bus connection before any other portal call, including property queries.
A separate `busctl` invocation cannot register Nounn.
Repeat registration after portal restart.
This probe did not register an identity or test the launcher's inference.

## L2 - Optional evdev

```console
$ id -nG | tr ' ' '\n' | grep '^input$'
input
$ stat -c '%a %U:%G' /dev/input/event* | sort | uniq -c
17 660 root:input
$ for p in /dev/input/event*; do test -r "$p" && echo readable; done | sort | uniq -c
17 readable
$ for p in /dev/input/event*; do udevadm info -q property -n "$p" | grep '^ID_INPUT_KEYBOARD=1$'; done | sort | uniq -c
4 ID_INPUT_KEYBOARD=1
$ grep -w KEY_RIGHTALT /usr/include/linux/input-event-codes.h
#define KEY_RIGHTALT 100
```

These are permission and udev metadata checks.
Four tagged nodes can include virtual devices.
The input group grants broad access to keystrokes across applications.
Explain the exposure before opt-in and leave permissions unchanged.
Watch `/dev/input` before enumeration, rescan on creation, removal or overflow, and account for udev tags and permissions arriving after node creation.
Use nonblocking read-only descriptors in epoll and drain to EAGAIN without grabbing or logging keys.
For `EV_KEY` code 100, track each device's held state, ignore repeat value 2 and emit Up only after the last release, removal, HUP or ENODEV.
Use synthetic fixtures in tests.

## L4 - Wayland delivery

```console
$ dpkg-query -W wl-clipboard wtype ydotool
wl-clipboard  2.2.1-2build1
wtype         0.4-3build1
ydotool       1.0.4-3
$ systemctl --user is-active ydotool.service
active
$ ss -xa | grep -o '/run/user/[^ ]*/.ydotool_socket'
/run/user/1000/.ydotool_socket
$ stat -c '%a %U:%G %n' "$XDG_RUNTIME_DIR/.ydotool_socket" /dev/uinput
600 vedant:input /run/user/1000/.ydotool_socket
660 root:input /dev/uinput
$ test -w /dev/uinput && echo writable
writable
$ strings /usr/bin/wtype | grep '^zwp_virtual_keyboard_manager_v1$'
zwp_virtual_keyboard_manager_v1
$ ibus version
IBus 1.5.34-rc2
$ ibus engine
xkb:us::eng
```

`wtype` requires the missing virtual-keyboard global.
The text-input protocol and the running IBus XKB engine provide no general mechanism for an unrelated client to commit text into another application.
For GNOME, pass UTF-8 text to `wl-copy` on stdin and send only a configured key chord through the ydotool daemon.
Keep the transcript out of argv.
Check `YDOTOOL_SOCKET` before the runtime-directory default.
Run helpers off the event loop with a timeout.
If the clipboard succeeds but dispatch is unavailable, return `ClipboardOnly`.
After any possible dispatch, never retry with a second chord.

### Paste targets

```console
$ command -v gnome-terminal ghostty firefox code
/usr/bin/gnome-terminal
/usr/bin/firefox
$ gsettings get org.gnome.Terminal.Legacy.Keybindings:/org/gnome/terminal/legacy/keybindings/ paste
'<Control><Shift>v'
$ gsettings get org.gnome.desktop.interface gtk-enable-primary-paste
true
$ unzip -p /snap/firefox/current/usr/lib/firefox/omni.ja localization/en-US/toolkit/global/textActions.ftl 2>/dev/null | grep -A1 '^text-action-paste-shortcut'
text-action-paste-shortcut =
    .key = V
$ unzip -p /snap/firefox/current/usr/lib/firefox/browser/omni.ja chrome/browser/content/browser/browser.xhtml 2>/dev/null | grep -A2 'key id="key_paste"'
<key id="key_paste"
     data-l10n-id="text-action-paste-shortcut"
     modifiers="accel"
```

| Target | Ctrl+V | Ctrl+Shift+V | Shift+Insert |
|---|---|---|---|
| GNOME Terminal | Can reach the foreground program | Configured paste | Check primary manually |
| Ghostty | Unverified | Check local binding | Check local selection binding |
| Firefox | Paste accelerator | Check plain-text paste | Unverified |
| VS Code editor | Expected paste | Context dependent | Unverified |
| VS Code integrated terminal | Can reach the shell | Documented clipboard | Documented selection |

These are configuration and documentation findings.
[Ghostty](https://ghostty.org/docs/config/keybind/reference) distinguishes clipboard and selection actions.
[VS Code](https://code.visualstudio.com/docs/terminal/basics) documents the two terminal bindings on Linux.
Neither `ghostty` nor `code` was on PATH.
For Shift+Insert, the regular clipboard and primary selection are separate offers.
A human test should use distinct harmless markers in each selection to identify the source and record which app and widget had focus.
Setting both to identical bytes masks the difference.

The registry lists no foreign-toplevel management protocol.
Use an explicit paste setting by default.
If a trusted focus source is available, app IDs such as `org.gnome.Terminal` and `com.mitchellh.ghostty` suggest Ctrl+Shift+V.
An editor app ID cannot distinguish its integrated terminal.
Shell environment variables and process lists cannot establish keyboard focus.

### RemoteDesktop and restoration

```console
$ busctl --user introspect "$desktop" "$portal_path" org.freedesktop.portal.RemoteDesktop
.ConnectToEIS           method   oa{sv}   h
.CreateSession          method   a{sv}    o
.NotifyKeyboardKeycode  method   oa{sv}iu -
.NotifyKeyboardKeysym   method   oa{sv}iu -
.SelectDevices          method   oa{sv}   o
.Start                  method   osa{sv}  o
.AvailableDeviceTypes   property u        7
.version                property u        2
$ busctl --user introspect "$desktop" "$portal_path" org.freedesktop.portal.Clipboard
.version               property u          1
.SelectionOwnerChanged signal   oa{sv}     -
.SelectionTransfer     signal   osu        -
$ zcat /usr/share/man/man1/wl-clipboard.1.gz | grep -A2 '^Unless the Wayland compositor'
Unless the Wayland compositor implements the wlroots data-control protocol,
wl-clipboard has to resort to using a hack to access the clipboard: it will
briefly pop up a tiny transparent surface (window). On some desktop
```

Mask 7 includes keyboard bit 1.
[RemoteDesktop v2](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.RemoteDesktop.html) can request it via `CreateSession`, `SelectDevices` and `Start`.
Check the granted devices before using keyboard events or EIS.
Expect a dialog for a fresh session with default persistence 0.
A live grant covers the session.
A permitted persistent grant may return a single-use restore token, and a failed restore can prompt again.
The probe did not start a session or count dialogs.

The Clipboard portal's selection signals belong to an authorized remote-desktop session.
Plain `wl-copy` does not supply equivalent ownership and generation evidence.
Neither wlroots nor ext data-control appeared in the registry.
The helper can stall waiting for focus, and successful helper exit does not establish target consumption.
No fixed wait guarantees a paste.
Skip restore on this backend.
For a backend with transfer evidence, measure completion across apps and payload sizes before choosing a delay.
Restore a non-sensitive snapshot only if both the owner token and generation still match, including on pre-dispatch cancellation.
A new copy with identical bytes must win.

## L5 - Tray and notifications

```console
$ gnome-extensions info ubuntu-appindicators@ubuntu.com | grep -E 'Enabled:|State:'
Enabled: Yes
State: ACTIVE
$ busctl --user introspect org.kde.StatusNotifierWatcher /StatusNotifierWatcher org.kde.StatusNotifierWatcher
.RegisterStatusNotifierItem       method   s -
.IsStatusNotifierHostRegistered   property b true
.ProtocolVersion                  property i 0
$ busctl --user introspect org.freedesktop.Notifications /org/freedesktop/Notifications org.freedesktop.Notifications
.Notify            method susssasa{sv}i u
.CloseNotification method u             -
$ busctl --user call org.freedesktop.Notifications /org/freedesktop/Notifications org.freedesktop.Notifications GetServerInformation
ssss "gnome-shell" "GNOME" "50.1" "1.2"
$ busctl --user call org.freedesktop.Notifications /org/freedesktop/Notifications org.freedesktop.Notifications GetCapabilities
as 6 "actions" "body" "body-markup" "icon-static" "persistence" "sound"
```

Register a StatusNotifierItem with a distinct listening icon and re-register on watcher restart.
Watch host availability as well as bus ownership.
Provide a notification fallback if the host disappears.
Neither icon rendering nor notification visibility was exercised.
