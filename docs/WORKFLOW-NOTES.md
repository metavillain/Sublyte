# Workflow notes

How Sublyte is worked on: the loop, what "tested" means here, the traps met so
far, and where the time goes. Kept current by Claude; read it before larger
work.

## 1. The loop

1. Orient: `CLAUDE.md`, `docs/rules.md`, the open questions in `docs/design.md`.
2. Questions that gate the work go to the owner **in one batch, up front**.
   Answers become dated SETTLED entries in `rules.md` before anything is built.
3. Anything built without an answer goes in the `rules.md` Placeholders table.
4. Build one system; run `bin\check.ps1`; mutation-test each fix.
5. Report what works, what is placeholder, what is next. Commit only when asked.

## 2. Test criteria (what `--test` proves)

| Area | Passes when |
| --- | --- |
| Determinism | seed 12345 rolls `Em7 A Gmaj7 Bm Dadd9 Asus2 D Gadd9` and pass 5 hashes to `36dcadd39e6f8da0`, on Windows (MSVC) and macOS (Clang) |
| The dice | over 5 moods x 7 lengths x 60 seeds: no diminished chord, no chord repeats into itself (wrapping), every chord tone in the scale, 55-85% start on the home chord |
| Pass plans | chord and arp notes are chord tones, melody in the scale, drone on the key; variation 0 = identical passes, variation 1 = passes differ, chords never change |
| Recordings | every instrument within 20 cents (YIN), a held note's level steady across whole loop lengths (< 1 dB), no loop-seam step > 10x the typical |
| Synths | in tune (saw 8, pluck 12, biwa 35, bell 5 cents; the bell by its loudest partial, an octave below to three above); recording and synth partner within 10 dB |
| Engine | sensible level, never above full scale, silence and no hanging voices after stop, chords change on the DAW's beat at 120 and 60 BPM, mid-loop start chases the right chord, the drone is one voice across passes, MIDI plays and releases, a second run after prepare is bit-identical |
| Saving | a rolled loop with an edited chord re-opens as the same loop (in-process) |
| Rolling sounds | never Blank Synth, never the same sound, deterministic, every finished sound reachable; unlocked layers change and arrive as made; locked layers keep sound and tweaks; locked chords stay; Back restores chords, sounds and knobs, 20 deep; all locked = no change; locks saved |
| MIDI control | the buttons and locks are DAW parameters after all 0.1.0 ones; a roll while playing changes the output first at the bar's sample (180000 at 64 BPM), stopped at once, and making it the saved state changes no sample; Back waits too; Roll again replaces, Back cancels; a waiting roll lands if the audio stops; DAW presses act on the rising edge only; learn a CC (a note is refused for a knob), the knob follows 0..127 on its channel only; a pad is Roll, a CC button flips a lock per press; a mood pad clicks the mood; re-learning moves a source; Forget; a new Sublyte loads the map, an open one picks up another's change; mapped notes are silent, others play; a 0.1.0 project's locks; a project saved mid-press does not roll; the map file is in the tests' own folder |
| MIDI learn on screen | a right-click neither presses a button nor moves a slider; every parameter and mood button has a control to right-click; the editor's right-click opens a menu; Learn MIDI starts learning |
| The real VST3 | loads, named Sublyte, instrument with MIDI, has its parameters (Roll, Back, Play / stop and the locks too), silent when the DAW is stopped, plays when it plays, fades to silence, a saved project re-opens sounding the same |

Not automated: taste and balance, real-DAW behaviour, how the keyboard feels.

## 3. Traps met (and the fix)

- **`(b - a) * (b - a)` in `int` overflows past 46 340 samples.** A 1-second
  Goertzel window read NaN and a bell looked 220 cents flat. Do window maths in
  `double`. A wrong measurement looks exactly like a wrong sound: when a test
  fails, check the meter before the instrument.
- **A theory about a sound is not a measurement.** The bell's FM index "should"
  have hidden its fundamental; the widened test showed it does not. The sound
  was left as it was.
- **State that outlives `prepare`**: the reverb's modulation phase. "A second
  run is identical" caught it; mutation-tested.
- **Restoring a mutation with a PowerShell copy left the mutant in place once.**
  Use `git checkout` (CLAUDE.md), and before the first commit use the Edit tool.
