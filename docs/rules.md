# Sublyte: rules

**The document the code is written against.** Numbers, timings, edge cases.
Authored by the project owner; the assistant transcribes answers into it and
never invents an entry.

## Conventions used in this file

- A heading marked **SETTLED** is decided. Date it. Do not re-open it in code.
- A number in a table marked **placeholder** is a stand-in chosen so the system
  can be built and tested. **When real numbers arrive they replace these, and
  the table is deleted rather than updated.**
- An edge case **decided in code** rather than by the owner is flagged as such,
  so it can be overruled cheaply.
- A **near miss** (a decision that was nearly reversed by a badly framed
  question) is recorded next to the decision, not just corrected.

---

## Name: SETTLED 2026-12-06

**Sublyte.** It shows in every DAW's plugin list and on the app window.

## How a loop is made: SETTLED 2026-12-06

**Roll and edit a chord loop.** Pick a mood, roll the dice for a chord
progression, press play: it repeats as a slowly evolving loop. Click any chord
to change it.

- **The feel is picked with mood words** (e.g. Calm, Hopeful, Wistful, Dreamy,
  Dark). Each mood picks a scale and a chord style. **The key is shown and can
  be changed.**
- **Length is adjustable: 2 to 8 chords** (default 4). **Each chord lasts 1, 2
  or 4 bars** (default 2). The dice roll as many chords as are set.

Consequence: the dice must give the same loop for the same roll on Windows and
on Mac (a saved project re-opens with the same chords), so generation uses
Sublyte's own seeded random numbers, never the C++ library's distributions,
which differ between compilers.

## What plays in the loop: SETTLED 2026-12-06

The **chords** (a soft string / pad bed) always play. On top, each with **its
own on/off and volume**:

- a **low drone / bass note**: a deep held note that anchors the key;
- a **slow arpeggio**: chord notes picked out one at a time (piano, harp, bell-like);
- a **floating violin melody**: a slow generated line drifting over the top.

Near miss: the question warned that the melody "could compete with what you
play"; the owner chose it anyway. Its on/off switch is the answer to that.

## Variation: SETTLED 2026-12-06

**Same chords, gently varied.** The chords stay put so you can follow them;
voicings, swells and textures shift a little on each pass so it never feels
stuck. (Not "exactly the same", not "chords drift".)

## Sounds: SETTLED 2026-12-06

**Both synthesized and recorded.** A synth engine (pads, string ensembles, airy
textures, bells), plus real recordings layered with it.

**Recorded instruments:** solo violin, string section (violins, violas, cellos),
upright piano, harp. They come from **VSCO 2 Community Edition** by Versilian
Studios (Sam Gossner), CC0 public domain; credit is given in the README and the
app as the library asks.

**Biwa: synthesized.** No free biwa recordings with a usable license exist
(VSCO 2, VCSL and Freesound checked, 2026-12-06), so the biwa is a modelled
plucked string with the buzzing *sawari* bridge, tweakable like the other synth
sounds. The owner added the biwa themselves (typed in under "Other").

## In a DAW: SETTLED 2026-12-06

**Follow the DAW.** As a plugin, Sublyte plays when the DAW plays, at the DAW's
tempo, so the loop lines up with what is recorded. The standalone app has its
own play button and tempo.

## Platforms: SETTLED 2026-12-06

**Windows and Mac**: a VST3 plugin (plus AU on Mac) and a standalone app (open
it, press play, jam). The layout is made so it can fit phones later; phones are
not built now.

## Sharing: SETTLED 2026-12-06

**Public repository, AGPLv3, with a download page**, like BitBuddy.

