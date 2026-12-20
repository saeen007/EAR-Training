# EAR TRAINING: learn synthesis by ear on the M-VAVE FM-1

**Website, manual, video and in-browser emulator: https://saeen007.github.io/EAR-Training/**
· [Download](https://github.com/saeen007/EAR-Training/releases/latest) · [Changelog](CHANGELOG.md)

(Code name TIMBRE: the source lives in `app/timbre/` and uses the `tb_` prefix.)

EAR TRAINING is custom firmware for the FM-1. It plays you a target sound, and you
turn the FM-1's knobs until your sound matches it. Hold **SAVE** to check. A
match earns up to three stars and moves you on. Sixteen lessons (71 sounds)
build up from one waveform to full classic patches. Each lesson unlocks a few
more controls.

It is built on M-VAVE's official **FM1 Open** source + SDK (V14), [m-vave/fm1_open](https://github.com/m-vave/fm1_open). Only the
screen, the synth engine and three small hooks are changed. The SDK's
update, USB, Bluetooth and MIDI layers are untouched, so you can always flash
back to stock.

> Status: runs on FM-1 hardware (built with JieLi's Linux toolchain) since V14.
> Still to tune on the device: CPU load, encoder feel and matching tolerances.
> See "Hardware notes" below.

**Projects, voices and samples:** EAR TRAINING does not read or play the
FM-1's projects, voices or samples, its own or other firmwares'. It doesn't
erase them either, except that its progress uses two 4 KB sectors at the top
of the stock sample area, so back up your samples before installing.
Its identity on the FM-1 is `FM-1_8710021`, the same for every version.

## How audio runs (V02)

The audio interrupt does exactly what the stock firmware does: it calls the
stock engine's `fm1_engine_render` every block. That engine plays nothing,
but the SDK's audio gate and update path depend on it, and V01 broke both by
skipping it. EAR TRAINING then replaces that block with one it rendered ahead of
time in the control task (`tb_audio_pump`, 6 blocks = 17 ms ahead), so none
of EAR TRAINING's DSP runs in interrupt context or on the small interrupt stack.
Settings (GLO) shows `IRQ` load, `OVR` (interrupt overruns) and `UNDER`
(blocks where the control task fell behind and silence was played).

## Compiler settings that matter (V03)

M-VAVE's link step turns on the PI32 vector unit for every file built with
link-time optimisation (`-pi32v2-enable-simd`). Vector loads fault on data that
isn't 32-byte aligned, and a fault reboots the FM-1. V01 and V02 crashed on
the first note for this reason. `linux/build.py` compiles everything under
`app/timbre/` with `-fno-lto -fno-vectorize -fno-slp-vectorize`, and the
engine aligns its arrays to 32 bytes. `sdk/Build.ps1` (Windows) is locked by
the SDK manifest and can't be changed, so build on Linux.

## Single-precision runtime helpers (V08)

The Linux JieLi compiler turns some single-precision float operations into
calls to runtime helpers (`__floatsisf`, `__fixsfsi`, `__nesf2` and so on). M-VAVE's
engine, built with the Windows compiler, never calls these, and on the FM-1
they crash. V05–V07's test modes traced the reboots to them: int↔float
conversions and float `==`/`!=`. EAR TRAINING avoids them all: `tb_i2f`,
`tb_f2i_round`, `tb_nonzero` and `tb_isnan` work on the float's bits.
`linux/build.py` lists the helpers EAR TRAINING's objects call, and stops if a
single-precision one appears or if conversions or float equality show up in
the compiler's IR.

## Division by zero resets the FM-1 (V10, fixed in V14)

The FM-1 resets on a float division by zero. V09–V13's flash checkpoints and
self tests traced the reboot to `1 / (u > 1 ? u - 1 : 1)` in the unison code:
the compiler turned it into `u > 1 ? 1 / (u - 1) : 1` and computed both sides,
dividing by zero when unison is off. Guarding the divisor in the source can't
stop that, so EAR TRAINING never divides by a variable: `tb_recip()` in `tbmath.h`
computes 1/x with multiplications only, and `linux/build.py` stops if a
division by a variable appears in EAR TRAINING's compiled code. The checkpoints are
now only in the GLO self test (KNOB 4): V09-V16 also wrote them during play,
and those flash writes broke up the audio for the first few seconds (fixed in V17).

## If an update ever stalls

A blank screen with "waiting for device" means the FM-1 is in its update
loader. Leave it on, reload the updater page and connect again, or use a
command-line installer. If the screen stays black after a power cycle, the
chip's ROM boot mode (`WL82 UBOOT1.00` on USB) and the community
[MvaveFM1Unbricker](https://github.com/Quixotic7/MvaveFM1Unbricker) restore
M-VAVE's V15 from `sdk/firmware/FM-1_015.fwsc`.

## The synth

| Section | What it has |
|---|---|
| Oscillators | 2 oscillators: sine, triangle, saw, square with pulse width. Octave, semitone, fine, level, hard sync (osc 2) |
| Sub and noise | Sub oscillator 1 or 2 octaves below osc 1 (square or sine); noise with colour |
| Routing | Each oscillator, the sub and noise go to filter 1, filter 2 or both. Filters run in parallel (with balance) or in series |
| Filters | 2 filters: LP12, LP24, band-pass, high-pass. Cutoff, resonance, drive, envelope amount, key tracking |
| Envelopes | Amp ADSR (with velocity) and a second free ADSR (env 2) |
| LFOs | 2 LFOs: sine, triangle, saw, square, sample & hold. Rate, retrigger, fade-in |
| Mod matrix | 8 slots. Sources: LFO 1/2, env 2, amp env, velocity, key, mod wheel, random. Destinations: pitch (all or per osc), pulse widths, levels, cutoffs, resonances, LFO rates, amp, pan, unison detune |
| Unison | Up to 7 voices with detune, blend and stereo spread |
| Voice | Poly, mono or legato; glide |
| Effects | Chorus (mix, rate, depth) and delay (mix, time up to 370 ms, feedback) |

Polyphony is up to 8 notes. Heavy patches (lots of unison, two LP24 filters,
stereo) get fewer voices, so the audio interrupt stays within budget
(`TB_COST_BUDGET_DEFAULT` in `app/timbre/synth.h`). If the FM-1 ever reports
an audio overrun, EAR TRAINING lowers the budget by itself and shows "CPU GUARD".

## Controls

At power-on a 3-second animation plays: an oscilloscope trace sweeps through
the four waveforms, then the title drops in. Any button, key or knob skips it.

| FM-1 control | In EAR TRAINING |
|---|---|
| MASTER | Volume |
| ALGORITHM | Lesson (opens the lesson map) |
| PRESETS | Challenge: previous or next sound |
| SELECT | Steps through the pages you can edit |
| KNOB 1–4 | The four settings shown in the bottom bar. Locked ones show a padlock |
| EDIT | Oscillator pages; press again for filter pages |
| ENV / LFO / FX | Envelope, LFO and mod matrix, effects pages |
| SEL | Switch between the **target** and **your** sound |
| SAVE (hold) | Check your match |
| REC | Hint: what to listen for, then which control, then which way |
| PLAY/STOP | Loop the test phrase (a new sound plays it once as a preview; SEL or any key stops it). On the map: start. After a match the next unmatched sound loads by itself after 2.5 s (4 s when a lesson finishes); PLAY goes now, SEL stays to compare |
| SEQ | Change the test phrase (held note, short notes, melody, bass line) |
| HOME | Lesson map |
| GLO | Settings: difficulty, unlock all lessons, reset progress (hold REC 3 s) |
| OCT− / OCT+ | Keyboard octave; both together reset |
| Keys | Play whichever sound is selected. The keys light up with the test phrase |

MIDI notes, the mod wheel (CC1) and pitch bend on any channel play the synth.

## How a match is judged

Targets are made with the same engine, so EAR TRAINING compares settings rather than
audio, in units that follow hearing. Cutoff and LFO rate are exponential, about
one semitone per step, and times about 7.5 % per step. Only settings you can hear
are checked: for example, decay is ignored when sustain is full, pulse width
when the wave isn't square, and an oscillator's settings when its level is
zero. Each oscillator's pitch is judged as one total (octave x 1200 + semitone
x 100 + fine, in cents), so OCT +1 and SEMI +12 both match an octave up, and a
miss names the control for the size of the gap. Swapping oscillator 1 and 2
counts as the same sound, and mod slots match in any order. Difficulty changes the tolerance:

| | Easy | Normal | Hard |
|---|---|---|---|
| Levels | ±14 | ±10 | ±6 |
| Cutoff / rates | ±10 | ±7 | ±4 |
| Times | ±12 | ±8 | ±5 |
| Result screen | which control, which way | which control, which way | which control only |

Stars: 3 for 1–2 attempts with no hints, 2 for up to 4 attempts and one hint,
otherwise 1. Progress is saved to flash in two sectors with a CRC.

## Lessons

1 Waveforms · 2 Pitch · 3 Filter cutoff · 4 Resonance · 5 Filter types ·
6 Amp envelope · 7 Filter envelope · 8 Two oscillators · 9 Pulse width ·
10 LFO · 11 Sub and noise · 12 Unison · 13 Two filters · 14 Glide and mono ·
15 Effects · 16 Classic patches. Plus **Free play**: every control, no target.

Lessons and sounds are plain data in `app/timbre/lessons.c`: a title, intro
text, the editable controls, and each sound as a short list of settings. Add or
change sounds there. Run `host/run_tests.sh` afterwards: it checks that every
sound starts unmatched, can be matched, and is audibly different from its
starting point.

## Building on Linux

M-VAVE's build script is Windows-only, so `linux/build.py` does the same
steps: identical compiler and linker flags, the SDK's checks on the linked
image, and the same package format. The packager is a Python port of
`sdk/Package.cs` that gives byte-identical output.

You need: Linux x86-64, Python 3, curl, and JieLi's Linux toolchain.

```sh
git clone https://github.com/saeen007/EAR-Training.git
cd EAR-Training
linux/get_toolchain.sh            # once: JieLi PI32v2 clang into ~/.jieli/toolchain
host/run_tests.sh                 # optional: desktop tests (needs gcc)
linux/build.py --updater          # build
```

Outputs:

- `build/ear-training.fwsc`: the firmware package
- `build/ear-training-updater.html`: M-VAVE's own Web MIDI updater page with
  EAR TRAINING inside. It also offers "back to original V15".

If your toolchain lives elsewhere, use `--toolchain DIR` or set
`JIELI_TOOLCHAIN`. It accepts the folder that has `pi32v2/bin/clang` or
`bin/clang`.

**Installing from Linux:** back up your projects, voices and samples first.
Plug the FM-1 in by USB with a data cable and switch it on. Open
`build/ear-training-updater.html` in Chrome or Chromium, allow MIDI with SysEx when
asked, and install. Keep the cable in until the FM-1 restarts into EAR TRAINING. If
Chrome sees no MIDI ports, close any other app using the FM-1's MIDI port. The
updater page's own "simulator" tab is the stock groovebox one and is left out;
use `sim/index.html` for EAR TRAINING.

## Building (Windows)

This is M-VAVE's build, unchanged:

1. Install **JieLi Windows toolchain 2.5.3**
   ([installer](https://jl-update.oss-cn-shenzhen.aliyuncs.com/2.5.3.exe)) and
   set `FM1_PI32_TOOLCHAIN` to its `pi32` folder, normally `C:\JL\pi32`.
2. For a local test build:
   `./sdk/Build.ps1 -FirmwareOnly -Toolchain 'C:\JL\pi32'`
   → `build/dx7/generated/FM1_OFFICIAL_OPEN.fwsc`
3. For a shareable installer page (Web MIDI, Chrome or Edge), set
   `FM1_SOURCE_URL` to an HTTPS link to this source as a zip (GPL requirement),
   then `build.bat --package` → `build/official-web/FM1-Official-Open-Source.html`.

Installing works like any FM-1 Open build, through M-VAVE's workbench /
updater page or The Firmware Hub's tools. Back up projects, voices and samples
first. Returning to stock V15 uses M-VAVE's updater.

## Hardware notes

- **RAM:** EAR TRAINING adds about 40 KB (32 KB delay, 4 KB chorus, voices).
  If the linker reports `ram0` overflow, or the build stops with "runtime heap
  is ... bytes", halve `DL_LEN` in `app/timbre/synth.c` (delay max halves too).
- **Flash space:** the image is close to the 453,921-byte limit; `build.py`
  prints how much is free and stops if it doesn't fit.
- **CPU:** play an 8-note chord on a heavy patch in Free play and watch the
  GLO screen's `IRQ x% OVR n UNDER n` line. If "CPU GUARD" shows often, lower
  `TB_COST_BUDGET_DEFAULT`.
- **Progress storage:** two 4 KB sectors at offsets `0x7C000` and `0x7D000` in
  the user partition, at the top of the stock sample-bank area (the self test
  uses the sector below). A large stock sample bank there would be overwritten,
  so back it up.
- **Debugging a crash:** `linux/debug-bundle.sh` builds and packs the build
  log, disassembly, ELF and map into `ear-training-debug.tar.gz`. GLO KNOB 4
  runs a float fault test with flash checkpoints, so after a reset the lesson
  map shows which kind of float fault the chip can't take.

## Website and releases

The website lives in `docs/` and is served by GitHub Pages (branch `main`,
folder `/docs`). For a new version:

1. Bump `EAR_TRAINING_VERSION` in `app/version.h` (PATCH for fixes, MINOR for
   features, MAJOR for big changes), set the two SDK fields under it to match
   (1.2.3 → `V123` and `FM-1_8711230`; `build.py` checks them), and add an
   entry at the top of `CHANGELOG.md`.
2. `python3 tools/build_site.py`: rebuilds the emulator into `docs/emulator/`,
   renders `docs/changelog.html` and stamps the version into every page.
3. If the screens or controls changed, `sh tools/video/make_video.sh` re-records
   the how-to video from the real firmware code (needs ffmpeg, Pillow and the
   Inter font).
4. Build the firmware and attach `build/ear-training.fwsc` and
   `build/ear-training-updater.html` to a GitHub release tagged `v1.2.3`.

## License

EAR TRAINING is by Junaid Syed and licensed under the **GNU GPL version 3**
(`LICENSE`). Like M-VAVE's FM1 Open SDK it is built on, the app code also
carries M-VAVE's linking exception for the binary SDK (see `LICENSE.md`, `THIRD_PARTY.md` and
`FM1-OPEN-README.md`). `sdk/lib/libfm1_engine.a` and the stock firmware in
`sdk/firmware/` are M-VAVE's, as published in FM1 Open.

## Files

```
app/screen.c            EAR TRAINING screens and controls (replaces the groovebox screen)
app/timbre/synth.*      engine: voices, filters, envelopes, LFOs, mod matrix, FX, phrases
app/timbre/params.*     the 90 parameters, display formats, knob pages
app/timbre/lessons.*    curriculum data
app/timbre/match.*      match checking, relevance rules, hints
app/timbre/gfx.*        display list + 16-row band renderer for the 240x240 LCD
app/timbre/progress.*   stars and settings in flash
app/timbre/tbmath.h     fast maths without int/float conversion or division (see above)
app/timbre/crumb.*      flash checkpoints for the self test
app/timbre/selftest.*   GLO KNOB 4 float fault test
app/timbre/keep_sdk.c   keeps SDK functions the linker needs
app/board/audio.c       hook: renders EAR TRAINING instead of the stock engine
app/audio_output.c      hook: MASTER level
app/midi_router.c       hook: MIDI in plays EAR TRAINING
app/version.h           version 1.0.0 (SDK fields V100, FM-1_8711000)
linux/                  Linux build: build.py, fm1_package.py (port of Package.cs), get_toolchain.sh, debug-bundle.sh
host/                   desktop tests (engine, curriculum, scripted UI with screenshots)
sim/                    browser simulator: the same code compiled to WebAssembly
docs/                   the website (GitHub Pages): home, manual, changelog, emulator, video
tools/build_site.py     rebuilds the emulator and changelog page, stamps the version
tools/video/            records and renders the how-to video from the firmware code
tools/cheatsheet.html   the one-page cheat sheet (printed to docs/cheatsheet.pdf by build_site.py)
tools/make_card.py      the 1200x630 card image, docs/card.png
fmhub.json              listing for the Firmware Hub
CHANGELOG.md            every version
```

