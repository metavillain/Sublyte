# Sublyte: parked ideas

**Nothing here is committed.** The owner decides what leaves this file. We never
build half of an unapproved idea; we keep the code from ruling it out and note
the seam here.

Each entry has the idea, **From:** (who, when), **Already fits:** (what the code
can take today) and **Would need:** (the real cost, in one line). A rejected
idea stays, marked rejected with the reason, so it is not proposed again.

---

## Phones (Android, iOS)

**From:** the owner, 2026-12-06 ("the layout should fit phones later"); asked
again 2026-12-07 ("can this be made for android/ios").

**Already fits:** the engine is plain C++ with no desktop dependency; the
editor scales from one fixed aspect ratio, and the recordings are 4 MB.

**Would need:** BitBuddy's Projucer Android project and AUv3 iOS build, a
layout pass for a narrow screen, and CI jobs (BitBuddy's `build.yml` has both).

## A controller knob that sweeps the moods

**From:** Claude, 2026-12-07, while building MIDI learn: each mood button can
be a pad, but no single control picks the mood, so one knob cannot sweep them.

**Already fits:** the "mood" parameter is already learnable in the processor
(`SublyteProcessor` targets every parameter); only the screen lacks a place to
right-click for it.

**Would need:** a place on screen to right-click (the mood row's label, say),
and the owner's say on whether a turned knob also sets the mood's tempo and
space, as a click does.

## The mood leans the dice's sound choice

**From:** Claude, 2026-12-06, while building the sound roll (asked; the owner
delegated instead).

Dark would favour Deep Pad and Cello Drone, Dreamy the Glass sounds, and so on.

**Already fits:** `sub::rollSound` takes a seed per layer; weights per mood
would sit beside the mood's chord weights in `Theory.cpp`.

**Would need:** a weight table per mood and layer, and the owner's ears.

## Tap tempo and keyboard shortcuts (standalone)

**From:** Claude, 2026-12-06.

Tap a key in time with your guitar to set the tempo; Space to play/stop, R to
roll.

**Already fits:** the standalone has its own transport and tempo parameter.

**Would need:** keyboard focus in the standalone only (in a DAW, Space is the
DAW's), and a decision on which keys.

## Save a loop as audio (WAV export)

**From:** Claude, 2026-12-06, while writing the demo renderer.

Bounce N passes of the current loop to a WAV for use outside a DAW.

**Already fits:** the test host's `--demo` renders loops offline; the engine is
deterministic, so a bounce matches what plays.

**Would need:** a button and file chooser in the standalone app, and a
decision on length and tail.

## Save and share loops (sound codes)

**From:** Claude, 2026-12-06, by analogy with BitBuddy's sound codes.

**Already fits:** a loop is a seed plus eight chord slots and the parameters,
all already in the saved state.

**Would need:** a text format, copy/paste UI, and the owner's say on whether
sharing belongs in Sublyte at all.
