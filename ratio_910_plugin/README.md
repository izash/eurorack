# Ratio 910

A pitch shifter and delay modelled on the circuit of the Eventide H910 (1970s). Not affiliated
with or endorsed by Eventide; Harmonizer is their trademark.

**Status:** the DSP core and its tests work. There is no plugin wrapper yet.

- `dsp/hardware.h`: every hardware constant, marked as manual, schematic or estimate
- `dsp/engine.h`: the signal path; C++17, header-only, no dependencies
- `tests/engine_test.cpp`: behaviour checked against the manual's specification

    g++ -std=c++17 -O2 tests/engine_test.cpp -o engine_test && ./engine_test

## What is modelled

- 10-bit conversion at 33.488 kHz between 2:1 / 1:2 companders, with a variable read clock and
  sample-and-hold output, so aliasing and clock images follow the hardware
- Splicing as drawn: a 1024-word pointer, a delayed replica of the output, and a triangular
  crossfade started by each pointer wrap
- Anti-feedback as a self-oscillating servo steered by the pointer counter, not an LFO
- Input and output filters from the component values

## Known uncertainties

- The manual's prose gives the replica a 1K delay. The address gating implies 512 words in pitch
  mode, and only 512 hides both pointer jumps, so 512 is used.
- One input filter capacitor is illegible; that section is calibrated the way the manual trims it.
- Anti-feedback depth and rate, compander timing and clock drift are estimates.
- The compander modules' pre- and de-emphasis is not modelled.

Source: *Model H910 Harmonizer Instruction Manual*, including the technical section,
<https://archive.org/details/sm_Eventide_H910_user_and_service>.
