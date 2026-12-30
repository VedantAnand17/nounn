Hold a key, speak, and release it to type at your cursor.
Nounn recognizes speech on your own computer and needs no account.

### Choose a download

| System | File |
| --- | --- |
| Ubuntu 26.04, x86-64 | `nounn_@VERSION@_amd64.deb` |
| Fedora 44, x86-64 | `nounn-@VERSION@-1.fc44.x86_64.rpm` |
| Other Linux with glibc 2.43 or newer, x86-64 | `nounn-@VERSION@-x86_64.AppImage`, after `chmod +x` |
| macOS 15 or later, Apple Silicon | `nounn-@VERSION@-macos-arm64.dmg`, or the `.zip` |
| Windows 10 or 11, x64 | `nounn-@VERSION@-windows-x64.zip` |

### First start on macOS and Windows

These builds are not signed by a registered developer, so the system stops the first start.

- **macOS** - Open Nounn once and close the warning. Then choose Open Anyway in System Settings, Privacy & Security.
- **Windows** - Extract the whole ZIP and start `nounn.exe`. In the SmartScreen warning choose More info, then Run anyway. On Windows 11, Smart App Control may block it too, and it cannot allow a single app.

See the [code signing policy](https://github.com/VedantAnand17/nounn/blob/main/CODE_SIGNING.md) for the plan to sign the Windows programs through SignPath Foundation.

### What has been tested

Linux has been tried live on GNOME Wayland, and its X11 support has automated tests.
CI builds, tests, packages, starts and quits the macOS and Windows apps, but nobody has dictated with them on a real computer yet.
Please [report](https://github.com/VedantAnand17/nounn/issues) what does not work.

### Verify your download

Save `SHA256SUMS.txt` beside your file and run `sha256sum --check --ignore-missing SHA256SUMS.txt` in that folder.
On macOS use `shasum -a 256 --check --ignore-missing SHA256SUMS.txt`.
On Windows compare the output of `Get-FileHash` with the line for your file.
