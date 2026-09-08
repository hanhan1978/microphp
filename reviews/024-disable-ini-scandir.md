# Stage 024 (reviews/023 next stage) — Disable INI directory scanning without dirent.h

Date: 2026-09-08

Status: ready for user/reviewer inspection. `main/php_ini.c`'s config-scan-directory
block is compiled out on this target and the real build advances past it, then
stops at a different, already-known, out-of-scope cause. PHP library linking,
Pico firmware linking, and device execution all remain unverified.

## Result

Added `patches/011-disable-ini-scandir.patch`. With all eleven accepted patches
applied:

- `main/php_ini.c` compiles cleanly (zero warnings) both in isolation
  (`make main/php_ini.lo`) and from a completely fresh official pipeline run
  (`scripts/build.sh prepare-php` followed by `make main/php_ini.lo`).
- Running the official `docker compose run --rm builder ./scripts/build.sh
  php` now advances **past** `main/php_ini.c` — before stopping at
  `main/streams/glob_wrapper.c`'s `DT_UNKNOWN` usage, a different,
  already-known, out-of-scope cause (documented as one of the six remaining
  causes since `reviews/022`).

## Starting point

`reviews/023-codex-review-spl-filesystem-exclusion.md` accepted the Stage 022
SPL filesystem exclusion and directed this stage: read the complete
initialization and shutdown use of `php_ini_scanned_path`,
`php_ini_scanned_files`, `php_ini_opened_path`, and `sapi_module.ini_entries`
inside `php_init_config()`, then add a compile-time `HAVE_DIRENT_H` guard
around only the `struct dirent`-dependent scan-directory block, leaving scan
state accurately empty/null in the no-dirent branch and preserving the
configuration hash init, explicit SAPI ini path, normal single php.ini
lookup, `sapi_module.ini_entries` parsing, and shutdown cleanup.

## Investigation before patching

Read the complete `php_init_config()` function (lines 408–723 of the
pristine `main/php_ini.c`, ~9600 lines total) to confirm the struct-dirent-
dependent scan-directory block is cleanly delimited: it starts at the
"Scan and parse any .ini files found in scan path if path not empty."
comment and ends immediately before the `sapi_module.ini_entries` handling,
with no dirent-dependent state read or written outside that span.

Confirmed `php_ini_scanned_path_len` is computed unconditionally just
before the block (`strlen(php_ini_scanned_path)`), so guarding only the
block below it would leave the length variable set-but-unused on the
no-dirent branch — anticipated and handled in the same edit (see Errors
below) rather than discovered as a separate defect.

Confirmed `HAVE_DIRENT_H` is the correct, already-available macro to guard
on: it comes from the same `AC_CHECK_HEADERS([dirent.h ...])` call in
`configure.ac` whose cache variable (`$ac_cv_header_dirent_h`) Stage 022
already confirmed is set early enough for extension `config.m4` files to
read — `main/php_ini.c` is compiled even later in the pipeline, so the
macro is unconditionally defined (or not) by the time this file builds.

## Root cause

