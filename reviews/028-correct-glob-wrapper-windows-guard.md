# Stage 028 (reviews/027 correction) — Preserve the Windows glob-wrapper path

Date: 2026-09-08

Status: corrective stage, changes requested by `reviews/027` applied. The
bare-metal build behavior from Stage 026 is unchanged (still stops at
`main/streams/userspace.c:1354`); the correction only widens two guards to
avoid regressing the Windows build, and cleans up patch-file whitespace.

## Result

`patches/012-exclude-glob-wrapper.patch` is corrected in place (same patch
number, no new patch added — this is a fix to an already-accepted-pending
patch, not a new porting change). With all twelve patches applied:

- The no-dirent, non-Windows bare-metal target still omits
  `main/streams/glob_wrapper.lo` from the generated Makefile and still has
  no `glob://` wrapper registration or reference — unchanged from Stage 026.
- `ext/standard/basic_functions.c` and `main/streams/php_stream_glob_wrapper.h`
  now guard with `#if defined(PHP_WIN32) || defined(HAVE_DIRENT_H)` and
  `#if defined(ZEND_WIN32) || defined(HAVE_DIRENT_H)` respectively, instead
  of a bare `#ifdef HAVE_DIRENT_H` — preserving the wrapper's declarations
  and registration on Windows, which compiles `glob_wrapper.c`
  unconditionally via `win32/build/config.w32` and never sets
  `HAVE_DIRENT_H`.
- The patch file now passes `git diff --check` (0 whitespace warnings; the
  prior version had 8, all "space before tab in indent" from unified-diff
  context lines whose underlying tab-indented source line followed the
  diff format's own leading-space marker).
- The official `scripts/build.sh php` path still stops at exactly the same
  place as before the correction: `main/streams/userspace.c:1354`'s
  `DT_UNKNOWN` usage.

## Starting point

`reviews/027-codex-review-glob-wrapper-exclusion.md` reviewed commit
`2300d9e` (Stage 026) and requested changes before accepting it: the P1
finding was that `ext/standard/basic_functions.c` and
`main/streams/php_stream_glob_wrapper.h` guarded with a bare `#ifdef
HAVE_DIRENT_H`, which is too narrow — it would also hide the glob wrapper
on Windows, a platform that compiles and references
`main/streams/glob_wrapper.c` (`win32/build/config.w32` lists it
unconditionally) without ever setting `HAVE_DIRENT_H` (Windows has its own
directory compatibility layer, not a Unix `dirent.h`-backed one). The
review also flagged that `git show --check 2300d9e` reported whitespace
defects in the patch payload itself.

## Investigation before correcting

Confirmed the exact scope of the regression by re-reading the two flagged
files' pre-correction guards and cross-referencing against
`main/streams/plain_wrapper.c`'s own upstream-authored boundary at line
1072 (`#if defined(ZEND_WIN32) || defined(HAVE_DIRENT_H)`), which already
correctly spans both Windows and has-dirent Unix for the directory-opener
function that references these exact declarations. This confirmed the
review's proposed direction (widen the two narrow guards to match this
existing, already-correct boundary) rather than inventing a new
target-specific macro.

