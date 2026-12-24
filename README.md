# foldathroo

An original AU audio effect for Logic Pro (and a VST3): a stereo wavefolder with four fold shapes, an exponential fold
fader, a symmetry bias that can also take in an outside sound, an overdrive before or after the fold, and a Strike that
opens the folder for a moment. It can also be played by MIDI notes. It is inspired by the Instruō athrú. It is not a copy,
contains no Instruō code or artwork, and is not affiliated with Instruō. The module is analogue; its manual and quick-start
sheet were used only to understand what the controls do.

(The repo's name has an extra h; the plugin's does not. That is intended.)

In Logic: **Audio Units > particledots > foldathroo** (Audio FX slot), or **AU MIDI-controlled Effects > particledots >
foldathroo** (instrument slot of a Software Instrument track).

Status: **finished. 0.1.0 (milestone 1 of 1) tested in Logic on both Macs, 2026-12-24: works.**

## The panel

The gold "sections" look of the particledots plugins (the colours, fonts and drawing helpers of Anamnesis 0.3.1's
`Style.h`, copied unchanged under foldathroo's own namespace; only the panel size and the title's text, size and place are its
own). Laid out as the approved draft 1 (2026-12-24): `docs/panel-draft-1-approved.png`; the real panel of 0.1.0, playing:
`docs/panel-0.1.0-playing.png` (every Actions run also draws fresh pictures, the `panel-pictures` download).

- **Input**: Source (Track, Side chain, Note sine, Note triangle) and Gain (±24 dB).
- **Fold · Live**: the signal's way, left to right: the wave going in, Drive, × the fold level, + Bias, the fold curve with
  the sound on it (bright where the sound is now, the lamp at the newest sample, the fold level at the top right with
  everything added), the wave coming out. Gold flow lines show true connections only: with Drive's Place on Output, its box
  sits after the fold. Crossing lines hop. The Strike lamp and its envelope.
