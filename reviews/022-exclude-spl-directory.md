# Stage 022 (reviews/021 next stage) — Exclude spl_directory.c's filesystem classes

Date: 2026-09-08

Status: ready for user/reviewer inspection. `ext/spl/spl_directory.c` is
excluded and the real build advances well past it, then stops at a
different, already-known, out-of-scope cause. PHP library linking, Pico
firmware linking, and device execution all remain unverified.

## Result

Added `patches/010-exclude-spl-directory.patch`. With all ten accepted
patches applied:

- `ext/spl/spl_directory.lo` is **absent** from the generated Makefile;
  the other nine SPL objects (`php_spl.lo`, `spl_array.lo`, `spl_dllist.lo`,
  `spl_exceptions.lo`, `spl_fixedarray.lo`, `spl_functions.lo`,
  `spl_heap.lo`, `spl_iterators.lo`, `spl_observer.lo`) remain.
- `ext/spl/php_spl.c` compiles cleanly with no reference to any of the
  seven excluded class entries.
- Running the official `docker compose run --rm builder ./scripts/build.sh
  php` now advances **well past** SPL — compiling `ext/uri/uriparser` and
  much more of the tree — before stopping at `main/php_ini.c`'s
  `struct dirent` usage (already documented in
  `reviews/006-disable-dir-family.md`; explicitly out of scope for this
  stage per `reviews/021`).

## Starting point

`reviews/021-codex-review-compile-environment.md` accepted the Stage 020
compile-environment fix and directed this stage: exclude
`ext/spl/spl_directory.c`'s filesystem classes (`SplFileInfo`,
`DirectoryIterator`, `FilesystemIterator`, `RecursiveDirectoryIterator`,
`GlobIterator`, `SplFileObject`, `SplTempFileObject`) when `HAVE_DIRENT_H`
is unavailable, based on initial dependency inspection suggesting they
could be excluded as one unit.

## Investigation before patching

Per the task's explicit instruction ("read the complete SPL
source-registration and MINIT paths before editing"): confirmed
`ext/spl/config.m4` registers all ten SPL sources (including
`spl_directory.c`) in one `PHP_NEW_EXTENSION` call, and `php_spl.c`
`#include`s `spl_directory.h` and calls `PHP_MINIT(spl_directory)`
unconditionally inside `PHP_MINIT_FUNCTION(spl)`.

**Confirmed no other SPL source references the excluded classes**: grepped
every `ext/spl/*.c` and `*.h` file (excluding `spl_directory.c` itself) for
`spl_filesystem_object` and each of the seven `spl_ce_*` class-entry
globals `spl_directory.h` declares `extern`. Zero matches outside
`spl_directory.c`/`php_spl.c` — safe to exclude as one unit.

**Found a third reference point the initial inspection missed**: after
guarding the `#include` and the `PHP_MINIT` call, compiling `php_spl.c`
still failed — `spl_classes()` (the userland function listing every SPL
class name) uses a `SPL_LIST_CLASSES()` macro that invokes
`SPL_ADD_CLASS(ClassName, ...)` for all ~60 SPL classes, including all
seven excluded ones, via `spl_ce_ ## class_name` token-pasting. A literal
grep for `spl_ce_SplFileInfo` etc. does not find this (the identifier is
constructed by macro expansion, not written literally in the source),
which is why this required actually attempting the compile rather than
trusting the grep alone — matching this project's established discipline
of verifying reachability empirically, not by inspection alone.

## Root cause

Confirmed unchanged from `reviews/016`: `ext/spl/spl_directory.c` uses
`DIR`, `struct dirent`, `DT_DIR`, and `DT_REG` unconditionally, and this
target has no `dirent.h` (`HAVE_DIRENT_H` unset — confirmed absent from the
toolchain since `reviews/001`).

## Chosen change

`patches/010-exclude-spl-directory.patch`, two files:

- **`ext/spl/config.m4`**: builds the `PHP_NEW_EXTENSION` source list in a
  shell variable (`spl_sources`) and only appends `spl_directory.c` when
  `$ac_cv_header_dirent_h = yes`. This is the same autoconf cache variable
  the main `configure.ac`'s own `AC_CHECK_HEADERS([dirent.h ...])` already
  sets — confirmed available in time by inspecting the *generated*
  `configure` script's line numbers: the `dirent.h` check runs at line
  ~13188, `ext/spl/config.m4`'s `PHP_NEW_EXTENSION` source-list assembly at
  line ~68126, well after.
- **`ext/spl/php_spl.c`**:
  - `#include "spl_directory.h"` guarded behind `#ifdef HAVE_DIRENT_H`.
  - `PHP_MINIT(spl_directory)(INIT_FUNC_ARGS_PASSTHRU);` guarded the same
    way.
  - A new `SPL_ADD_DIR_CLASS(class_name, ...)` wrapper macro: forwards to
    the real `SPL_ADD_CLASS()` when `HAVE_DIRENT_H` is set, expands to
    nothing otherwise. The seven `SPL_ADD_CLASS(DirectoryIterator, ...)`-
    style lines inside `SPL_LIST_CLASSES()` for the excluded classes now
    route through it — chosen over duplicating the ~60-line
    `SPL_LIST_CLASSES()` macro into two full `#ifdef` branches, since a
    C preprocessor `#ifdef` cannot appear inside another macro's `#define`
    body; a small per-class wrapper keeps the diff to exactly the seven
    affected lines instead.