Checked each flagged file's own established Windows-macro convention
before choosing which macro to add, per the review's explicit instruction
("If one file conventionally uses `ZEND_WIN32`, explain and use the
existing local convention rather than inventing a new target macro"):

- `ext/standard/basic_functions.c` uses `PHP_WIN32` exclusively (10
  occurrences, `grep -c` confirmed), never `ZEND_WIN32` — so its guard now
  reads `#if defined(PHP_WIN32) || defined(HAVE_DIRENT_H)`.
- `main/streams/php_stream_glob_wrapper.h` has no pre-existing Windows
  macro reference of its own (it is a small declarations-only header), but
  it is included solely by `main/php_streams.h`, and its declarations are
  the ones `plain_wrapper.c`'s `ZEND_WIN32`-based boundary directly
  references — so its guard now mirrors that exact boundary,
  `#if defined(ZEND_WIN32) || defined(HAVE_DIRENT_H)`, rather than using
  `PHP_WIN32` or a new macro.

Confirmed via `grep -rn "define ZEND_WIN32\|define PHP_WIN32"` across the
prepared tree that neither macro is defined by any header in this build —
both are compiler-flag-only defines set exclusively by PHP's own Windows
build tooling, so their absence/presence tracks together in practice; this
matches how upstream's own `plain_wrapper.c` already relies on them
independently in adjacent code without issue.

## Root cause of the regression

The first version of `patches/012-exclude-glob-wrapper.patch` copied the
`HAVE_DIRENT_H`-only guard style used for the Unix-specific
`ext/spl/config.m4` exclusion (`patches/010`) without accounting for the
fact that `ext/standard/basic_functions.c` and
`main/streams/php_stream_glob_wrapper.h` are shared, cross-platform files
that Windows also compiles — unlike `ext/spl/spl_directory.c`, which has
no Windows-specific exception (SPL's filesystem classes require real
directory enumeration on every platform, including Windows, and are
excluded identically everywhere `dirent.h`-style support is absent).
`main/streams/glob_wrapper.c` is different: Windows has its own directory
enumeration primitives and keeps the glob wrapper unconditionally, so a
Unix-only capability macro is the wrong test for the two shared files.

## Chosen change

Two-part correction to the same `patches/012-exclude-glob-wrapper.patch`
(replacing its prior content, not adding a new patch number):

1. **Guard widening** (the functional fix): changed
   `ext/standard/basic_functions.c`'s guard from `#ifdef HAVE_DIRENT_H` to
   `#if defined(PHP_WIN32) || defined(HAVE_DIRENT_H)`, and
   `main/streams/php_stream_glob_wrapper.h`'s guard from `#ifdef
   HAVE_DIRENT_H` to `#if defined(ZEND_WIN32) || defined(HAVE_DIRENT_H)`.
   `configure.ac`'s Unix-only shell-variable source list and
   `main/streams/plain_wrapper.c`'s no-dirent/non-Windows stub (both
   already correct per `reviews/027`'s own assessment) are unchanged.
2. **Whitespace cleanup**: regenerated all four file diffs in the patch
   with zero context lines (`diff -U0`) instead of the default three lines
   of context. A unified-diff context line is written as a single leading
   space (the diff format's own marker) immediately followed by the
   original source line; when that source line's own indentation starts
   with a tab (universal in this tab-indented C codebase), the resulting
   two-byte sequence is literally "space then tab" — which trips git's
   default `core.whitespace=blank-at-eol,space-before-tab,...` heuristic
   when the whole `.patch` file is committed as a new text blob and
   checked byte-for-byte, even though the diff is completely valid and the
   generated C source has no such defect itself. Dropping context lines
   removes every ` `+tab occurrence (all remaining lines start with `+` or
   `-`, never a bare space), which is sufficient since `scripts/apply-patches.sh`
   already invokes `patch --fuzz=0`, so context-line fuzzy matching was
   never relied upon in the first place — a zero-context hunk is exactly
   as reliable here as a three-line-context one.

No functional or behavioral change beyond the guard widening: the
bare-metal, no-dirent, non-Windows target's outcome is identical to
Stage 026.

## Disabled functionality / shim semantics

Unchanged from Stage 026 for the bare-metal target. Newly confirmed for
Windows: the `glob://` wrapper's declarations, registration, and compiled
object remain exactly as upstream PHP 8.5 ships them — no behavior change
on that platform, since `PHP_WIN32`/`ZEND_WIN32` are always defined there
regardless of `HAVE_DIRENT_H`.

## Patch dependencies

Same as Stage 026: none new. Complementary to `patches/003`, `005`, and
`010`; independent of `patches/001`, `002`, `004`, `006`–`009`, `011`.

## Before / after commands and exit codes

| Command | Before (first version, `2300d9e`) | After (this correction) |
|---|---|---|
| `git show --check 2300d9e` / `git diff --cached --check` on the patch file | 8 "space before tab in indent" warnings | 0 warnings, exit 0 |
| `docker compose run --rm builder ./scripts/apply-patches.sh` | 12 patches applied, exit 0 | 12 patches applied, exit 0 (unchanged) |
| `docker compose run --rm builder ./scripts/build.sh prepare-php` | exit 0 | exit 0 |
| `docker compose run --rm builder ./scripts/build.sh php` | exit 1, stopped at `main/streams/userspace.c:1354` | exit 1, stopped at the identical `main/streams/userspace.c:1354` (confirmed unchanged) |
| `make ext/standard/basic_functions.lo` | exit 0 (with the too-narrow guard) | exit 0 (with the corrected guard) |
| `grep -o 'main/streams/[a-zA-Z0-9_]*\.lo' Makefile \| sort -u` | 9 objects, `glob_wrapper.lo` absent | 9 objects, `glob_wrapper.lo` absent (unchanged) |

An intermediate attempt at this correction (widening the `configure.ac`
comment block without updating its hunk's line-count header) produced a
malformed patch that corrupted the generated `configure` script
(`syntax error near unexpected token ')'` at the point the truncated
`main/streams` source-list assignment collided with the following,
unrelated `PHP_ADD_SOURCES([/main], ...)` call). Caught immediately by
running the official `prepare-php` step after every patch-file edit,
before proceeding to `build.sh php` — consistent with this project's
practice of verifying via the real pipeline rather than by inspection
alone. Fixed by recomputing the hunk's old/new line counts to match its
actual (larger, corrected) content and re-verifying from a fresh
`apply-patches.sh` run.

`git -C php-src status --porcelain` is empty throughout.

## Remaining failure

Unchanged from Stage 026:

```
/work/build/php-src/main/streams/userspace.c: In function 'php_userstreamop_readdir':
/work/build/php-src/main/streams/userspace.c:1354:31: error: 'DT_UNKNOWN' undeclared (first use in this function); did you mean 'ZEND_STR_UNKNOWN'?
 1354 |                 ent->d_type = DT_UNKNOWN;
      |                               ^~~~~~~~~~
make: *** [Makefile:1589: main/streams/userspace.lo] Error 1
PHP library build failed. See logs/php-build.log for the first error.
PHP objects compiled: partial. PHP library linked: no.
```

Not addressed in this stage, per `reviews/027`'s explicit instruction not
to start the `main/streams/userspace.c` fix during this correction.

## Scope limits observed

Per `reviews/027`'s explicit prohibitions: no fallback `DT_*` constants, no
fake `struct dirent`, and no filesystem API were introduced;
`main/streams/xp_socket.c`, `Zend/zend_alloc.c`, and `Zend/zend_fibers.c`
were not modified; the ARM `int32_t`/`uint32_t` warnings were not
addressed; `main/streams/userspace.c` was not touched (its fix is
explicitly deferred to the next stage after this correction is accepted).

## Upgrade risk

Low, same basis as Stage 026 plus one additional, narrower assumption: the
corrected guards now also depend on `PHP_WIN32` and `ZEND_WIN32` continuing
to be defined together whenever PHP is built for Windows — the same
assumption `main/streams/plain_wrapper.c`'s own pre-existing boundary
already makes, so this patch introduces no new coupling beyond what
upstream PHP 8.5 already relies on in the adjacent, unmodified code.

## Next stage

Unchanged from Stage 026: `main/streams/userspace.c`'s `DT_UNKNOWN` usage
(the userland stream wrapper's `readdir` callback) is the next known,
independent, reachable cause on the real firmware build path, to be
addressed once this correction is reviewed and accepted.
