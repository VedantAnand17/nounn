# Replay inputs

These fixtures use the repository's MIT license.
They include no personal recordings, model files or third-party code.

## Audio

FFmpeg's Flite filter with the CMU SLT voice synthesized "hello world" at 16 kHz.
The other speech clips repeat that PCM with an 800 ms gap, saturate it at six times gain, or repeat each sample three times in both channels at 48 kHz.
The remaining clips contain digital silence and a 100 ms 440 Hz sine wave.
All samples are signed little-endian PCM16.
The keys in [transcripts.json](wav/transcripts.json) are file stems.
The values are the spoken words before ASR, normalized to lowercase without punctuation.

## Synthetic events

The right Alt edges were recorded with xev on Xvfb and converted from X keycode 108 to Linux KEY_RIGHTALT (100).
Times are relative milliseconds and device 1 is synthetic.
The unplug case replaces the release with removal.
The D-Bus JSON Lines preserve the typed signal bodies emitted by gdbus and captured by dbus-monitor on a private bus.
Sender names, serials and wall times are omitted.
