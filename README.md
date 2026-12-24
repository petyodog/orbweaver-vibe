# ORBWEAVER for VIBE FM

by **Odd Assembly**

**Massive drone synthesis.** Two sound engines you morph between, a sub foundation under every note, an Oberheim
SEM-style multimode filter, a looper, a vault of space, and a 16-pattern sequencer. On the VIBE your own audio goes
through all of it.

![ORBWEAVER on the VIBE FM display](docs/screens/01-play.png)

**[Watch the demo (2 min 13 s)](docs/demo.mp4)** – the logo screen, the picture answering a turned value, the stage, eight of the large sounds and a live spectrum, the vault's five spaces, the SEM filter, all sixteen patterns with a sound each, four voices, the looper.

A native port of **ORBWEAVER**, a firmware for the M-VAVE FM-1, built with the
[VIBE FM SDK](https://github.com/Vibe-FM-SDK/vibe-fm-sdk). One `.wasm` runs in the VIBE FM Playground, as the VIBE FM
plugin (VST3 / AU / CLAP) and on the VIBE Box.

## What the VIBE adds

The sound engine is the FM-1's, unchanged. Everything you see and touch was rebuilt for the VIBE, and the VIBE's extra
hardware does things the FM-1 cannot:

| VIBE feature | What ORBWEAVER does with it |
|---|---|
| **Stage (plugin, web player)** | A second picture, 800 × 450: a woven orb that breathes with the sound, tilts with the morph and turns with the drift, and lights up while you turn a value; the loop drawn around it as it plays; a moon for each voice with its note; the steps; the sound and the four values. Drag a value to turn it, click the sound to step through them. |
| **More CPU** | Up to **four drone voices** (F5 on PLAY): chords that drone, each voice with its own engines, filter and envelope, through one looper and vault. Each sends its own MIDI note. |
| **480 × 320 display, touch** | Seven pages of live graphics: the waveform's history, the signal path as it is wired, a spectrum, the filter's real response curve moving with its envelope, the envelope with its level now, the morph's path, the loop's outline, the vault's shape, the step grid. Tap the tabs, the preset list and the steps; drag the four value columns. Turn any value and it brightens while the other three step back, the picture moves with the sound, and a faint trace keeps the shape from before the turn. Set in Jost and IBM Plex Mono. |
| **Audio inputs** | IN 1 / IN 2 (mono or stereo, line, mic or Hi-Z) join the voice before the filter: your guitar or voice goes through the SEM filter, the looper and the vault. THRU lets part of it pass the filter by. FOLLOW turns the input's loudness into morph. |
| **MIDI out** | Every note played or sequenced goes out on channel 1, sample-exact, one per voice. MIDI clock out with start and stop. |
| **CV / gate** | CV OUT follows the last note struck (1 V/oct, C2 = 0 V), GATE OUT the gate, with a short dip on each new strike. CV IN pushes the morph. While the sequencer runs, CLK IN steps it one step a pulse. |
| **DAW song position, MIDI clock, Ableton Link** | The sequencer locks to the host's beat and follows its start and stop. |
| **DAW parameters** | 65 automatable parameters in an Editor with groups. Presets, patterns and settings are saved with the DAW project. |
| **Pads** | On the SEQ page the 16 pads are the steps (lit as they play); elsewhere they play notes in the VIBE's key and scale. |
| **Pedal** | A switch pedal holds the drone; an expression pedal is the morph. |
| **Extra memory** | The looper records 16-bit at the full 44.1 kHz for up to **60 s** (120 s at half speed). On the FM-1 it was 4-bit and 6.4 s. |

## Playing it

The house layout: **K1–K6** open the pages **SOUND · FILTER · MOVE · LOOP · VAULT · SEQ**, **RETURN** goes back to
**PLAY**, encoders **1–4** are the four values above **F1–F6**, **A** picks the page's tab, **B** the sound, **DATA** the
pattern. **HOME** shows what every control does on the page you are on.

| Page | Encoders 1–4 | F1–F6 |
|---|---|---|
| PLAY › PLAY | DENS, HARM, DRIFT, SPACE | hold, layer, prev, next, 1–4 voices, save |
| PLAY › PERFORM | MORPH, MOTION, TONE, DRIVE | (as PLAY) |
| PLAY › INPUT + I/O | INPUT, THRU, FOLLOW, CV IN | line/mic/hi-z, mono/stereo, MIDI out, CV out, clock out, input on |
| PLAY › PRESETS | (as PLAY) | prev, next, −8, +8, clear, save |
| SOUND › ENGINE A / B | the engine's three knobs, WEIGHT | engine, tuning, wave set, layer |
| SOUND › TONE A / B | MOTION, TONE, DRIVE, WEIGHT | (as ENGINE) |
| FILTER › FILTER | CUTOFF, RESO, MODE, ENV | band-pass, LP, notch/BP, HP, env off, open |
| FILTER › CONTOUR | ATTACK, DECAY, SUSTAIN, TRACK | (as FILTER) |
| MOVE | MORPH, DRIFT, SWELL, BLEND | multiply, clash, morph A, morph B, no drift, centre |
| LOOP | LEVEL, KEEP, LOWS, SPEED | record/close/layer/keep, stop, clear, half/full, keep all, lows off |
| VAULT › VAULT / SHIFT + DAMP | MIX, TIME, FEED, FORM / SHIFT, DAMP, MIX, FEED | voicings OFF NEAR CAVERN SPIRAL ABYSS, no shift |
| SEQ › STEP / PATTERN | NOTE, VEL, TYPE, MORPH / BPM, SWING, GATE, CHANCE | length −/+, step size, keys mode, record, save |

Save and clear ask for a second press. **PLAY / STOP / REC** run the sequencer. Everything works without pads or keys
(the VIBE Box): notes come in over MIDI.

### The sound

- **Engines:** FOLD PAIR (two sines, one modulating the other, folded), CLUSTER (four wavetable oscillators in a ring),
  RING (eight sines pulling on each other), COMBS (six tuned resonators, struck and bowed).
- **Morph** between engine A and B, with DRIFT, SWELL and BLEND (MULTIPLY or CLASH) when both sound.
- **Sub foundation:** the note, an octave and two octaves below, under everything, never filtered.
- **Filter:** 12 dB state-variable after the Oberheim SEM. MODE sweeps low-pass → notch → high-pass; the band-pass
  switch makes it low-pass → band-pass → high-pass. Smooth resonance that tames itself, an ADSR contour and key tracking.
- **Vault:** stereo delay, diffusion and a frequency shifter in the feedback, crossing channels on every pass.
- **40 factory sounds** and 16 user slots, and **16 factory patterns**, all named by the Chairman.
  The sounds run from F01 APPROVED, LOUDLY to F40 AS MINUTED: drones first, then the melodic ones, then sixteen more
  for the cases the first twenty-four left open. The patterns go from P1 STANDING ORDER, a held pedal with the
  morph moving under it, to P16 CLOSING REMARKS. In between: slides (MOTION CARRIED), a seven-step loop against the
  bar (SEVEN, NOT EIGHT), triplets (IN TRIPLICATE), chance steps (AT DISCRETION), swing (LATE ARRIVAL), a morph
  sweep across sixteen tied steps (AMENDMENT) and a 32-step phrase (ANNUAL GENERAL).

## Build

```sh
git clone https://github.com/Vibe-FM-SDK/vibe-fm-sdk
cd vibe-fm-sdk
sh tools/build.sh /path/to/orbweaver-vibe/orbweaver      # needs Zig 0.13.0 -> build/orbweaver.wasm, build/orbweaver.zip
node tools/vibe-check.mjs build/orbweaver.wasm           # PASSED
```

`params.h` is generated by `orbweaver/genparams.py`, `waves.h` by `tools/wavegen.py`.

### How the port works

The engine runs in 32-sample chunks at its own 44.1 kHz and a 16-tap windowed-sinc resampler meets the host's rate
(44.1, 48, 96 kHz…), so it sounds the same everywhere; at 44.1 kHz nothing is resampled. Pitch and level were checked
against the FM-1 build at 44.1, 48 and 96 kHz: the pitch is identical, the level within 0.1 dB. The voices share the
looper and vault: the engine's render is split into a per-voice part and a shared part, and with one voice the output is
bit-identical to the unsplit engine. The audio runs in its own
flow; the controls reach it as single values or through a one-writer queue.

## Credits and licence

- **ORBWEAVER** for the M-VAVE FM-1 by Odd Assembly: the original firmware this ports. Its application was built on
  **fm1-base** by Charles Vestal (MPL-2.0).
- **VIBE FM SDK** by Sven Trogus (Apache-2.0) – not included here; get it from its repository.
- **Jost** by Owen Earl (indestructible type*) and **IBM Plex Mono** by IBM, both SIL Open Font License 1.1, for the wordmark and all screen text: `LICENSES/OFL-1.1.txt`. Baked to bitmaps by `tools/bake_fonts.py`.

ORBWEAVER for VIBE FM, © 2026 Odd Assembly, is released under the **Mozilla Public License 2.0** (`LICENSE`).
Built with the VIBE FM SDK. "VIBE FM" is a trademark of its owner.
