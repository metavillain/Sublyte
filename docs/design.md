# Sublyte: design

**Authored by the project owner.** This document outranks the code. If they
disagree, the code is the bug.

<!-- The assistant does not write this file. It may format it, ask about gaps,
     and move answered questions into the answered table: nothing else.
     The premise and tone below are the owner's own words from 2026-12-06. -->

## Premise

A synth made the way BitBuddy was made, but instead of chiptune / 8-bit sounds
it creates **mellow string / orchestral / ambient music that loops**. The goal is
to create **extended loops to jam over on guitar, piano, etc.** Use should be
**super easy to get started**, with a variety of sounds and random generators,
but it **can get complex** if you want to fine-tune, or have specific sounds in
mind that you want to build from scratch.

## The loop

Pick a mood (the key is shown and can be changed), roll the dice for a chord
loop, press play, and jam over it. The loop repeats with gentle variation so it
never feels stuck. Click any chord to change it. (From the 2026-12-06 answers;
details in `rules.md`.)

## Structure

A loop runs for as long as you jam. In a DAW it starts and stops with the DAW.

## Tone

**The look:** clean and clear to navigate, calming and simplified.

**The sound we are aiming for:** "Violin Sky" (Spotify), Peter Ries' music, and
dimhaus' *Afterimage* album.

---

## Open questions

13 have been answered; the answers live in `rules.md`, marked `SETTLED`.

Each entry below marks a place where implementing something means inventing
design. **They are not a to-do list.** Ask, get the answer into `rules.md`,
then build.

### Still open

| # | Question | What it blocks |
| --- | --- | --- |
| 10 | When you play notes on a MIDI or computer keyboard while the loop runs, what happens: the sound plays live over the loop, the notes set the current chord, or both? | Keyboard and MIDI input |
| 11 | What does each mood sound like (scale, chord style, tempo, space)? The nine names and their order are settled; their insides are first drafts. | The mood tables (placeholders built, see `rules.md`) |
| 12 | Which ready-made sounds (presets) ship, and what is each called? | The preset list (placeholders built) |
| 13 | What does the "build it from scratch" page let you change? | The deep sound editor (placeholder controls built) |
| 14 | dimhaus *Afterimage*: a link? It could not be found online. | Nothing; it would sharpen the sound target |
| 15 | Should the dice also roll the tempo, or which layers play? (Sounds: answered, see `rules.md` § The dice roll the sounds too.) | More random generators |

### Answered

| # | Question | Answer | Where |
| --- | --- | --- | --- |
| 1 | What is it called? | Sublyte | `rules.md` § Name |
| 2 | How do the loops get made? | Roll + edit a chord loop | `rules.md` § How a loop is made |
| 3 | Where do the sounds come from? | Both: synthesized and recorded | `rules.md` § Sounds |
| 4 | Where does it run, and who gets it? | Windows + Mac, public | `rules.md` § Platforms, § Sharing |
| 5 | What else plays in the loop? | Drone, arpeggio, violin melody | `rules.md` § What plays in the loop |
| 6 | Which recorded instruments? | Solo violin, string section, upright piano, harp; biwa | `rules.md` § Sounds |
| 7 | How does each pass differ? | Same chords, gently varied | `rules.md` § Variation |
| 8 | In a DAW, what sets tempo and start/stop? | The DAW | `rules.md` § In a DAW |
| 9 | Loop length, mood or key, look | 2-8 chords; mood words, key shown; soft dark | `rules.md` § How a loop is made, § Look |
| 16 | Can a DAW or MIDI controller press the buttons and toggles? (The owner asked.) | Yes: Roll, Back, the locks, play / stop; a roll lands on the next bar; Sublyte's own MIDI learn; kept on this computer | `rules.md` § MIDI control |
| 17 | More instruments and a panel to choose them? (The owner asked.) | Viola section, solo cello, cello section, erhu, đàn tranh, bowed psaltery, medieval lyre, Hungarian zither, modelled sitar; a right-side panel turns instruments on / off for the dice and the menus, kept on this computer | `rules.md` § More strings and an instrument panel |
| 18 | Phones and tablets? (The owner asked.) | Android app; iPhone / iPad app and AUv3 plugin; held sideways, laid out for fingers; the APK on the download page, everything ready for Google Play later | `rules.md` § Phones and tablets |
| 19 | A home-screen widget? (The owner asked.) | Android, one mood per widget with Roll and Play / Stop, working without opening Sublyte; the loop keeps playing in the background, with a notification | `rules.md` § Home-screen widget |

### Retired

| # | Question | Retired by |
| --- | --- | --- |
