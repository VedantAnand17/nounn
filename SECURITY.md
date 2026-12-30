# Security policy

## Report a vulnerability

Please [report it in private through GitHub](https://github.com/VedantAnand17/nounn/security/advisories/new).
Do not open a public issue for it.

Include the Nounn version, your system, the steps to reproduce it and what an attacker gains.

## Supported versions

Fixes go into the [latest release](https://github.com/VedantAnand17/nounn/releases/latest).
Older releases get none.

## Scope

- The Nounn programs on Linux, macOS and Windows.
- Keyboard handling, text delivery, history, and storage of API keys.
- Model downloads and their checks.
- Release integrity: the build workflows, pinned inputs, `SHA256SUMS.txt` and [Windows signatures](CODE_SIGNING.md).

A file that claims to be an official Nounn release but has a wrong checksum or signature is in scope.
Report flaws in a dependency to its own project too, if they are not specific to Nounn.

## What to expect

One person maintains Nounn, so these are targets.

| Step | Target |
| --- | --- |
| First reply | 7 days |
| Assessment | 14 days |
| Fix or plan | 90 days |

You will be credited in the advisory unless you ask not to be.
If a signed release turns out to be compromised, we will take it down and ask SignPath Foundation to revoke its signature.
