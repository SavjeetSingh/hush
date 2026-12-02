# Hush

Removes background noise from your microphone — keyboard clacks, fans, the
room — like NVIDIA Broadcast's noise removal, on any GPU or none.

Hush adds a **Hush Microphone** to PipeWire: your real mic, cleaned by one
of two engines:

- **[DeepFilterNet](https://github.com/Rikorose/DeepFilterNet)**, a
  deep-learning model and the closest to NVIDIA Broadcast. Runs on the CPU.
  Install with `omarchy-pkg-add deepfilternet-ladspa`.
- **[RNNoise](https://github.com/werman/noise-suppression-for-voice)**,
  lighter on the CPU with the lowest delay.

Hush uses DeepFilterNet when it's installed. Pick it in
Discord, OBS, Zoom, or your browser, or press **D** to make it the default.
Nothing changes for any app until you do, and turning Hush off (or quitting)
hands the default back to whatever it was.

## How it works

Hush runs its own `pipewire -c` filter chain (high-pass → DeepFilterNet or RNNoise), so it
never edits your PipeWire config or Omarchy's Mic FX. The chain is passive:
the microphone only opens while something is listening to the Hush
Microphone. Strength and rumble change live without dropping the mic.

| Control | What it does |
| --- | --- |
| Engine | DeepFilterNet or RNNoise. Switching restarts the filter for a moment. |
| Strength | DeepFilterNet: how much noise it may remove, 6 dB up to no limit. RNNoise: how sure it must be it hears a voice before letting sound through (0–95%). |
| Mic boost | Up to +24 dB before noise removal, for quiet headset mics. |
| Cut low rumble | 80 Hz high-pass for fans, traffic, desk bumps. |
| Listen to myself | Plays the cleaned mic back to you. Use headphones. |

## Background and login

With **Keep running when closed** on (the default), closing the window leaves
noise removal running; open Hush from the launcher to bring the window back.
**Start at login** adds `~/.config/autostart/hush.desktop`, which starts Hush
in the background with noise removal on. The level meters only run while the
window is open, so in the background the microphone and engine are only busy
while an app is using the Hush Microphone.

Only one copy of Hush runs. From a terminal or a keybinding:

```sh
hush toggle    # turn noise removal on or off (starts Hush if needed)
hush quit      # stop Hush and remove the Hush Microphone
```

## Shortcuts

| Key | Action |
| --- | --- |
| Space | Turn noise removal on or off |
| ← → | Lower or raise strength |
| ↓ ↑ | Lower or raise mic boost |
| M | Choose the microphone |
| E | Switch engine |
| H | Cut low rumble on or off |
| D | Make Hush the default microphone, or undo |
| L | Listen to yourself |
| R | Look for microphones and engines again |
| ? | Show or hide shortcuts |
| Q | Quit Hush completely |

## Build

Needs `qt6-base`, `qt6-declarative`, `pipewire`, `libpulse` (for `pactl`),
`noise-suppression-for-voice`, and optionally `deepfilternet-ladspa`.

```sh
bin/build      # build/hush
bin/test       # unit tests, offscreen
bin/install    # makepkg -fsi, adds Hush to the app launcher
```

`hush config <microphone> [strength] [deepfilter|rnnoise]` prints the PipeWire config Hush would
run without starting anything.