- **PowerShell 5.1 `Set-Content -Encoding utf8` writes a BOM.** Strip it, or
  write with the file tool.
- **A `>` in a PowerShell argument is a redirect**: it left empty files named
  `Dsp.h` and `4.4.4` in the root. Quote such arguments.
- **VSCO file names contain `#`**: escape each URL path segment.
- **VSCO octave names differ**: sections use middle C = C3, the solo violin C4.
  SampleBuilder measures the pitch (YIN) instead of trusting names.
- **JUCE's VST3 host skips `prepareToPlay` when the rate and block size are
  unchanged** (DAWs do the same). A plugin played, stopped and prepared again
  carries on from where it was, so comparing it with a fresh one fails at
  sample 0. Call `releaseResources()` first to model a reopened project.
- **A round-trip test that never changes the thing proves nothing**: the
  saved-loop check rolls and edits a chord first; mutation-tested by dropping
  the chords from `setStateInformation`.
- **JUCE's VST3 wrapper adds 2048 MIDI-CC parameters** (2143 in all); that is
  normal, not ours.
- **A reset that uses the last settings hides until a default changes.**
  `prepare` reset the Space smoother to the engine's stored `params.space`: on
  a fresh engine those were the engine's own defaults, which happened to equal
  the parameters' defaults. When Calm's atmosphere moved Space to 0.6, the
  first run glided from 0.45 and every later run did not (3.7e-5 apart). Fix:
  the first block after `prepare` snaps the smoothers to its own settings.
  Caught by "a second run after a fresh prepare plays the same".
- **One mutant can hide another.** Seven mutants planted together: the one that
  broke the re-run made every render differ, so "every mood knob reaches the
  sound" passed with two wiring mutants in. Plant mutants that change a shared
  signal (determinism, the output itself) on their own.
- **`System.Drawing` cannot read PNG images below 256 px in an `.ico`**
  (Explorer can). IconBuilder writes classic 32-bit bitmaps below 256 and PNG
  only at 256.
- **`juce_add_plugin` fails to configure if `ICON_BIG` is missing**, so the
  icon arguments are added only when the files exist (the first IconBuilder
  run needs a configured project).
- **`processBlock` on a processor that was never prepared crashes** (the engine
  has no buffers). A test helper that renders must prepare first (`Player::start`).
- **A crashed test run leaves its temporary settings folder behind**: the
  clean-up is a destructor. Delete `%TEMP%\SublyteTestHost-*` after a crash.
  `std::cout` is unbuffered in the test host so a crash shows the last check.
- **A JUCE button clicks on a right-click**, and a linear slider jumps to a
  right-click. MIDI learn's right-click goes through `Learnable<>`, which keeps
  it from reaching the control.
- **The processor's timer runs in the snapshot harness** (the dispatch loop) but
  no audio does, so a roll waiting for its bar lands after 10 ticks without
  audio. The MIDI snapshot plays a block just before it rolls.
- **Timers do not run in `--test`** (no dispatch loop): tests call
  `handlePendingActions()` where the app's timer would.
- **A later step can redo what a mutant removed.** With "assigning saves the
  map" planted out, "a new Sublyte has them" still passed: Forget, later in the
  same test, saves the whole map. Another check caught it; know which check
  owns each behaviour, and keep a test's later steps from repairing its earlier
  ones.

## 4. Efficiency

- A full Release build is about 2 minutes; `--target SublyteTestHost` plus
  `--engine-test` is the fast loop for engine work.
- `--engine-test` skips the plugin load; `bin\check.ps1 -SkipPluginval` skips
  the slowest step.
- `--midi-test` runs only the dice, MIDI control and MIDI learn checks (a few
  seconds): the loop for mutation-testing that code, one build per mutant.
- Demos for listening: `SublyteTestHost --demo build\demos` (one per mood,
  through the whole processor, about 70 seconds each with the tail).
- The icon: `bin\check.ps1 -Icon` redraws `assets\icon`.

## 5. Scope questions waiting for the owner

See `design.md` open questions #10-14. Also worth asking: what else should the
dice randomize (sounds, which layers are on), or only the chords?
