# Roadmap

**Framework only.** Engine, tooling and infrastructure: things that are true
whatever the moods, presets and controls turn out to be. Product decisions live
in `design.md` and `rules.md`.

## Done

- **Loop generator** (`src/engine/Theory.*`, `LoopGen.*`). Plain C++, seeded
  with Sublyte's own RNG (`Rng.h`), so a roll gives the same chords on every
  compiler. A loop is stored as scale degrees plus chord shapes, so changing the
  key or mood re-reads the same loop. Each pass is planned as a list of notes
  for the four layers; variation picks voicings, arp patterns and melody
  phrases per pass from the seed, never the chords.

  **Not decided here:** the moods and their weights are placeholders
  (design.md #11).

- **Voices and engine** (`Voice.*`, `Engine.*`, `Reverb.*`). Each voice blends
  a recording (looped, interpolated) with a synth part: a unison pad, a
  Karplus-Strong pluck with a sawari bridge (the biwa), or a two-operator FM
  bell. The engine follows a transport (the DAW's, or its own in the
  standalone), schedules notes sample-accurately, ties held notes across
  passes, chases the right chord after a jump, and plays live MIDI over the
  loop. An 8-line FDN reverb is the "Space".

  **Not decided here:** the preset list and the deep editor's knobs are
  placeholders (design.md #12, #13); what MIDI notes do is a placeholder
  (#10).

- **Recordings** (`tools/fetch-samples.ps1`, `tools/SampleBuilder.cpp`,
  `assets/samples/`). 174 VSCO 2 CE WAVs (CC0, pinned commit) become 61
  pitch-checked, trimmed, looped, levelled Ogg files (3.9 MB), embedded in the
  plugin. `bin\check.ps1 -Samples` rebuilds them; the manifest is the contract.
  No Git LFS: the compressed set is small.

- **Test host** (`tests/TestHost.cpp`, run by `bin\check.ps1`). Determinism
  goldens, generator and plan invariants, tuning of every recording and synth,
  loop seams, level balance, timing against the DAW's tempo, chase, ties, MIDI,
  state reset, and the built VST3 loaded like a DAW loads it (play/stop,
  saved-project round trip). Plus pluginval at strictness 10, a CPU benchmark,
  UI snapshots and demo WAVs (`--demo`).

- **CI** (`.github/workflows/build.yml`): Windows and macOS (universal, AU
  checked with `auval`), the same tests on both, so the determinism goldens are
  checked on a second compiler.

## Open framework work

- [x] **Download page and release packaging** (rules.md § Sharing): a `v*` tag
  builds the Windows and macOS zips (app, plugins, installer, READ ME FIRST,
  licence, credits, source) and publishes the GitHub Release page, linked from
  the README. 0.1.0 released 2026-12-06.
- [ ] **Mac code signing / notarisation**: unsigned builds need a right-click
  "Open" the first time.

## Deliberately not decided here

The moods, the sounds, what the controls are called and do, and how it looks:
those belong in `design.md` and `rules.md`.
