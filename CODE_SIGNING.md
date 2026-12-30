# Code signing policy

Free code signing provided by [SignPath.io](https://signpath.io/), certificate by [SignPath Foundation](https://signpath.org/).

**Status: not active yet.**
Signing starts with the first release after SignPath Foundation approves Nounn.
Every release before that, including 0.2.0, is unsigned.

## What is signed

| File in the Windows x64 ZIP | Signature |
| --- | --- |
| `nounn.exe`, `nounn-ui.exe`, `nounn-asr.exe`, `nounn-whisper.exe`, `nounn-qwen-asr.exe` | SignPath Foundation |
| `msvcp140.dll`, `msvcp140_1.dll`, `vcruntime140.dll`, `vcruntime140_1.dll` | Microsoft's own, unchanged |

This covers official `v*` releases on [GitHub Releases](https://github.com/VedantAnand17/nounn/releases).
Local builds, contributor builds and CI runs without a release tag are unsigned.

## How a release is built

- [`release.yml`](.github/workflows/release.yml) runs for a `v*` tag and calls [`build-windows.yml`](.github/workflows/build-windows.yml).
- Every job runs on a GitHub-hosted runner. The Windows programs are built, signed and packaged on `windows-latest`.
- Native inputs are pinned by SHA-256 in [`tools/native-pins.json`](tools/native-pins.json) and [`native/whisper/pins.json`](native/whisper/pins.json).
- SignPath receives the five programs straight from that workflow run.
- The workflow packages them only if each one comes back with a valid SignPath Foundation signature.

## Team roles

| Role | Member |
| --- | --- |
| Committer | [@VedantAnand17](https://github.com/VedantAnand17) |
| Reviewer | [@VedantAnand17](https://github.com/VedantAnand17) |
| Approver | [@VedantAnand17](https://github.com/VedantAnand17) |

The reviewer checks every change from anyone who is not a committer before it is merged.
The approver approves each signing request by hand.
Every member must use multi-factor authentication for GitHub and SignPath.

## Privacy policy

This program will not transfer any information to other networked systems unless specifically requested by the user or the person installing or operating it.

- Nounn has no telemetry and needs no account.
- Speech recognition runs on your computer. Audio never leaves it.
- **Text polish** is off by default. If you turn it on, Nounn sends the raw transcript text to the endpoint you configure, and that provider's privacy policy applies.
- **Model downloads** start when you ask for a model. They come from GitHub or Hugging Face, which see your IP address under the [GitHub](https://docs.github.com/en/site-policy/privacy-policies/github-general-privacy-statement) and [Hugging Face](https://huggingface.co/privacy) privacy policies.

## Check a download

Compare the ZIP with its line in `SHA256SUMS.txt` from the same release.

```powershell
Get-FileHash .\nounn-*-windows-x64.zip -Algorithm SHA256
```

For a signed release, extract the ZIP and check the programs.

```powershell
Get-ChildItem .\nounn*.exe | Get-AuthenticodeSignature |
  Format-List Path, Status, @{ Name = 'Signer'; Expression = { $_.SignerCertificate.Subject } }
```

Each `Status` must be `Valid`, and each `Signer` must name `SignPath Foundation`.
An unsigned release shows `NotSigned`.

Report a signature that looks wrong as described in the [security policy](SECURITY.md).
