# Nounn brand

![Nounn](../../branding/readme-hero.svg)

**One idea: Nounn is a key.**
You hold it, you talk, it types.
Everything below follows from that.

## Logo

| | File | Use |
| --- | --- | --- |
| <img src="../../branding/app-icon.svg" width="56" alt=""> | [app-icon.svg](../../branding/app-icon.svg) | Launcher, favicon. `packaging/linux/nounn.svg` is the same file |
| <img src="../../branding/logo-mark-held.svg" width="56" alt=""> | [logo-mark-held.svg](../../branding/logo-mark-held.svg) | Only next to the raised key, to show it being held |
| <img src="../../branding/logo-mark.svg" width="56" alt=""> | [logo-mark.svg](../../branding/logo-mark.svg) | One color. It takes `currentColor` |
| <img src="../../branding/logo-wordmark-light.svg" height="40" alt=""> | [logo-wordmark-light.svg](../../branding/logo-wordmark-light.svg) | On light grounds |
| | [logo-wordmark-dark.svg](../../branding/logo-wordmark-dark.svg) | On dark grounds |

A red key.
Where its name would be printed there is a text caret, because what this key types is up to you.

- The caret sits at the left, where text starts. Centered it becomes the letter I.
- Everything lies on a 64 unit grid where 4 units are one pixel at 16 px.
- Keep 8 of those units clear on every side.
- No tilt, glow, gradient or outline. No microphone, waveform or orb beside it.
- The name is `Nounn`, with lowercase `nounn` for commands, packages, namespaces, and paths.

## Color

`ui/main/theme.blood` holds the values. The site and the pill use the same ones.

| Name | Hex | Job |
| --- | --- | --- |
| Signal | `#d83a12` | The key that is down, and the logo |
| Fault | `#f2b417` | Something needs you. Always with ink text |
| Ink | `#1c1a19` | Text and every primary action |
| Sheet | `#f7f7f5` | Key tops and pages |
| Plate | `#d9d9d5` | The panel the keys sit in |

Red is never an error and never decoration.
If nothing is held down and it is not the logo, it is not red.
One exception: a whole poster or page section may be red.

There is one theme, and it is light.

## Type

[Familjen Grotesk](https://github.com/Familjen-Sthlm/Familjen-Grotesk) in three weights, shipped in `ui/fonts` under the [OFL](../licenses/familjen-grotesk.txt).

| | Weight | Size in the window |
| --- | --- | --- |
| Page title | Bold | 24 |
| Labels, keys, buttons | SemiBold | 13 to 15 |
| Text | Regular | 13 to 15 |

Sentence case everywhere.
No monospace, no uppercase labels.

## Shape

A thing you can press is a key: a flat top on a darker side.
Pressing moves the top down over the side, and nothing else moves.
Rows are split by hairlines.
There are no cards.

## The pill

The pill is the same key, floating.

| Pill | Looks like | Means |
| --- | --- | --- |
| Starting | Grey, already down | The microphone is opening |
| Listening | Red, down, a pen writes loops as big as your voice is loud | It is recording |
| Transcribing | Grey, back up, the pen writes two small words | The model is writing |
| Done | A return arrow draws itself | The text is in your app |
| Could not transcribe | Yellow | Nothing was typed |

The red key glows while you talk and goes dark when you pause.
Nothing else in Nounn glows.

In the tray the same key is grey, red and down, white with dots, or yellow.

## Words

**The key that types what you say.**

- Say what happens: "Close the window and it leaves memory."
- Give the number and the machine it was measured on.
- Say what does not work yet.
- Skip "AI", "seamless", "magic" and exclamation marks.
