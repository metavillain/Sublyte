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
| Recordings | every instrument has its notes (10, the lyre 8) and plays within 20 cents (YIN), new ones included; every bowed recording's held note steady across whole loop lengths (< 1 dB) with no loop-seam step > 10x the typical; prints how long decoding them takes |
| Synths | in tune (saw 8, pluck 12, biwa and sitar 35, bell 5 cents; the bell by its loudest partial, an octave below to three above); recording and synth partner within 10 dB (each gap printed, for balancing) |
| Instruments on and off | every finished sound is in the panel once and on some layer; Blank Synth is not; the dice never pick one that is off and still pick one that is on; off changes the layer playing it at once, a locked one too (it stays locked), as made, not a Back step, other layers untouched; saved at once, a new Sublyte has it off and its starting sound changes; a layer's last one is refused; a saved project opens as saved; a DAW can still pick one that is off; another open Sublyte picks up the list but keeps what it plays, and its dice skip what is off; with two on, every roll moves to the other; a waiting roll and a Back land on ones that are on; the panel opens over the right side, lights what plays, its switch turns one off, the menus leave it out (Blank Synth stays, a DAW's choice shows), picking from a menu still works, the last switch stays on and the help line says why |
| Engine | sensible level, never above full scale, silence and no hanging voices after stop, chords change on the DAW's beat at 120 and 60 BPM, mid-loop start chases the right chord, the drone is one voice across passes, MIDI plays and releases, a second run after prepare is bit-identical |
| Saving | a rolled loop with an edited chord re-opens as the same loop (in-process) |
| Rolling sounds | never Blank Synth, never the same sound, deterministic, every finished sound reachable; unlocked layers change and arrive as made; locked layers keep sound and tweaks; locked chords stay; Back restores chords, sounds and knobs, 20 deep; all locked = no change; locks saved |
| MIDI control | the buttons and locks are DAW parameters after all 0.1.0 ones; a roll while playing changes the output first at the bar's sample (180000 at 64 BPM), stopped at once, and making it the saved state changes no sample; Back waits too; Roll again replaces, Back cancels; a waiting roll lands if the audio stops; DAW presses act on the rising edge only; learn a CC (a note is refused for a knob), the knob follows 0..127 on its channel only; a pad is Roll, a CC button flips a lock per press; a mood pad clicks the mood; re-learning moves a source; Forget; a new Sublyte loads the map, an open one picks up another's change; mapped notes are silent, others play; a 0.1.0 project's locks; a project saved mid-press does not roll; the map file is in the tests' own folder |
| MIDI learn on screen | a right-click neither presses a button nor moves a slider; every parameter and mood button has a control to right-click; the editor's right-click opens a menu; Learn MIDI starts learning |
| Phones | the phone layout where 860 x 550 does not fit, the desktop window where it does (tablets); at six phone sizes (640 x 360 to 932 x 430), 4 and 8 chords, on each page: every control wholly on screen, none overlapping, clear of the help line, buttons, menus and knobs at least 32 points and sliders 26; each control on one page or on all three; Fine-tune and Instruments finger-sized too (the octave's - and +, the instrument switches); a sideways swipe changes the page, a short, a downward or a knob's does not; the page names close Fine-tune and Instruments; on touch a swipe across Roll never presses it, a tap rolls, a long press opens the MIDI menu on a button, a knob and a menu without acting; a touched control's help stays about 4 s, then the notes of the scale; touch wording |
| Widget buttons | `--phone-test` and `--test`: Play on a mood's widget switches to that mood (with its tempo) and plays, and only that widget shows Stop; Stop from any widget stops and changes nothing else; Roll while stopped switches the mood and rolls at once, silently; Roll in the mood Sublyte is in keeps the tempo; Play on another mood's widget while playing switches the mood without starting over (audio identical to pressing the mood); the notification's Roll waits for the bar; the notification's line "Dreamy · G lydian" |
| Phone builds (CI only) | Android: the APK and the Play bundle build, ask for nothing (only the two background-play permissions granted at install), one widget per mood, an adaptive icon, and the app starts and stays up on an emulator (screenshot kept); then `bin/android-widget-test.sh` presses the widget's buttons as the widget does, with Sublyte closed: Play starts it as a foreground service with a media notification naming the mood, another mood's Play switches it, the app opened meanwhile shares the one engine, home keeps it playing, Stop removes the notification, the audio output is let go 15 s later, a Roll while closed is silent and kept (screenshots kept); iOS: the app with its AUv3 inside builds, and starts and stays up on an iPhone and an iPad simulator (screenshots kept) |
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

- **`git checkout` restores a mutant only in a file with nothing else
  uncommitted.** Mid-feature it throws away the feature. Copy the files aside
  before planting, restore by copying back, then `touch` them (a copy keeps the
  old timestamp and MSBuild keeps the mutant).
- **Two safety nets hide a mutant in either.** The roll filters out instruments
  that are off, and scheduling a change re-rolls any that is off: with the
  roll's filter planted out every test still passed. Test what only the first
  one gives (a roll never lands back on the sound it left), or drop it.
- **A plucked recording is levelled over its first 0.4 s,** so one that rings on
  (the đàn tranh) sits louder over a whole note than one that dies away (the
  harp). Its trim is in `Voice.cpp`; re-levelling in SampleBuilder would not
  rewrite its files, because a note's file is kept while its manifest line is
  unchanged and the level is not in the line.
- **A test's mouse is never over a button.** JUCE asks the real pointer
  whether it is over the button, so a synthesized drag "leaves" it and no click
  comes: a test that a swipe does not press passed even with the swipe guard
  planted out. Watch the press itself (a `Button::Listener` counting down
  states).
- **A swipe test needs a page to swipe to.** The knob's swipe started on the
  last page, so the page could not change either way and the test passed with
  the knob guard removed. Swipe toward a page that exists.
- **`setTextBoxStyle` with new numbers rebuilds the text box** with the
  current look's colours: the octave box lost its outline on phones. Its - and
  + grow with the slider's width instead.
- **The newest device type is not the last in `simctl list devicetypes`**:
  that list ends with old models (an iPhone 6s Plus), which a new iOS runtime
  refuses ("Incompatible device"). Pick from the runtime's own
  `supportedDeviceTypes`.
- **JUCE draws an image at the opacity of the last colour set**: after a faint
  star, the feature graphic's icon came out at a tenth. `setOpacity (1.0f)`
  first.
- **`android/` in `.gitignore` matched `assets/icon/android/` too**: a folder rule
  without a leading slash ignores that name at every depth, so the new icon
  layers never showed in `git status`. Anchor generated folders: `/android/`.
- **Decoding 189 recordings took 1.2 s** on the first prepare, one by one. They
  decode on every core now (about 0.35 s), in the manifest's order.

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
- `--phone-test` runs only the phone checks (a few seconds): the loop for
  phone layout and touch work. `--store docs\play-store\pictures` redraws
  Google Play's pictures.
- The phone builds run only in CI (Android about 25 minutes with the emulator,
  iOS about 15): push, and watch the `android` and `ios` jobs.

## 5. Scope questions waiting for the owner

See `design.md` open questions #10-14. Also worth asking: what else should the
dice randomize (sounds, which layers are on), or only the chords?
