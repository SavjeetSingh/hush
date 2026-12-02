# Hush

Removes background noise from your microphone — keyboard clacks, fans, the
room — like NVIDIA Broadcast's noise removal, on any GPU or none.

Hush adds a **Hush Microphone** to PipeWire: your real mic, cleaned by
[RNNoise](https://github.com/werman/noise-suppression-for-voice). Pick it in
Discord, OBS, Zoom, or your browser, or press **D** to make it the default.
Nothing changes for any app until you do, and turning Hush off (or quitting)
hands the default back to whatever it was.

## How it works

Hush runs its own `pipewire -c` filter chain (high-pass → RNNoise), so it
never edits your PipeWire config or Omarchy's Mic FX. The chain is passive:
the microphone only opens while something is listening to the Hush
Microphone. Strength and rumble change live without dropping the mic.

| Control | What it does |
| --- | --- |
| Strength | How sure RNNoise must be that it hears a voice before letting sound through (VAD threshold 0–95%). Higher cuts more noise between words. |
| Cut low rumble | 80 Hz high-pass for fans, traffic, desk bumps. |
| Listen to myself | Plays the cleaned mic back to you. Use headphones. |

## Shortcuts

| Key | Action |
| --- | --- |
| Space | Turn noise removal on or off |
| ← → | Lower or raise strength |
| M | Choose the microphone |
| H | Cut low rumble on or off |
| D | Make Hush the default microphone, or undo |
| L | Listen to yourself |
| R | Look for microphones again |
| ? | Show or hide shortcuts |
| Q | Quit |

## Build

Needs `qt6-base`, `qt6-declarative`, `pipewire`, `libpulse` (for `pactl`),
and `noise-suppression-for-voice`.

```sh
bin/build      # build/hush
bin/test       # unit tests, offscreen
bin/install    # makepkg -fsi, adds Hush to the app launcher
```

`hush config <microphone> [strength]` prints the PipeWire config Hush would
run without starting anything.
