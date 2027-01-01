# Code signing policy

The [release workflow](.github/workflows/release.yml) supplies signing credentials only for pushes of `v*` tags.
Apple, SignPath and update signing are configured independently.
Check the files from the [release you downloaded](https://github.com/VedantAnand17/nounn/releases) before installing.
Version 0.2.1 predates this workflow and shipped without Windows code signing or Apple notarization.

## Windows

Free code signing provided by [SignPath.io](https://signpath.io/), certificate by [SignPath Foundation](https://signpath.org/).

Signing requires SignPath Foundation approval, the `SIGNPATH_ORGANIZATION_ID` repository variable and the `SIGNPATH_API_TOKEN` secret.
Without the organization ID, the workflow builds unsigned packages.
Local and pull request builds are unsigned.

The [Windows workflow](.github/workflows/build-windows.yml) builds four programs on GitHub-hosted runners.
The Blood manifests for [the resident](app/windows/package.blood) and [the UI](ui/app/package.blood) supply Windows product metadata.
The [manifest policy](tools/boundaries.py) allows these two programs to set the embedded icon and link with `/SUBSYSTEM:WINDOWS`.
The [package audit](packaging/windows/audit.py) requires both programs to use the GUI subsystem and have embedded icons.
The speech workers use the console subsystem.

When signing is enabled, the workflow submits three requests in order.

1. Sign `nounn.exe`, `nounn-ui.exe`, `nounn-asr.exe` and `nounn-whisper.exe` before creating the portable ZIP.
2. Sign the Inno Setup uninstaller engine before embedding it in the per-user installer.
3. Sign the completed `nounn-*-windows-x64-setup.exe` installer.

The [signing action](.github/actions/windows-sign/action.yml) checks the returned filenames, Authenticode status and SignPath Foundation signer for each request.
The installer uses the verified ZIP payload.
The Microsoft runtime DLLs retain their original signatures.
CI installs the package under a temporary profile, checks the installed uninstaller and removes the app.

## macOS

With a Developer ID Application certificate and App Store Connect credentials, the [macOS workflow](.github/workflows/build-macos.yml) signs the helpers and `Nounn.app` with the hardened runtime and a secure timestamp.
The [packager](packaging/macos/bundle.py) submits the app in a temporary ZIP to Apple with `notarytool`.
After acceptance it staples the ticket to the app and validates it before creating the distribution ZIP and APFS disk image with ULFO compression.
It then signs the `.dmg`, submits it separately and staples and validates its ticket.

Local and pull request builds use ad-hoc app signatures without notarization.
The same fallback applies to a tag with no Apple credentials.
[Partial credentials](packaging/macos/credentials.sh) or a rejected notarization fail the build.

## Update feed

The [manifest tool](tools/update_manifest.py) records the HTTPS URL, size and SHA-256 of each release package in `updates.json`.
The workflow sets a release sequence number and a 30-day expiry.
With the `UPDATE_SIGNING_KEY` secret, it signs the exact manifest bytes with Ed25519, writes the Base64 signature to `updates.json.sig` and verifies the result before publication.
Without the key, it produces only an unsigned manifest.

The [update client](app/shell/update.blood) checks the signature against the public key compiled into the app, then the expiry, sequence, size and SHA-256.
It never accepts an unsigned manifest.
It can replace AppImage, macOS and Windows installer copies.
DEB and RPM installations stay under package manager control, and a portable Windows ZIP is replaced by hand.

Three constants in that file are still placeholders, so updates stay off until a maintainer sets them.

| Constant | Value |
| --- | --- |
| `RELEASE_KEY` | The raw Ed25519 public key in hex that matches `UPDATE_SIGNING_KEY` |
| `APPLE_TEAM` | The Apple team ID of the Developer ID certificate, which macOS updates must be signed with |
| `AUTHENTICODE` | `true` once SignPath signs the Windows installer |

## Team roles

| Role | Member |
| --- | --- |
| Committer | [@VedantAnand17](https://github.com/VedantAnand17) |
| Reviewer | [@VedantAnand17](https://github.com/VedantAnand17) |
| Approver | [@VedantAnand17](https://github.com/VedantAnand17) |

The reviewer checks every change from anyone who is not a committer before it is merged.
The approver approves each SignPath signing request by hand.
Every member must use multi-factor authentication for GitHub and SignPath.

## Privacy policy

This program will not transfer any information to other networked systems unless specifically requested by the user or the person installing or operating it.

- Nounn has no telemetry and needs no account.
- Speech recognition runs on your computer.
  Audio never leaves it.
- **Text polish** is off by default.
  If you turn it on, Nounn sends the raw transcript text to the endpoint you configure, and that provider's privacy policy applies.
- **Model downloads** start when you ask for a model.
  They come from GitHub or Hugging Face, which see your IP address under the [GitHub](https://docs.github.com/en/site-policy/privacy-policies/github-general-privacy-statement) and [Hugging Face](https://huggingface.co/privacy) privacy policies.
- **Update checks** run only when you press the button.
  They fetch the release feed from GitHub, and an update that you install comes from there too.

## Check a download

Compare your download with its line in `SHA256SUMS.txt` from the same release.

### Windows

Run these commands in the download folder, then repeat the signature check inside the extracted ZIP or installation folder.

```powershell
Get-ChildItem .\nounn-*-windows-x64* -File | Get-FileHash -Algorithm SHA256
Get-ChildItem -File -Recurse -Include nounn*.exe,unins*.exe | Get-AuthenticodeSignature |
  Format-List Path, Status, @{ Name = 'Signer'; Expression = { $_.SignerCertificate.Subject } }
```

For a signed release, each Nounn executable must show `Valid` and name `SignPath Foundation`.
An unsigned executable shows `NotSigned`.

### macOS

Check the downloaded image and the app copied to Applications.
For a notarized release, both ticket checks must succeed.

```sh
shasum -a 256 nounn-*-macos-arm64.dmg
codesign --verify --strict nounn-*-macos-arm64.dmg
xcrun stapler validate nounn-*-macos-arm64.dmg
codesign --verify --deep --strict /Applications/Nounn.app
xcrun stapler validate /Applications/Nounn.app
```

### Release maintainers

From the repository root, verify the feed and all seven packages together using a trusted Ed25519 public key in PEM format.
The `release` folder must contain both feed files and every package listed in the manifest.

```sh
python3 tools/update_manifest.py release --verify --public-key public.pem
```

Report a signature that looks wrong as described in the [security policy](SECURITY.md).
