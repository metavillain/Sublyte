## Sublyte 0.2.0: play it from a MIDI controller

A calm loop synth for jamming. Pick a mood, roll the dice, press play, and play
along on guitar, piano or anything else. The loop repeats for as long as you
like, gently changing on each pass so it never feels stuck.

## 🎛️ New in 0.2.0

- **MIDI learn.** Right-click any control, choose **Learn MIDI**, then move a
  knob or fader on your controller (for knobs, sliders and menus) or press a
  pad, key or button (for Roll, Back, the locks, play / stop, the on / off
  switches and the moods). Right-click again to see or forget an assignment.
- **Kept on your computer**: map a controller once and it works in the app and
  in every project.
- **Rolls land on the next bar.** While the loop plays, Roll and Back wait for
  the next bar line, so the change arrives in time. The dice glow while a roll
  waits; press Roll again to roll again, or Back to call it off.
- **Your DAW can press them too**: Roll, Back, Play / stop and the locks are
  plugin parameters now, for automation or your DAW's own controller mapping.
- A key or pad assigned to a control doesn't play a note; every other note
  still plays over the loop. Projects saved with 0.1.0 open with their locks.

> **Early days.** The moods, sounds and controls are first drafts. Tell us what
> you think. 🎧 [Hear the demos](https://github.com/metavillain/Sublyte#-listen),
> one for each mood.

## 🎻 Download Sublyte

| Your computer | Download |
|---|---|
| **Windows** 10 / 11 (64-bit) | **Sublyte-…-Windows.zip** (below) |
| **Mac** (Apple Silicon or Intel, macOS 10.13+) | **Sublyte-…-macOS.zip** (below) |

Unzip it and open **READ ME FIRST.txt**. The short version:

- **Windows:** double-click `Sublyte.exe` to play right away, or
  `Install Sublyte.bat` to use it in your music software. If Windows says
  *"Windows protected your PC"*, click **More info → Run anyway**.
- **Mac:** double-click `Install Sublyte.command`. If macOS blocks it, open
  **System Settings → Privacy & Security → Open Anyway** (macOS 14 and older:
  right-click → **Open**). In GarageBand or Logic it is under
  *AU Instruments → Sublyte*.

## What it does

- **Nine moods** to start from: Calm, Hopeful, Dreamy, Wistful, Dark,
  Floating, Nocturne, Ancient and Glow, in any key. Each sets its own scale,
  chord colours, tempo and space.
- **Mood knobs** shape every layer at once: **Brightness**, **Softness**,
  **Motion** and **Density** (from sparse to lush).
- **Roll a chord loop and its sounds**: 2 to 8 chords, 1, 2 or 4 bars each;
  click a chord to change it.
- **Four layers**: soft chords, a low drone, a slow arpeggio and a floating
  violin melody, each with its own switch, sound, volume, and quick
  Real / Synth and Tone knobs; each layer's light glows as it plays.
- **Real recordings blended with synthesis**: string section, solo violin,
  harp and upright piano, with pads, plucks, bells and a modelled *biwa*.
- **Locks and Back**: keep the chords or any sound while you roll the rest;
  undo a roll.
- **Made for playing along**: each chord shows its notes, the scale's notes are
  listed for soloing, and the next chord glows just before it arrives.
- **In a DAW** it follows your tempo and play/stop; MIDI notes play over the
  loop.
- **MIDI controllers**: learn any control to a knob, fader, pad or key.

## What you get

- The **Sublyte app** (plays on its own, no music software needed)
- The **plugin**: VST3 (Windows + Mac) and Audio Unit (Mac: GarageBand, Logic)
- The full source code

## Tested on every build

133 automated checks (the dice, tuning of every recording and synth, loop
seams, timing against the DAW's tempo, saving and re-opening, locks and Back,
the moods and mood knobs, rolls landing on the bar to the sample, MIDI learn)
through the real plugin · [pluginval](https://github.com/Tracktion/pluginval)
at its strictest level · Apple's `auval` on Mac.

Recordings: [VSCO 2 Community Edition](https://github.com/sgossner/VSCO-2-CE)
by Versilian Studios, public domain. Sublyte is free software (GNU AGPLv3).
