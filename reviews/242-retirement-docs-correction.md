# Stage 242: correct the two non-blocking documentation notes from reviews/239/241

## Scope and status

Documentation-only correction, per reviews/241's "Next direction": fix the
two non-blocking notes reviews/239 raised about the Stage 238 retirement
(`5151ce8`). No shell execution logic, compiler flags, patch hunks,
`patches/series`, `php-src`, or firmware code changed. Not combined with
any new firmware behavior change or further patch retirement, per
reviews/241's explicit instruction.

## Changes

1. **`patches/041-skip-embed-dl-function.patch`** (prose only, above the
   `--- a/sapi/embed/php_embed.c` diff marker — verified byte-identical
   below the marker, see Verification): corrected the historical
   explanation reviews/239 flagged. It previously said
   `php_module_startup()`'s additional-functions "skipped" path was
   "added by the now-retired patches/039". That is wrong: the
   `if (sapi_module.additional_functions) { ... }` conditional is
   pristine upstream PHP, not added by any MicroPHP patch — retired
   patches 039/040 only added an off-by-default diagnostic heap-report
   of whether that pre-existing branch was taken or skipped. The prose
   now says so explicitly and notes the skip behavior this patch relies
   on was never at risk from the retirement.
2. **`patches/retired/README.md`**: added two notes reviews/239
   requested:
   - A general caveat that a clean `patch` exit code during restoration
     is not sufficient proof of correct placement — the Stage 238
     finding (patch 039's silent misplacement when 032 alone was
     removed) is exactly a case where it wasn't. Restoring any retired
     patch now requires checking its markers/declarations actually land
     next to the real call sites, not just that `apply-patches.sh`
     exits 0.
   - A specific caveat that restoring `039-post-minit-heap-reports.patch`
     also requires reviewing (and likely rebasing) `patches/041`, since
     Stage 238 made 041 independent of 039's declaration; restoring 039
     as-is would leave two separate (harmless but redundant) `extern`
     declarations of the same `microphp_heap_report()` signature in
     `sapi/embed/php_embed.c`.
   - Also fixed a stale `reviews/238-...md` placeholder left over from
     the previous stage, filling in the real filename.

## Verification performed this stage

- `git diff -- patches/041-skip-embed-dl-function.patch` confirmed the
  edit is entirely above the `--- a/sapi/embed/php_embed.c` marker;
  explicitly diffed everything from that marker onward
  (`sed -n '/^--- a\//,$p'`) between `HEAD` and the working tree and
  confirmed it is **byte-identical** — the actual diff hunks (the real
  code change this patch applies) are untouched.
- `git diff --check`: exit 0, no new whitespace issues introduced by
  this stage (the pre-existing, already-documented space-before-tab note
  on this same file's hunk content, from Stage 238's own commit, is
  unrelated to this change and not touched here).
- `git status --short` showed only these two tracked files modified,
  nothing else, before staging.

## Scope limits observed

Only `patches/041-skip-embed-dl-function.patch`'s prose and
`patches/retired/README.md` changed. `patches/series`, every `.patch`
file's actual diff content, `php-src/`, `platform/`, and every build
script are untouched. No compile, link, or hardware claim is made by
this stage — none was needed for a documentation-only correction.

## Acceptance and handoff

- Both reviews/239 non-blocking notes addressed, each verified rather
  than reasserted (hunk-identity diff for patch 041; explicit text added
  for the README).
- `git diff --check` clean for this stage's own changes;
  `git status --porcelain` empty after commit.
- Per reviews/241: next step is planning Milestone 2's separate firmware
  resource for the PHP script. No further patch retirement or firmware
  change was started in this stage.