Near miss: platforms and sharing were asked as one option ("Win + Mac,
public"), which is two decisions in one answer. Both are recorded; if either
changes, change only that section.

## The dice roll the sounds too: SETTLED 2026-12-06

The owner: "make the dice roll the sounds too". Answers design.md #15 for
sounds; tempo and which layers play are not rolled.

The details below were **decided by Claude** on the owner's instruction "add
features that will improve the user experience" (2026-12-06), after the owner
skipped the questions about them. Each is cheap to overrule:

- **Locks.** Each layer card has a lock, and the chord row has one. Roll
  changes the chords and the sound of every unlocked layer. Locked = kept.
- **Never Blank Synth.** It is the starting point for building a sound by
  hand, so only finished sounds are rolled, and never the sound already there.
- **A rolled sound arrives as made**: that layer's fine-tune knobs and octave
  go back to the middle. To keep tweaks, lock the layer.
- **No mood leaning**: every allowed sound is equally likely in every mood.
- **Back** undoes a roll (chords, sounds and the knobs a roll reset), up to 20
  steps. Edits made by hand are not part of it.
- Locks are saved with the project; the Back history is not.

## Help while jamming: decided by Claude 2026-12-06

On the same instruction, to serve the premise (jamming over the loop on guitar
or piano):

- each chord card shows the chord's notes under its name;
- the notes of the scale are shown under the loop, for soloing;
- while playing, the next chord glows softly during the last beat before it
  arrives.

## Fuller layer cards: decided by Claude 2026-12-06

The owner: "make the layer cards less empty". What fills them was chosen by
Claude, cheap to overrule:

- **Real / Synth** and **Tone** as quick knobs on every card: the two settings
  that change a layer's sound most, the same ones as on the fine-tune page;
- the layer's coloured dot **glows with what the layer is playing**;
- on the Arpeggio card, the speed menu and Fine-tune share the bottom row.

## More moods, mood knobs, a more atmospheric start: SETTLED 2026-12-06

The owner: "make default settings more atmospheric with more options to set
various moods", then chose **both** more mood words and mood-shaping knobs, and
to **hold 0.1.0** so they ship in it (the mood list's order becomes permanent
once projects are saved with it).

Decided by Claude within that answer, cheap to overrule (the moods' sound is
still design.md #11):

- **Nine moods**: Calm, Hopeful, Dreamy, Wistful, Dark, then **Floating**
  (major, open sus and add9 chords, no V), **Nocturne** (minor, 7ths and 9ths),
  **Ancient** (phrygian; suits the biwa), **Glow** (major, warm maj7s, leaning
  on IV). Order permanent from 0.1.0.
- **Each mood has an atmosphere**: clicking a mood also sets the tempo (the
  standalone's), Space and Size to that mood's values. Moving them afterwards
  is yours. A DAW automating the mood changes only the mood.
- **Mood knobs**, for every layer at once, middle = no change:
  **Brightness** (darker / brighter), **Softness** (quicker / slower swells and
  longer tails), **Motion** (stiller / more vibrato and drift), **Density**
  (fewer arpeggio and melody notes / a fuller texture: an upper octave on the
  chords, then thirds under the melody).
- **A new Sublyte starts as Calm sets it**: 64 BPM, Space 0.6, Size 0.85, and
  a slow arpeggio.

## MIDI control: SETTLED 2026-12-07

The owner asked whether "the options and toggles [can] be assigned and
controlled to/by buttons in a daw or on a midi controller", chose to do it
before phones, and answered:

- **A DAW or MIDI controller can press Roll, Back, the locks, and play / stop
  in the app.** (Every knob, switch and menu was already a DAW parameter.)
- **A Roll pressed while the loop plays lands on the next bar**, the on-screen
  button too. Stopped, it lands at once.
- **Sublyte has its own MIDI learn**: right-click a control, then move a knob or
  press a pad to assign it. It works in the app and in any DAW.
- **The assignments are kept on this computer**: map a controller once and it
  works in the app and every project.

Decided by Claude within those answers, cheap to overrule:

- **Back also lands on the next bar** (it is the same kind of change). Pressing
  Roll again while one is waiting replaces it; Back while one is waiting
  cancels it.
- **Roll, Back and Play / stop act on a press** (a pad's note, or a controller
  button going up past the middle); letting go does nothing. Play / stop does
  nothing in a DAW, where the DAW's play button rules.
- **A lock or an on / off switch flips on each press.**
- **Knobs, sliders and menus follow a controller knob or fader**; a pad cannot be
  assigned to them. A mood button can be assigned to a pad, and pressing it acts
  like clicking the mood (its tempo and space too).
- **One control per controller knob or pad**: assigning it again moves it. A
  learned control answers on the channel it was learned on.
- **Notes assigned to a control do not play**; every other note still plays
  over the loop (design.md #10 is still open).
- The locks become DAW parameters; projects saved by 0.1.0 re-open with their
  locks.
- The assignments live in `midi-map.xml` in Sublyte's folder in the user's
  application data; an open Sublyte picks up changes made in another one.
- **On screen**: the right-click menu offers *Learn MIDI* (or *Stop learning*)
  and *Forget*; the control being learned breathes with the lavender glow and
  the help line says what to move; hovering an assigned control shows its
  assignment. The dice glow while a roll waits for its bar, and Back while a
  Back waits.
- The mood is learned one mood button at a time (no single control sweeps the
  moods). A waiting roll that the audio stops reaching (no audio for about a
  third of a second) lands at once.

## App icon: decided by Claude 2026-12-06

The owner: "also make an ico and icon". The design was chosen by Claude to
match the settled Look, cheap to overrule: the app's night-blue tile, a soft
lavender glow, and the loop as a ring of moonlight that brightens towards a
glowing dot (the playhead going round), with a few faint stars at large sizes.
Drawn in code (`tools/IconBuilder.cpp`, `bin\check.ps1 -Icon`) into
`assets/icon`: the app's icon on Windows and Mac, and `Sublyte.ico`.

## Look: SETTLED 2026-12-06

**Soft dark, night calm**: deep blue / charcoal with a soft glow, easy on the
eyes in a dim room. Clean, clear to navigate, calming, simplified (design.md).

---

## Placeholders: built so the system can be tested, waiting for the owner

These were chosen in code. **Each one is a stand-in to be replaced, not tuned.**
The open questions that will replace them are in `design.md`.

| Thing | Placeholder | Replaced by |
| --- | --- | --- |
| Mood insides | Calm (major), Hopeful (mixolydian), Dreamy (lydian), Wistful (dorian), Dark (natural minor), Floating (major), Nocturne (minor), Ancient (phrygian), Glow (major); each with its own chord-degree and chord-shape weights and its tempo, Space and Size (`src/engine/Theory.cpp`). Diminished chords are never rolled. The names and order are settled (§ More moods) | design.md #11 |
| Mood knob ranges | Each moves its layer knobs by up to half their range either way; Density thins arpeggio notes by up to 3 in 4 and melody notes by up to 6 in 10 (a chord's first notes stay), adds the chords' upper octave from 65%, thirds under the melody from 85% | design.md #11 |
| Starting state | Key D, mood Calm with its atmosphere, 4 chords of 2 bars, all four layers on | design.md #11 |
| Mood change | Keeps the loop's chord degrees and re-reads them in the new scale; the dice are not re-rolled | design.md #11 |
| Drone note | The key's root, low (MIDI 36 + key), sometimes with its octave on a varied pass | design.md #11 |
| Presets | Chords: Strings, Warm Pad, Glass Pad, Piano, Harp, Blank Synth. Drone: Cello Drone, Deep Pad, Sub Hum, Blank Synth. Arpeggio: Harp, Piano, Biwa, Glass Bells, Soft Pluck, Blank Synth. Melody: Solo Violin, Violin + Air, Biwa, Glass Bells, Soft Lead, Blank Synth (`src/engine/Sounds.cpp`, append-only) | design.md #12 |
| Deep editor controls | Per layer: Real / Synth blend, Tone, Attack, Release, Width, Movement, Air, Shape, Space, Octave (-2..+2); every knob starts in the middle = the preset as made; "Back to the preset" | design.md #13 |
| Arpeggio speed | Slow / Flowing / Rippling = a note every 1, 1/2, 1/4 beat | design.md #13 |
| Keyboard / MIDI notes | Play live over the loop with the Chords layer's sound; they do not change the chords. Sustain pedal holds them. No computer-keyboard playing | design.md #10 |
| Company name in DAWs | "Sublyte" (plugin lists group by company) | ask with design.md #12 |

---

## Open

Questions live in `design.md`. When one is answered it moves here as a SETTLED
section, and the `design.md` row moves to the answered table.