- **Output**: Level, Mix, Limit, Quality and the output lights. **Drive**: on / off and Place.
- **Wavefold**: the Fold fader, Shape, Fold mod and its Amount. **Bias**: the knob, what it sets (Offset / Outside, the
  module's bias switch), the Outside sound, Bias mod and its Amount.
- **Strike**: Strike by, Burst, the round Strike button, Decay, Opens, Threshold, Spacing, Velocity.
- **Modulation**: the LFO (Rate, Shape, Sync, and a lamp following it) and the Follower (what it listens to, Sense, Attack,
  Release, and a meter). **Presets**: the menu (the same list as Logic's) and three lines about the one chosen.
- **A control that does nothing at the moment is dimmed**: Place while Drive is off, an Amount while its menu is Off, the Bias
  knob while it sets the level of an outside sound that is Off, Spacing while Burst is 1, Threshold unless hits strike,
  Velocity unless notes strike, the LFO and the Follower while nothing uses them.
- The window is 960 x 672 at 100%. **Zoom** (75 to 200%, proportions locked) is saved with the project.
- **Drawing**: the fixed artwork is drawn once into a stored picture; 30 times a second only the live parts are redrawn.
  Nothing is drawn while the window is closed.

## Installing

Download the `Foldathroo-macOS` package from the Actions run, unzip it and double-click
`Install-Unofficial-Plugin.command` (it asks for your Mac password once and installs the AU). `INSTALL.txt` in the package
has the manual steps too. Universal binary (Apple Silicon and Intel), macOS 11 or newer, ad-hoc signed.

## Two ways to use it in Logic

- **As an effect**: put it in an **Audio FX** slot (mono, stereo, or mono-to-stereo). No MIDI reaches it there: strike it by
  hits, the LFO or the button.
- **Played by MIDI**: make a **Software Instrument** track, click its instrument slot and choose **AU MIDI-controlled
  Effects > particledots > foldathroo**. Notes then strike it. With Source on Note sine or Note triangle it makes its own
  sound. To fold a track instead, choose that track in the **Side Chain** menu (top right of its window) and mute it: while
  the track input has been silent for 2 seconds and the side chain plays, the side chain stands in for the track (not while
  it is the Outside sound).

## What it does

- **Fold**: the module's Wavefold fader, an exponential level control in front of the folder: −40 dB at the bottom to +20 dB
  at the top in a straight line of dB, its last 6% fading to silence. A sound peaking at −9 dBFS reaches the first fold at
  two thirds of the way up and is ten times past it at the top. **Fold mod** (the module's Wavefold CV jack and its
  attenuverter): LFO, Follower or Side chain (at audio rate). Fader, Fold mod and Strike are added together first.
- **Shape**: **Triangle** (COMPLICATOR's fold: hard corners, buzzy), **Round** (folds all the way back with round corners:
  bell-like, the low end dips at some places of the fader), **Body** (folds only part of the way back, so the low end stays;
  the first-load shape), **Soft** (the folds get wider and shallower as you push). Pictures: `docs/fold-shapes.png`.
- **Bias**, with the module's switch. **Knob sets Offset** (switch up): the knob adds a constant offset before the fold, one
  whole fold at its ends (a plain wave then sounds an octave up); an outside sound still joins at full level. **Knob sets
  Outside** (switch down): the knob sets the outside sound's level and can invert it; there is no offset. The **Outside
  sound** (Side chain, or Note sub: a sine an octave under the note) joins after the fader, so with the fader down only it
  comes through. **Bias mod**: LFO, Follower or Strike.
- **Drive**: a soft overdrive, on the Input (before the fader) or the Output (over the folded sound).
- **Strike**: opens the folder at once and lets it close over **Decay** (20 ms to 3 s, the time to fall to a tenth; 245 ms at
  the centre). **Opens** sets how far. **Strike by**: Notes, Track hits, Side chain hits, Notes or hits (in the track), LFO
  (once a cycle, on the beat when synced); the round button always strikes. **Velocity**: softer notes open it less.
  **Burst**: 1 to 8 strikes per trigger, **Spacing** apart in note values of Logic's tempo.
- **Follower**: follows the loudness of the track or the side chain; at Sense 0 dB a sound peaking at −9 dBFS reaches the top.
- **LFO**: 0.01 to 20 Hz, or with Sync 8 bars to 1/32 with Logic's tempo and bar; seven shapes, band-limited.
- **Loudness make-up**: automatic and always on (a measured table, `engine/include/foldathroo/Makeup.h`): once a sound folds
  it comes out about as loud as it went in, whichever Shape or Drive. A folder holds its own level, so very quiet tracks come
  out louder (up to about 10 dB at the first-load setting) and very hot ones a little quieter: Gain and Level set that right.
- **Quality**: 2x, 4x (default) or 8x oversampling (halved at 88.2 / 96 kHz, quartered at 176.4 / 192 kHz); changing it fades
  out and in without a click, and the latency Logic is told is the same at every Quality.

### The numbers (tested on every build)

| What | Limit | Measured |
|---|---|---|
| Loudness, fader 67 to 100%, every shape, five test sounds | within 5 dB of the plain sound | 4.8 dB; 0.57 dB on average |
| Loudness, Drive switched on, either place | under 6 dB | 3.6 dB |
| Loudness, Bias over its whole range | under 5 dB | 2.9 dB |
| First load | as loud as the plain sound on average, never clipping | +0.07 dB; highest peak 0.39 |
| Aliasing, 1 kHz, fader full, worst shape, Drive off: 2x / 4x / 8x | −40 / −60 / −85 dB | −47.8 / −69.0 / −92.6 dB |
| The same with Drive on | −35 / −40 / −65 dB | −35.5 / −55.1 / −83.9 dB |
| Presets | level matched within 1 dB | 0.03 dB |
| CPU, everything running, 48 kHz stereo: 2x / 4x / 8x | 6 / 10 / 18% of one core | 2.1 / 3.5 / 6.6% (this machine; CI prints its own) |

The test sounds: a sine and a triangle at 110 Hz, a drum loop, a bass line and pink noise. Very high notes driven hard alias
more than the 1 kHz test tone; 8x helps there.

### Decisions (from the manual, and where it does not say)

1. **Where Drive sits**: the manual's text puts it on the input; shop listings say "over wavefolded output"; the manual's
   drawing (the same number of folds, taller and fatter) fits either. So: a Place menu, with the manual's place first.
2. **The bias switch and jack**: the quick start is the more exact of the two. The manual can be read as a sound in the jack
   replacing the offset even with the switch up; here the offset stays and the sound joins, as the quick start says.
3. **My version's choices, not the module's** (nothing is published about them): the fold shapes, the level of the first fold
   (−9 dBFS), the fader's 60 dB range, how hard Drive pushes (12 dB in, 8 dB out), full Bias being one whole fold, the times of
   Strike's Decay, Opens, Velocity, Burst, the loudness make-up, and taking away the constant offset Bias makes (the module's
   output is DC coupled).

### Factory presets

Every preset is level matched (K-weighted loudness, averaged over pink noise, a drum loop and a bass line; those marked
"notes" make their own sound from MIDI notes and are matched with a bass line's notes). None changes Quality (or Zoom).

| Preset | What it is |
|---|---|
| Init | The first-load settings. |
| West Coast Voice (notes) | Manual: a triangle, fader down, a long strike on every note, a little Bias. |
| West Coast Bongo (notes) | Manual: a sine, fader down, a short strike. |
| Summed Wavefolder | Manual: a second sound (choose it in Side Chain) folds together with the track, Drive on. |
| Burst Generator (notes) | Manual: every note strikes five times, a sixteenth triplet apart. |
| Two Bar Swell | The LFO (triangle, 2 bars) raises and lowers the fold. |
| Octave Glass | Round at full Bias: plain waves sound an octave up. |
| Touch Fold | The Follower opens the fold: play harder, fold more. |
| Quiet Parts Fold | The Follower closes the fold: hits stay plain, the quiet parts between them fold. |
| Sixteenth Strikes | The LFO strikes on every sixteenth: a rhythmic gate. |
| Output Grit | Triangle with Drive over the folded sound, 60% mixed. |
| Soft Haze | Soft pushed to the top, half mixed. |
| Shifting Symmetry | The LFO's random steps move the Bias on every eighth. |

## Later (ideas, not built unless asked)

- An input level that sets itself, so quiet and loud tracks fold the same without touching Gain.

## How it is built and checked

GitHub Actions builds everything; nothing is compiled on a Mac by hand. Every push runs:

- **Engine self-test** (`engine/tests`, plain C++, no Logic): the shapes against their areas; the loudness, aliasing and CPU
  limits above; the bias switch in both places (fader down: only the outside sound; scaling and inverting; even harmonics;
  the octave at full Bias; silence in, silence out with the LFO on Bias); Drive in both places; Strike (decay times, velocity,
  hits in the track and side chain, the button), Burst (count, spacing at two tempos, starting again), the LFO striking on
  the beat; the LFO's rates and shapes, the Follower's level and times, every modulation destination; left and right separate,
  the note oscillator's pitch, the side chain standing in, the dry path at every rate and Quality; 14 controls and Quality
  flipped on a low sine (no clicks); random settings every 32 samples at five sample rates (finite, bounded); every preset's
  loudness and peak.
- **Plugin-layer check** (`check/`, `FoldathrooCheck`): the control list against the stored 0.1.0 list, saved projects of every
  version, the first-load sound, hosting like Logic, the reported latency, the side chain; the panel (every zoom, the title
  between its ornaments in the drawn pixels, every text fitting and touching no other, no overlaps, the dimming rules, the
  live pictures showing the engine's sound, the stored artwork, the live update's cost); heavy automation; the presets;
  Logic's tempo reaching the LFO and Burst. It also draws pictures of the panel.
- **macOS build**: AU and VST3, universal binary checked with `lipo`, ad-hoc signed, Apple's `auval` (a hard gate),
  `pluginval` at strictness 5 for AU and VST3 (also a hard gate), and the package with the installer and INSTALL.txt.

Layout: `engine/` (the sound: plain C++17, no JUCE, reusable), `plugin/` (the AU / VST3 wrapper, controls, panel), `check/`
(the plugin-layer check), `tools/install/` (the shared installer, unchanged).

Codes (fixed for good): AU type `aumf` (MIDI-controlled effect), plugin code `Fldh` (used by no other public particledots
plugin when chosen, 2026-12-24), manufacturer `Pdot`, bundle id `com.particledots.foldathroo`, internal name `Foldathroo`,
name in Logic `foldathroo`.

**Every control was fixed in 0.1.0** (32 controls: ids, order, ranges and menus), so automation and saved projects never break.
They are listed in `check/golden/layout-0.1.0.txt`, which every build checks.

## Reused code (all from particledots repos)

- **Resona 0-47** (the template): the repo layout, the workflow, the check program, the README style, the installer
  (unchanged), `Style.h` (Anamnesis 0.3.1's look, unchanged), the knobs, fader, switches, menus and stored-artwork drawing, the
  fonts, the oversampling and the click-free Quality switch, the output limiter, the MIDI and side-chain handling, hits, the
  LFO, the Strike button, the presets' layout and level matching.
- **COMPLICATOR**: the band-limited folding method and the Triangle shape.
- **New**: the Round, Body and Soft shapes, the fold fader and everything that adds to it, Bias with its switch and outside
  sound, Drive with its Place, the Strike envelope, Burst, the Follower, the note oscillator, the measured loudness make-up,
  the live pictures, the 12 presets.

Fonts: Space Grotesk (SIL Open Font License, `plugin/Fonts/OFL-SpaceGrotesk.txt`) and, for the title, Marcellus (SIL Open Font
License, `plugin/Fonts/OFL-Marcellus.txt`), both built into the plugin.

## Test results

**Milestone 1 (0.1.0), 2026-12-24: works, on both Macs.** M4 Mac mini (macOS Tahoe, Logic Pro 11.2.2) and Intel Mac (macOS
12.7.8, Logic Pro 10.7.8), run 51618020273. Bryn's report: "everything works". The test list was:

- Installing with the installer.
- As an Audio FX on a playing track: obvious folding at first load, about as loud as with the plugin off, the pictures moving.
- Fold and Bias from end to end, all four Shapes, Drive on the Input and the Output: no crackles, pops or big jumps; silence
  with the fader at the bottom.
- Strike by Track hits with the fader down; Sixteenth Strikes in time with the song; Summed Wavefolder with a second track in
  the Side Chain menu.
- As an AU MIDI-controlled effect: West Coast Bongo in tune with a piano at C3, C4 and C5; Burst Generator striking five times.
- Zoom and Quality saved with the project.
