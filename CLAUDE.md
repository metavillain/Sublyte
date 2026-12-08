# Sublyte: working notes for Claude

A calm loop synth for jamming over: mellow string, orchestral and ambient chord
loops. JUCE 8 (submodule `external/JUCE`) and C++, built with CMake as VST3, AU
and a standalone app for Windows and macOS. Public repo, AGPL.

## Do not invent design

`docs/design.md` (vision) and `docs/rules.md` (numbers, edge cases) are the
owner's, and they **outrank the code**: if they disagree, the code is the bug.

If building something means deciding what Sublyte does, sounds like or looks
like, and `rules.md` does not settle it, **stop and ask** (`/design-question`).
Do the work the answer does not gate first. Record the answer in `rules.md` as
**SETTLED** with the date, then build. Never fill a gap with a sensible
default: a blocked task is cheap, and a guess gets built on. Anything built
before an answer exists goes in the `rules.md` **Placeholders** table.

Safe without asking: tooling, tests, build, file structure.

## Build only what was asked

Ideas that come up, including yours, go in `docs/future.md` with
**Already fits:** and **Would need:** lines. Never build part of an unapproved
idea; just keep the code from ruling it out.

## Before you say you are done

Run what matches what you touched, and quote the result. If it failed, say so
with the output. Keep the build at 0 warnings.

| If you touched | Run |
| --- | --- |
| anything in `src/`, `tests/`, `CMakeLists.txt` | `powershell -ExecutionPolicy Bypass -File bin\check.ps1`: Release build, the audio tests through the real VST3 (`--test`), pluginval at strictness 10, UI snapshots. Exit code = failed steps |
| how something looks | also look at `build\snapshots\` |
| `tools/SampleBuilder.cpp` or `assets/samples/` | `bin\check.ps1 -Samples` rebuilds the sample set from `build\samples-raw` first |
| a fix | mutation-test it: plant the bug, rebuild, see a test fail, restore with `git checkout` (a copy keeps the old timestamp and MSBuild keeps the mutant) |
| `.github/` or anything Mac-only | CI (`build.yml`) is the only check; watch the run |
| the phone builds (`tools/make-android-project.py`, `bin/*-test.sh`, `src/android/`, `platform/android/`, iOS in `CMakeLists.txt`) | CI's `android` and `ios` jobs (the widget and background play: `bin/android-widget-test.sh`; its `--self-test` proves its checks can fail, here too, with no emulator); the phone layout and the widget's buttons are in `check.ps1` (`--phone-test` for the fast loop) |

Not automated: taste and balance, real-DAW behaviour, MIDI-keyboard feel. Say
when a change needs the owner's ears.

## Report, then stop

Say what works now, the decisions worth surfacing, what you left out and why,
and what is next. Then let the owner steer. Commit only when asked.

## Invariants: breaking these breaks saved projects or sound silently

1. **Parameter ids and choice indexes are permanent.** DAW projects store
   them. Add freely; never rename, reuse or reorder. Adding options to a choice
   changes its 0..1 value per option, so tests compute `index / (count - 1)`.
2. **The same roll gives the same loop on every machine.** Generation uses
   `sub::Rng` (our own), never `std::uniform_*_distribution`, whose output
   differs between MSVC and Clang. A saved project re-opens with the same
   chords. The `--test` determinism golden catches a change.
3. **State that outlives `prepareToPlay` is reset in it**, and the sample rate
   is our own copy from `prepareToPlay` (`getSampleRate()` is 0 in tests).
4. **Tests create processors on the heap and never touch the user's
   settings.**

## Releasing

Bump `project(Sublyte VERSION ...)` in `CMakeLists.txt`, update
`.github/RELEASE_NOTES.md` (it becomes the download page's text), merge to
`main`, wait for CI to go green, then push a `vX.Y.Z` tag: CI builds the
Windows and macOS zips (`bin/package.ps1`, `bin/package-mac.sh`) and publishes
the Release page once both platforms pass. After a version bump, delete
`build/Sublyte_artefacts/JuceLibraryCode/Sublyte_resources.rc` before a local
build, or the Windows file version keeps the old number.

## Toolchain

- `bin\toolchain.ps1` finds CMake and Visual Studio; every script dot-sources it.
- Write scripts and C++ with the file tool: Git Bash heredocs mangle
  backslashes. Give `git commit` messages with `-F file`.
- Docs-only commits carry `[skip ci]`, in the merge commit too.

## Larger work

A new system, harness, deploy, assets, metrics, a playtest, another developer:
`/dev-process` names the DevProc file that covers it.
