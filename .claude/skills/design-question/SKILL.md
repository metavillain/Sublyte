---
name: design-question
description: Use when building something would mean deciding what the product is or does (behaviour, rules, wording, limits) and docs/rules.md does not settle it. Frames the question for the owner and records the answer as SETTLED.
---

# Asking a design question

**The owner authors intent; you build substrate.** When building means deciding
what the product *is*, stop. A blocked task is cheap; a guess gets built on
before anyone notices it was a guess. Reasoning:
`$env:DEVPROC/process/01-authority.md`.

## Before asking

- **Is it a real fork?** If both answers produce the same code, pick one, say
  which, and move on.
- **Is it already answered?** Check `docs/rules.md` and closed `OpenQuestion`
  issues. A second answer to a settled question is worse than none.
- **Do the work the answer doesn't gate first**, then ask about otherwise
  finished work. An owner answering one question about finished work is
  deciding; answering five up front is guessing.
- **Is the question's premise true?** If it cites "the doc says…", open the
  source and check. A question and a code comment that agree are often one
  source quoted twice. A false premise, once answered, becomes the design.

## Framing

- **One decision per option.** An option containing "and" or a dash is probably
  two questions, and answering it corrupts the record of the other one. This is
  the rule that has actually been broken.
- **Say what depends on it**: what it blocks, and what is already built assuming
  one answer.
- **Two to four real options with their consequences**, your recommendation
  first, with why. The owner can overrule a recommendation faster than they can
  weigh a neutral list.
- **If you think the request hurts the product, say so once**, then build what
  is decided without re-litigating.
- **Use the owner's words**, not implementation terms.

## Recording the answer

An answer that lives only in the transcript is lost at the next compaction.

1. **`docs/rules.md`**: a section marked **SETTLED** and dated, in the owner's
   terms, with the consequences that fall out of it.
2. **Mark stand-ins.** Placeholder numbers say they will be replaced, not tuned.
   Edges you chose in code say **decided in code**, so they are cheap to overrule.
3. **Write near misses beside the decision**: a badly framed question that
   nearly reversed it is what gets it re-litigated next time.
4. **`docs/design.md`**: move the question to answered, or to **retired** with
   what retired it. Close the issue saying what answered it.

Then build. Stop → ask → record → build.
