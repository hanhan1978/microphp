# Stage 235: correct the stale MICROPHP_DIAG_CFLAGS comment and the Stage 233 inventory

## Scope and status

Documentation/configuration-only correction stage, per reviews/234's
instruction to address its five findings on `reviews/233-patch-inventory.md`
in one stage. No shell execution logic, actual compiler flags, patches,
`patches/series`, `php-src`, or firmware code changed. No PHP rebuild or
hardware flash performed, per reviews/234's own instruction that none is
needed for this correction.

## Changes

1. **`scripts/build.sh`**: in the commented-out `# MICROPHP_DIAG_CFLAGS="..."`
   reference line, removed exactly two tokens —
   `-DMICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS=1` and
   `-DMICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS=1` — the two flags Stage 213
   dropped from the quiet build lineage; every other token and its order is
   unchanged. Added one short comment noting why, immediately below the
   corrected line, pointing at reviews/212-213 and naming where the two
   flags remain available (`Zend/zend.c`, `Zend/zend_execute_API.c`).
2. **`reviews/233-patch-inventory.md`**: amended for reviews/234's five
   findings:
   - §3's macro count corrected from "38 distinct macros" to "37 feature
     macros in patches (38 names matched by the regex, one of which,
     `MICROPHP_DIAG_CFLAGS`, is the build-environment variable name, never
     used in a C `#if`/`#ifdef`) + 1 platform-only = 38 feature macros
     total, 33 enabled / 5 excluded"; the "one new macro per patch from 023
     onward" claim now calls out 024 (adds two) alongside the existing 040
     exception.
   - §2/entry 023 and the Group C intro corrected: patch 023 has
     unconditional `microphp_heap_report()` calls and an unconditional
     phase-label rename outside its `#ifdef` guard (verified by reading the
     patch body), so it is not byte-identical when its flag is unset; the
     "off by default ⇒ byte-identical" claim is no longer stated as an
     inventory-wide guarantee.
   - §2/entries 050 and 051 corrected: verified from the patch source that
     the `#if defined(TINY_*) / #elif defined(SMALL_*) / #else` chain lets
     the `TINY_*` branch win unconditionally whenever it is defined,
     independent of the paired `SMALL_*` flag's state — the older flags are
     not semantic prerequisites, though removing them from the build
     profile is still an unvalidated change for its own future stage.
   - §3 now lists the exact 33 `-DMICROPHP_DIAG_*` names read directly from
     the retained `build/platform/compile_commands.json`'s `main_php.c`
     entry, with the adjacent `build/platform/microphp.uf2`'s on-disk
     SHA-256 cited as still matching the flashed known-good artifact.
   - §5's verification method no longer requires a fresh rebuild's UF2 hash
     to equal `efd419a2...` as a pass/fail gate for a comment-only edit;
     it now specifies diffing the corrected flag set against the saved
     `compile_commands.json`, `bash -n`, and `git diff --check` instead, and
     is marked as implemented by this stage.

## Verification performed this stage

- **Flag-set comparison (no rebuild needed):** extracted the 33
  `-DMICROPHP_DIAG_*=1` definitions from the already-retained
  `build/platform/compile_commands.json`'s `main_php.c` entry (same build
  artifact reviews/234 cited), and diffed that set against the corrected
  comment line's macros. Identical, 33 == 33, zero differences.
- **Syntax:** `bash -n scripts/build.sh` → exits 0, no output.
- **Whitespace:** `git diff --check` → no output (clean).
- **Diff scope:** `git diff -- scripts/build.sh` shows only the one comment
  line changed (two tokens removed) plus one new 5-line comment added
  immediately below it; no other line in the file differs. `git diff
  --stat` for the full change: `reviews/233-patch-inventory.md` and
  `scripts/build.sh` only.
- **No behavior change:** the edited line is itself a shell comment
  (`#`-prefixed); `MICROPHP_DIAG_CFLAGS` is still read from the environment
  at line ~77 (`: "${MICROPHP_DIAG_CFLAGS:=}"`) exactly as before — this
  stage did not touch that logic, the `CFLAGS`/`LDFLAGS` assembly, or any
  `.patch`/`php-src`/firmware file. `git status --short` showed only these
  two tracked files modified, nothing else, before staging.

## Scope limits observed

Only `scripts/build.sh` (one comment block) and
`reviews/233-patch-inventory.md` (text corrections) changed. `patches/`,
`patches/series`, `php-src/`, `platform/`, and every other build script are
untouched. No compile, link, or hardware claim is made by this stage.

## Acceptance and handoff

- All five reviews/234 findings addressed as instructed, each verified
  against the actual patch sources or the retained build artifacts rather
  than reasserted.
- `bash -n scripts/build.sh` passed, `git diff --check` is clean, and the
  diff's scope is comment-only, as recorded above.
- `git status --porcelain` is empty after this stage's commit.
- Per reviews/234: one actual diagnostic-patch cleanup (e.g. the candidates
  noted in reviews/233-patch-inventory.md §5, or any other patch) remains
  a separate, build/hardware-validated stage — not bundled here. Stopping
  for Codex/user review.
