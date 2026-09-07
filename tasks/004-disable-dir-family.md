# Stage 004 (tasks): Disable the DIR/opendir/readdir/closedir family

Review reviews/004-php-compile-first-pass.md and
reviews/005-disable-network-core.md before starting. Work only on this stage.

## Starting point

`Zend/zend_virtual_cwd.h`'s `virtual_opendir()` declaration was already
guarded in stage 004 (`patches/003-zend-virtual-cwd-optional-dirent.patch`),
which is why `Zend/zend.c` and `main/network.c` now compile. That patch
deliberately left the following untouched, each with its own not-yet-reached
`DIR`-related compile error (confirmed by direct code inspection, not yet by
compiling each file):

- `Zend/zend_virtual_cwd.c` — implements `virtual_opendir()` itself
  (`DIR *opendir(const char *name);` forward decl, `DIR *retval;`, unconditional
  `opendir()` call), around line 1633-1648.
- `main/streams/plain_wrapper.c` — the plain-files directory stream wrapper
  (`php_plain_files_dirstream_read/close/rewind`, `php_plain_files_dir_opener`),
  using `DIR *`, `struct dirent *`, `readdir()`, `closedir()`, `rewinddir()`
  directly, around lines 1064-1146. Calls `VCWD_OPENDIR`/`virtual_opendir`.
- `main/php_glob.c` — PHP's bundled `glob()` implementation
  (`static DIR *g_opendir(...)`, `DIR *dirp;`), lines ~222, 775, 1062.
- `main/php_scandir.c` — `scandir()` implementation (`DIR *dirp = NULL;`),
  line ~54.

All four are reachable from mandatory core / `ext/standard` (not disabled by
`--disable-all`), per the caller survey in reviews/004. This target's newlib
has no `dirent.h` (`HAVE_DIRENT_H` unset, confirmed in stage 001's configure
log) — directory listing is a genuine gap here, not a build misconfiguration,
and is out of scope until Milestone 3 (filesystem support, PLAN.md).

## Objective

Get these four files compiling without inventing working directory-listing
behavior. Follow the same discipline as `patches/004-disable-network-core.patch`:
use the *empirical* method (apply a minimal fix, compile, read the actual
error list) rather than guessing scope from reading the source, since stage
005 found that static reading over-estimated what actually needed disabling.
Every disabled function must fail explicitly with its own normal
error-return value (NULL, -1, 0, as appropriate) — never a silent success.
Resolve at most one file's worth of cause per patch if the four turn out to
be independent; combine them into one patch only if they turn out to share a
single real root cause (e.g. all blocked by the same missing declaration).
Do not attempt any other independent failure in this run.

## Procedure

1. Read PLAN.md, AGENTS.md, PORTING.md, this file, and the two reviews above.
   Inspect `git status` and `git diff`.
2. Reconfirm the baseline: `docker compose run --rm builder ./scripts/build.sh
   prepare-php` exits 0; `make Zend/zend.lo` and `make main/network.lo` both
   still exit 0.
3. Attempt to compile each of the four files individually (e.g.
   `make Zend/zend_virtual_cwd.lo`, `make main/streams/plain_wrapper.lo`,
   `make main/php_glob.lo`, `make main/php_scandir.lo`) to get the real,
   complete error list for each — do not assume the errors are limited to
   what stage 004's read-through found.
4. For each file, guard only the code that the compiler actually flags,
   using the narrowest reasonable scope (a single declaration, a single
   function body) — matching the precedent in patches/003 and patches/004.
   Reuse `HAVE_DIRENT_H` (already correctly reflects reality on this target)
   as the guard condition rather than inventing a new one, unless evidence
   shows it doesn't cover a specific case.
5. `Zend/zend_virtual_cwd.c`'s `virtual_opendir()` implementation should
   become a stub returning `NULL` (matching real `opendir()`'s own failure
   contract) when `DIR` is unavailable, mirroring the disabled-network
   function style from patches/004. `main/streams/plain_wrapper.c`'s
   dirstream open/read/close/rewind should fail the same way — check whether
   `VCWD_OPENDIR` already returning NULL is sufficient by itself (the dir
   opener may already handle a NULL result gracefully; verify before adding
   more guards than needed). `main/php_glob.c` and `main/php_scandir.c` need
   their own individual investigation — do not assume they mirror
   `plain_wrapper.c`'s shape.
6. Recreate `build/php-src` via `scripts/apply-patches.sh` after each patch
   and rerun the same compile command(s) to confirm, or reproduce the next
   independent failure exactly and stop there if a cause cannot be fully
   resolved in this pass.
7. Record the result in `reviews/006-disable-dir-family.md` (or the next free
   review number) and update `PORTING.md`'s Current state, per the recording
   format there.
8. Commit only verified work and the review record(s), report the SHA(s),
   then STOP.

## Acceptance

`Zend/zend_virtual_cwd.c`, `main/streams/plain_wrapper.c`, `main/php_glob.c`,
and `main/php_scandir.c` compile (each corresponding `make *.lo` target exits
0) without any invented working directory-listing behavior — every disabled
path documented and confirmed to fail explicitly if reached. It is acceptable
to resolve fewer than all four files if a genuinely independent, unexpected
cause appears partway through — state it plainly rather than forcing a fix.
This does not count as full PHP compilation, linking, or actual-device
execution success. If no cause can be resolved, report the evidence and stop
without a success claim.
