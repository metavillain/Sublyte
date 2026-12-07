---
name: dev-process
description: Index to DevProc's rules for larger work in a DevProc project - a new system, a test harness or CI, a deploy or data migration, assets, metrics, a playtest, a second developer or machine. Names the one process file to read. Not needed for small edits; the project's CLAUDE.md carries the everyday rules.
---

# DevProc: which rules apply

The everyday rules are in the project's `CLAUDE.md`: don't invent design, build
only what was asked, verify before "done", report and stop. For larger work,
read the one file below that covers it. Paths are relative to `$env:DEVPROC`;
a bare `NN-name.md` is in its `process/` folder. Each process file opens with
its **Rules**, within its first 30 lines; the reasoning follows. Read the
rules; read on only to justify, bend or change one.

## The loop (`09-session-loop.md`)

Orient (`CLAUDE.md`, `docs/rules.md`, `docs/future.md`, open questions) → say
what you will build and what you **won't** → build one system → run what
`CLAUDE.md` maps to what you touched, and quote it → commit only when asked →
report what works now, decisions worth surfacing, what was left out and why,
and the next gate. Then stop.

## Doing this → read this

| Work | Read | The rule most often missed |
| --- | --- | --- |
| Something the docs don't settle | `/design-question` (`01-authority.md`) | Ask; never fill a gap with a sensible default |
| A new system | `03-seams.md`, `05-invariants.md` | Seams, not half-features; an id in user data is permanent |
| A test, harness or CI step | `04-verification.md`, `TESTS.md`, `lessons/testing-traps.md` | Prove each check can fail; read the output, not the exit code |
| Recording decisions, issues, doc indexes | `06-tracking.md` | Don't close what you can't verify; never copy a number into a second place |
| A store, SDK or hosting platform | `07-platform-seam.md` | Runs complete with no platform; measure host facts from the host |
| A new project, or adopting DevProc | `/project-bootstrap` (`08-bootstrap.md`) | Documents before code; CI on a second OS while it is cheap |
| Commits, branches, conflicts, CI | `10-git-and-ci.md` | Keep both sides of a `rules.md` conflict; never `reset --hard` a refused pull |
| Another machine, or a retired skill | `11-machines.md` | No absolute paths, in scripts or docs; pin the toolchain |
| Counting what users do | `12-metrics.md` | Both writers check the registry |
| A second developer | `13-collaboration.md` | Design authority does not distribute; never PR an assumed answer |
| A playtest, or reversing a decision | `14-playtest.md` | When reversing, record why the old reasoning failed, not just the new answer |
| Art, audio, models | `15-assets.md` | Contract before assets; decide LFS before the first large binary |
| An app that needs restarting | `16-restarts.md` | Script it in `RebootScripts/`; ask before its first run |
| A deploy or migration on live data | `17-live-data.md` | Back up what restores the service; rehearse on a copy; verify from outside |
| Working on the owner's machine | `lessons/the-owners-machine.md` | One announced admin prompt at a time; the owner types secrets |
| A specific tool | `tools/<tool>.md` (index: `tools/README.md`) | Read it before setting the tool up, not after it misbehaves |

## Reading the long files

`TESTS.md`, `lessons/testing-traps.md`, `tools/powershell.md` and
`process/04-verification.md` and `06-tracking.md` are long. List their headings
first (`grep -n '^## ' <file>`) and read only the sections that match the work.

## Writing back

A lesson that would still be true on another project, in another language, goes
back into DevProc: the rule into the file that covers it, with the failure behind
it beside the rule, plus a short `CHANGELOG.md` entry, on a branch, as a PR.
