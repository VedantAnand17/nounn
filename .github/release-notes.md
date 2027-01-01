Hold a key, speak, and release it to type at your cursor.
Nounn recognizes speech on your own computer and needs no account.

### Choose a download

| System | File |
| --- | --- |
| Ubuntu 24.04 or later, x86-64 | `nounn_@VERSION@_amd64.deb` |
| Fedora 44, x86-64 | `nounn-@VERSION@-1.fc44.x86_64.rpm` |
| Other Linux with glibc 2.39 or newer, x86-64 | `nounn-@VERSION@-x86_64.AppImage`, after `chmod +x` |
| macOS 15 or later, Apple Silicon | `nounn-@VERSION@-macos-arm64.dmg`, or the `.zip` |
| Windows 10 or 11, x64 | `nounn-@VERSION@-windows-x64-setup.exe` or the portable `.zip` |

On Linux and Windows, Nounn, Parakeet and Moonshine require an x86-64-v2 processor with SSE4.2.
Whisper also requires AVX2, FMA, BMI2 and F16C on these platforms.

### First start on macOS and Windows

- **macOS** - Drag Nounn to Applications. For an ad hoc build, macOS may ask you to approve it under System Settings, Privacy & Security.
- **Windows** - Run the installer for your account or extract the whole ZIP and start `nounn.exe`. SmartScreen may warn about unsigned builds.

### What has been tested

Linux has been tried live on GNOME Wayland, and its X11 support has automated tests.
CI builds, tests, packages, starts and quits the macOS and Windows apps, but nobody has dictated with them on a real computer yet.
Please [report](https://github.com/VedantAnand17/nounn/issues) what does not work.

### Verify your download

Save `SHA256SUMS.txt` beside your file and run `sha256sum --check --ignore-missing SHA256SUMS.txt` in that folder.
On macOS use `shasum -a 256 --check --ignore-missing SHA256SUMS.txt`.
On Windows compare the output of `Get-FileHash` with the line for your file.
