# Ratio 910

A pitch shifter and delay modelled on the circuit of the Eventide H910 (1970s). Not affiliated
with or endorsed by Eventide; Harmonizer is their trademark.

Builds as VST3, Audio Unit and standalone.

## Building

Needs CMake 3.22 and a C++17 compiler (Xcode on macOS). JUCE is downloaded automatically.

    cmake -S . -B build -DRATIO910_INSTALL=ON
    cmake --build build --config Release

`RATIO910_INSTALL` copies the plugins into your user plugin folders. For keyboard mode in Logic, which
only sends MIDI to MIDI-controlled effects, add `-DRATIO910_AU_MIDI=ON`; the AU then appears under
that heading in instrument slots instead of among the audio effects.

On Linux, install the development packages for ALSA, FreeType, Fontconfig and X11 (including
Xext, Xi, Xrandr, Xinerama and Xcursor) first.

JUCE is licensed under the AGPLv3 or a commercial licence; distributing binaries means meeting
one of them.

## Layout

- `dsp/hardware.h`: every hardware constant, marked as manual, schematic or estimate
- `dsp/engine.h`: the signal path; C++17, header-only, no dependencies
- `plugin/`: the JUCE processor and front panel
- `tests/`: the engine against the manual's specification, and the plugin's MIDI, state and bypass

Run the tests with `ctest --test-dir build -C Release`.

## What is modelled

- 10-bit conversion at 33.488 kHz between 2:1 / 1:2 companders, with a variable read clock and
  sample-and-hold output, so aliasing and clock images follow the hardware
- Splicing as drawn: a 1024-word pointer, a delayed replica of the output, and a triangular
  crossfade started by each pointer wrap
- Anti-feedback as a self-oscillating servo steered by the pointer counter, not an LFO
- Input and output filters from the component values

Added beyond the original: envelope control (from Eventide's own plug-in), mix, key and drift
knobs. The hardware's control voltage input is not included.

## Known uncertainties

- The manual's prose gives the replica a 1K delay. The address gating implies 512 words in pitch
  mode, and only 512 hides both pointer jumps, so 512 is used.
- One input filter capacitor is illegible; that section is calibrated the way the manual trims it.
- Anti-feedback depth and rate, compander timing and clock drift are estimates.
- The compander modules' pre- and de-emphasis is not modelled.

Source: *Model H910 Harmonizer Instruction Manual*, including the technical section,
<https://archive.org/details/sm_Eventide_H910_user_and_service>.