`php_init_config()`'s scan-directory block (`main/php_ini.c`, originally
around line 630 in the previous pristine numbering, confirmed still at the
same logical position) calls `php_scandir()` and then dereferences
`namelist[i]->d_name` — a `struct dirent` field — unconditionally whenever
`php_ini_scanned_path_len` is nonzero. This target has no `dirent.h`
(`HAVE_DIRENT_H` unset, confirmed absent from the toolchain since
`reviews/001`), so `struct dirent` has no definition and any use of it is a
compile error, previously blocking `main/php_ini.c` (documented since
`reviews/006-disable-dir-family.md`, then still blocking after Stage 022
excluded SPL's directory classes).

## Chosen change

`patches/011-disable-ini-scandir.patch`, one file, `main/php_ini.c`:

- Wrapped exactly the scan-directory block (`if
  (!sapi_module.php_ini_ignore && php_ini_scanned_path_len) { ... struct
  dirent **namelist ... } else { php_ini_scanned_path = NULL; }`) in
  `#ifdef HAVE_DIRENT_H` / `#else` / `#endif`.
- In the `#else` branch: `php_ini_scanned_path = NULL;` (the same
  assignment the original `else` arm already made for the empty-path case),
  plus `(void) php_ini_scanned_path_len;` to silence the resulting
  set-but-unused warning, since the length is still computed unconditionally
  above the guard and is now genuinely unused on this branch.
- Nothing else in `php_init_config()` was touched: configuration hash
  init, the explicit SAPI ini path override, the normal single
  `php.ini`/`php-<sapi>.ini` open-and-parse path (uses `VCWD_STAT`/
  `VCWD_FOPEN`, not `dirent`), and the `sapi_module.ini_entries` parsing
  block immediately after remain exactly as upstream wrote them.

No fake `struct dirent`, no `DT_*` fallback constants, and no stub
`php_scandir()` were introduced.

## Disabled functionality / shim semantics

The `PHP_INI_SCAN_DIR`/`--with-config-file-scan-dir` directory-scanning
feature (loading multiple `*.ini` files from a directory, e.g. Debian-style
`conf.d/`) is compiled out on this target. `php_ini_scanned_path` is always
`NULL` and `php_ini_scanned_files` is never populated — this is accurate,
observable state, not a fabricated empty-but-successful scan. This was
already unreachable at runtime regardless of platform, since
`PHP_CONFIG_FILE_SCAN_DIR` defaults to an empty string and this target has
no environment (`getenv("PHP_INI_SCAN_DIR")` finds nothing) — the guard is
a compile-time fix with zero behavioral change. The single-file `php.ini`
lookup and `sapi_module.ini_entries` (how `sapi/embed`'s hardcoded INI
string gets applied) are both fully preserved and unaffected.

## Patch dependencies

None. Independent of `patches/001`–`010`.

## Before / after commands and exit codes

| Command | Before | After |
|---|---|---|
| `make main/php_ini.lo` (in isolation) | fails: `invalid use of undefined type 'struct dirent'` (3 occurrences) | exit 0, zero warnings |
| `scripts/build.sh prepare-php` then `make main/php_ini.lo` (fresh pipeline) | not previously reachable in this exact sequence | exit 0, zero warnings, confirmed twice |
| `docker compose run --rm builder ./scripts/apply-patches.sh` | 10 patches applied | 11 patches applied, exit 0 |
| `docker compose run --rm builder ./scripts/build.sh php` | exit 1, stopped at `main/php_ini.c`'s `struct dirent` usage | exit 1, now stops later, at `main/streams/glob_wrapper.c`'s `DT_UNKNOWN` usage (a different, already-known, out-of-scope cause) |

`git -C php-src status --porcelain` is empty before and after (confirmed
against the top-level `php-src` submodule, not the ephemeral
`build/php-src` working copy the Docker pipeline compiles from).

## Remaining failure

```
/work/build/php-src/main/streams/glob_wrapper.c: In function 'php_glob_stream_read':
/work/build/php-src/main/streams/glob_wrapper.c:139:39: error: 'DT_UNKNOWN' undeclared (first use in this function); did you mean 'ZEND_STR_UNKNOWN'?
  139 |                         ent->d_type = DT_UNKNOWN;
      |                                       ^~~~~~~~~~
make: *** [Makefile:1574: main/streams/glob_wrapper.lo] Error 1
PHP library build failed. See logs/php-build.log for the first error.
PHP objects compiled: partial. PHP library linked: no.
```

This is one of the already-known, independently reachable causes documented
since `reviews/007`'s full-tree survey and restated in Stage 022's remaining
list (`main/streams/glob_wrapper.c`, `main/streams/userspace.c` — both
`DT_UNKNOWN`; `main/streams/xp_socket.c` — sockets;
`Zend/zend_alloc.c`/`Zend/zend_fibers.c` — `sys/mman.h`). Not fixed here,
per this stage's explicit scope limit (`main/streams/glob_wrapper.c` was on
`reviews/023`'s own do-not-modify list). Between the Stage 022 stopping
point and this one, the build compiled `main/php_ini.c`,
`main/php_ini_builder.c`, `main/php_glob.c`, `main/php_scandir.c`,
`main/php_syslog.c`, `main/SAPI.c`, `main/main.c`, `main/network.c`,
`main/output.c`, `main/streams/cast.c`, `main/streams/filter.c`, and more —
no new, previously-unseen cause was found in that span. (`main/main.c`
showed one pre-existing, unrelated warning — `unused variable 'facility'`
in `OnSetFacility` — not touched, out of scope.)

## Scope limits observed

Per `reviews/023`'s explicit prohibitions: `main/php_ini.c` was not removed
from the build; PHP config parsing as a whole was not disabled (single
php.ini lookup and `sapi_module.ini_entries` both untouched); no fake
`struct dirent`/`DT_*` constants were added; `main/streams/glob_wrapper.c`,
`main/streams/userspace.c`, `main/streams/xp_socket.c`, `Zend/zend_alloc.c`,
and `Zend/zend_fibers.c` were not modified; the pre-existing `int32_t`/
`uint32_t` warnings were not addressed; no filesystem support or flash
hardware was added.

## Upgrade risk

Low. `HAVE_DIRENT_H` is the same standard autoconf macro already used as
the guard basis for `patches/003`, `patches/005`, and `patches/010` — no
new assumption about macro availability or evaluation order was introduced.
The guarded block's boundaries (start comment, end at `sapi_module
.ini_entries`) are a stable, well-commented structural landmark in
`main/php_ini.c` unlikely to shift silently across PHP versions; if it does
move, the patch will fail to apply cleanly (visible immediately) rather
than silently mis-guarding a different block.

## Next stage

`main/streams/glob_wrapper.c`'s `DT_UNKNOWN` usage (used to report unknown
directory-entry types via the glob stream wrapper) is the next known,
independent, reachable cause on the real firmware build path.
`main/streams/userspace.c` (also `DT_UNKNOWN`), `main/streams/xp_socket.c`
(sockets), and `Zend/zend_alloc.c`/`Zend/zend_fibers.c` (`sys/mman.h`)
remain open and unattempted from this real path.