No `DT_DIR`/`DT_REG` fallback constants were added, and no fake
`struct dirent` was introduced — `spl_directory.c` itself is untouched and
simply never compiled on this target.

## Disabled functionality / shim semantics

`SplFileInfo`, `DirectoryIterator`, `FilesystemIterator`,
`RecursiveDirectoryIterator`, `GlobIterator`, `SplFileObject`, and
`SplTempFileObject` are not registered as PHP classes on this target.
`spl_classes()` (and any equivalent introspection) will not list them,
since `SPL_ADD_DIR_CLASS()` is a no-op in this configuration — this is
accurate reporting, not a fabricated success or a fake class entry. All
other SPL classes and functions (`ArrayObject`, `SplStack`, `SplQueue`,
`SplHeap` and its variants, `SplObjectStorage`, the non-filesystem
iterators, all SPL exceptions, `spl_autoload_register()`, etc.) are
unaffected and remain fully registered.

## Patch dependencies

None. Independent of `patches/001`–`009`.

## Before / after commands and exit codes

| Command | Before | After |
|---|---|---|
| `grep -o 'ext/spl/[a-zA-Z0-9_]*\.lo' Makefile` | includes `spl_directory.lo` (10 objects) | `spl_directory.lo` absent (9 objects) |
| `make ext/spl/php_spl.lo` | not previously attempted after this patch's first two guards alone — failed with 4 `spl_ce_*` undeclared errors from `SPL_LIST_CLASSES()` | exit 0, no errors |
| `make ext/spl/spl_array.lo` (and the other 7 non-directory SPL files) | — | all exit 0, confirmed no other unresolved reference |
| `docker compose run --rm builder ./scripts/apply-patches.sh` | 9 patches applied | 10 patches applied, exit 0 |
| `docker compose run --rm builder ./scripts/build.sh php` | exit 1, stopped at `ext/spl/spl_directory.c`'s `DT_DIR`/`DT_REG` | exit 1, now stops much later, at `main/php_ini.c`'s `struct dirent` usage (a different, already-known, out-of-scope cause) |

`git -C php-src status --porcelain` is empty before and after.

## Remaining failure

```
main/php_ini.c:661:70: error: invalid use of undefined type 'struct dirent'
main/php_ini.c:669:108: error: invalid use of undefined type 'struct dirent'
main/php_ini.c:671:125: error: invalid use of undefined type 'struct dirent'
make: *** [Makefile:1510: main/php_ini.lo] Error 1
PHP objects compiled: partial. PHP library linked: no.
```

This is the same cause already identified and documented in
`reviews/006-disable-dir-family.md` (the config-file-scan-directory feature
in `main/php_ini.c` dereferences `struct dirent` fields directly). Not
fixed here, per this stage's explicit scope limit (`main/php_ini.c` was on
the review's own do-not-modify list). Between SPL and `php_ini.c`, the
build compiled substantially more of the tree than any previous real
attempt reached, including all of `ext/uri/uriparser` — no new,
previously-unseen cause was found in that span.

## Scope limits observed

Per `reviews/021`'s explicit prohibitions: `main/php_ini.c`,
`main/streams/glob_wrapper.c`, `main/streams/userspace.c`, and
`main/streams/xp_socket.c` were not modified; `Zend/zend_alloc.c` and
`Zend/zend_fibers.c` were not modified; no fallback `DT_*` constants or
fake `struct dirent` were added; the SPL extension as a whole was not
removed, only its filesystem class family; no filesystem support was
added; no hardware was flashed.

## Upgrade risk

Low-to-moderate. `ext/spl/config.m4`'s reliance on
`$ac_cv_header_dirent_h` being set before this file runs is an ordering
assumption verified empirically against the *current* generated configure
script, not guaranteed by any documented contract between autoconf
extension-config files — a future PHP version that reorders when
`ext/spl/config.m4` is processed relative to the main header checks could
break this silently (the shell variable would simply be empty, and the
`if` would evaluate false, over-excluding `spl_directory.c` even where
`dirent.h` exists). The `SPL_ADD_DIR_CLASS()` wrapper depends on the exact
current set and spelling of the seven filesystem-only class names in
`SPL_LIST_CLASSES()`; a future PHP version adding an eighth filesystem
class there would need the same treatment, and this patch would fail to
apply cleanly if that macro's surrounding lines change, prompting
re-derivation rather than a silent partial exclusion.

## Next stage

`main/php_ini.c`'s `struct dirent` usage (config-file-scan-directory
feature) is the next known, independent, reachable cause on the real
firmware build path. `main/streams/glob_wrapper.c`, `main/streams/userspace.c`
(both `DT_UNKNOWN`), `main/streams/xp_socket.c` (sockets), and
`Zend/zend_alloc.c`/`Zend/zend_fibers.c` (`sys/mman.h`) remain open and
unattempted from this real path, though `reviews/007`'s survey already
found them independently reachable via the full-tree sweep.
