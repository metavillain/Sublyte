---
name: project-bootstrap
description: Stand up a new project on DevProc, or adopt DevProc into an existing one - documents, CLAUDE.md, the load check, CI, first push.
---

# Bootstrap a project

Order and reasoning: `$env:DEVPROC/process/08-bootstrap.md`. **Build no product
features during bootstrap**: they need `docs/rules.md`, which is still empty.

1. **Install.** It never overwrites; on an existing project run it with
   `-WhatIf` first and show the owner what it would write.
   `powershell -ExecutionPolicy Bypass -File $env:DEVPROC\install.ps1 -Target "<path>"`
   `-WithHarnessTemplates` adds the `bin/` script patterns as `.template` files.
2. **Ask the owner for the premise only**, one paragraph, into `docs/design.md`.
   Asking for the full design produces invention.
3. **Fill in `CLAUDE.md`.** Every `{{PLACEHOLDER}}` is a decision: ask about the
   ones you cannot answer. Delete what does not apply; every line is loaded in
   every session.
4. **Substrate, in this order:**
   - a toolchain resolver in `bin/`: override variable, then `PATH`, then the
     package manager's location, then fail with install steps;
   - the whole-project load check and its wrapper (`TESTS.md` #1);
   - `.gitignore` before the first commit: build output, caches, and anything
     that accumulates secrets;
   - CI on a different OS than yours, running the load check;
   - remote created, pushed, CI green.
5. **Week one, only what the project needs:** safe persistence (temp file then
   swap, version guard, corruption tests); the platform seam as one no-op file;
   networking with its multi-process test the same day; seeded, deterministic
   generation; a state machine fed a time delta, never a clock.

A system is done when it has its harness, its `bin/` wrapper, its CI step, its
row in the `CLAUDE.md` checklist, and its `roadmap.md` paragraph.

**Don't** install a platform SDK (defer it with written triggers), write content
beyond labelled placeholders, or name things after a premise that is a paragraph
old: the names outlive the premise.
