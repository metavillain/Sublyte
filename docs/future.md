# Sublyte: parked ideas

**Nothing here is committed.** The owner decides what leaves this file. We never
build half of an unapproved idea; we keep the code from ruling it out and note
the seam here.

Each entry has the idea, **From:** (who, when), **Already fits:** (what the code
can take today) and **Would need:** (the real cost, in one line). A rejected
idea stays, marked rejected with the reason, so it is not proposed again.

---

## Phones (Android, iOS)

**From:** the owner, 2026-12-06 ("the layout should fit phones later").

**Already fits:** the engine is plain C++ with no desktop dependency; the
editor scales from one fixed aspect ratio, and the recordings are 4 MB.

**Would need:** BitBuddy's Projucer Android project and AUv3 iOS build, a
layout pass for a narrow screen, and CI jobs (BitBuddy's `build.yml` has both).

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
