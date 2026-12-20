# Changelog

All notable changes to EAR TRAINING, newest first.

Versions are MAJOR.MINOR.PATCH: a fix bumps PATCH (1.0.1), new features bump
MINOR (1.1.0), and big changes bump MAJOR (2.0.0). The version lives in
`app/version.h` (`EAR_TRAINING_VERSION`), and the FM-1 shows it on the GLO
screen and the startup screen. Every version gets an entry here.

## V1.0.0 (2026-12-20)

First release.

- Sound-matching trainer for the M-VAVE FM-1: hear a target, rebuild it with
  the knobs, hold SAVE to check. 16 lessons and 71 sounds, three difficulty
  levels, up to three hints per sound, stars, progress saved in flash, and
  Free play with every control open.
- Synth: two oscillators (sine, triangle, saw, square with pulse width, hard
  sync), sub and noise, two filters with per-source routing in parallel or
  series, two envelopes, two LFOs, an 8-slot mod matrix, unison up to 7
  voices, glide, poly/mono/legato, chorus and delay.
- Matching judges what you can hear: pitch as one total (OCT +1 = SEMI +12),
  oscillator swaps and mod slot order don't matter.
- A new sound previews its target once; the next sound loads by itself after
  a match. Startup animation.
- Website with a manual, how-to video, cheat sheet and a browser emulator
  (`?mode=free` opens Free play); `fmhub.json` for the Firmware Hub.
- Linux build (`linux/build.py`) alongside M-VAVE's Windows build.
- Identity on the FM-1 and The Firmware Hub: `FM-1_8710021`, the same for
  every version.

## Development builds (before the first release)

These are the 22 builds made while bringing EAR TRAINING up on the FM-1.
They showed as V01–V22 on the device.

### Build 21

- Fits in flash again: build 20 was 783 bytes over the FM-1's limit.
- Removed the crash-hunt test modes (S1–S6) and the self test's maths
  checks. GLO's KNOB 3 keeps NORMAL / NO NOTES / TEST TONE; KNOB 4 keeps
  the float fault test.
- Filter setup and envelope code are shared instead of copied at every call.
- Rendered test sounds are bit-identical to build 20.

### Build 20

- Startup animation: an oscilloscope trace sweeps through sine, triangle,
  saw and square, then EAR / TRAINING drop in. Any control skips it.

### Build 19

- Renamed from TIMBRE to EAR TRAINING: boot screen, GLO version line,
  build outputs (`ear-training.fwsc`, `ear-training-updater.html`), README.
- Code published at github.com/saeen007/EAR-Training.

### Build 18

- A new sound plays its target phrase once as a preview instead of looping.
  SEL or any key stops the phrase; PLAY still loops it.
- Fixed: stopping the phrase could cut off a key you had just pressed on
  the same note.

### Build 17

- Fixed: distorted, breaking-up audio for the first few seconds of play.
  Debug checkpoints from build 9 were writing to flash after every audio block.

### Build 16

- Pitch is judged as one total (octave, semitone and fine tune), so OCT +1
  and SEMI +12 both match an octave up.
- Hints name OCTAVE, SEMI or FINE by the size of the gap.

### Build 15

- After a match, the next unmatched sound loads by itself after 2.5 s
  (4 s at the end of a lesson). PLAY goes straight away; SEL stays to compare.

### Build 14

- **First version that plays on the FM-1.** The FM-1 resets on a float
  division by zero, and the compiler had computed `1 / (voices - 1)` before
  checking that unison was on. TIMBRE now never divides by a variable
  (`tb_recip` multiplies instead), and the build stops if a division creeps in.

### Builds 9–13: finding the crash

- build 13: split the failing line apart (found the division by zero).
- build 12: built the unison loop up one piece at a time.
- build 11: float self test on GLO, KNOB 4.
- build 10: guarded the unison divisor; desktop tests now trap on division by zero.
- build 9: flash checkpoints show the last step reached after a reset.

### Builds 5–8: hardware bring-up

- build 8: no float `==` / `!=`; the build lists the compiler runtime helpers used.
- build 7: split the S4 test stage into five.
- build 6: removed implicit bool-to-float conversions.
- build 5: int/float conversion without conversion instructions; audio test
  modes on GLO, KNOB 3; fixed a link failure in build 3–build 4.

### Builds 1–4: first builds

- build 4: stage diagnostics. build 3: 32-byte alignment and compiler settings.
  (Neither linked; see build 5.)
- build 2: synth moved out of the audio interrupt into the control task, with a
  render-ahead buffer; the stock engine runs in the interrupt as before, so
  updates keep working.
- build 1: first version: 2-oscillator synth, 16 lessons and 71 sounds, matcher,
  hints, progress in flash, Linux build.
