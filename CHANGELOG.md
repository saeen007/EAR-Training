# Changelog

All notable changes to EAR TRAINING (code name TIMBRE), newest first.
The version lives in `app/version.h`; the FM-1 shows it on the GLO screen.
Every version gets an entry here when it is made.

## V22 (2026-12-20)

- Website on GitHub Pages (`docs/`): overview, full manual, how-to video and
  the browser emulator, rebuilt from this version's code.
- This changelog.
- `fmhub.json` for the Firmware Hub: verification code, description, links
  to the emulator, Free play editor, cheat sheet and video, card image and colour.
- The emulator opens straight into Free play with `?mode=free` (the
  `editor` link in `fmhub.json`).
- One-page cheat sheet (`docs/cheatsheet.pdf`, from `tools/cheatsheet.html`)
  and a 1200×630 card image (`docs/card.png`, from `tools/make_card.py`).
- `tools/build_site.py` rebuilds the emulator and stamps the version from
  `app/version.h` into the site, so they stay in step.
- Firmware: unchanged from V21 apart from the version number.

## V21 (2026-12-20)

- Fits in flash again: V20 was 783 bytes over the FM-1's limit.
- Removed the crash-hunt test modes (S1–S6) and the self test's maths
  checks. GLO's KNOB 3 keeps NORMAL / NO NOTES / TEST TONE; KNOB 4 keeps
  the float fault test.
- Filter setup and envelope code are shared instead of copied at every call.
- Rendered test sounds are bit-identical to V20.

## V20 (2026-12-20)

- Startup animation: an oscilloscope trace sweeps through sine, triangle,
  saw and square, then EAR / TRAINING drop in. Any control skips it.

## V19 (2026-12-20)

- Renamed from TIMBRE to EAR TRAINING: boot screen, GLO version line,
  build outputs (`ear-training.fwsc`, `ear-training-updater.html`), README.
- Code published at github.com/saeen007/EAR-Training.

## V18 (2026-12-20)

- A new sound plays its target phrase once as a preview instead of looping.
  SEL or any key stops the phrase; PLAY still loops it.
- Fixed: stopping the phrase could cut off a key you had just pressed on
  the same note.

## V17 (2026-12-20)

- Fixed: distorted, breaking-up audio for the first few seconds of play.
  Debug checkpoints from V09 were writing to flash after every audio block.

## V16 (2026-12-20)

- Pitch is judged as one total (octave, semitone and fine tune), so OCT +1
  and SEMI +12 both match an octave up.
- Hints name OCTAVE, SEMI or FINE by the size of the gap.

## V15 (2026-12-20)

- After a match, the next unmatched sound loads by itself after 2.5 s
  (4 s at the end of a lesson). PLAY goes straight away; SEL stays to compare.

## V14 (2026-12-20)

- **First version that plays on the FM-1.** The FM-1 resets on a float
  division by zero, and the compiler had computed `1 / (voices - 1)` before
  checking that unison was on. TIMBRE now never divides by a variable
  (`tb_recip` multiplies instead), and the build stops if a division creeps in.

## V09 – V13 (2026-12-20): finding the crash

- V13: split the failing line apart (found the division by zero).
- V12: built the unison loop up one piece at a time.
- V11: float self test on GLO, KNOB 4.
- V10: guarded the unison divisor; desktop tests now trap on division by zero.
- V09: flash checkpoints show the last step reached after a reset.

## V05 – V08 (2026-12-20): hardware bring-up

- V08: no float `==` / `!=`; the build lists the compiler runtime helpers used.
- V07: split the S4 test stage into five.
- V06: removed implicit bool-to-float conversions.
- V05: int/float conversion without conversion instructions; audio test
  modes on GLO, KNOB 3; fixed a link failure in V03–V04.

## V01 – V04 (2026-12-20): first builds

- V04: stage diagnostics. V03: 32-byte alignment and compiler settings.
  (Neither linked; see V05.)
- V02: synth moved out of the audio interrupt into the control task, with a
  render-ahead buffer; the stock engine runs in the interrupt as before, so
  updates keep working.
- V01: first version: 2-oscillator synth, 16 lessons and 71 sounds, matcher,
  hints, progress in flash, Linux build.
