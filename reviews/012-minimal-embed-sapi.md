# Stage 012 (tasks/006) — Switch to the minimal embed SAPI build target

Date: 2026-09-07

Status: ready for user/reviewer inspection. Reconfiguration only — no new
compile causes fixed in this stage, per reviews/011's explicit instruction.
Full compilation, linking, initialization, execution, and on-device success
all remain unverified.

## Result

`scripts/build.sh prepare-php` now configures PHP with
`--enable-embed=static --disable-cli --disable-cgi --disable-phpdbg`
alongside the existing flags. Confirmed via the official pipeline:

- `PHP_SAPI = embed`, `PHP_BINARIES = ` (empty) — a static `libphp.a` is
  the build target, not standalone executables.
- All eight previously accepted patches still apply cleanly
  (`scripts/apply-patches.sh` exit 0).
- Every file previously confirmed compiling still compiles cleanly under
  this configuration (`Zend/zend.lo`, `Zend/zend_virtual_cwd.lo`,
  `main/network.lo`, the DIR family, the sockets-sweep files, the
  int32-affected files, the syslog-affected files — 19 files spot-checked
  directly).
- A fresh full-tree `make -k -j1` survey now shows **9 failing targets**,
  down from 41 in `reviews/007-full-make-survey.md`.

## Starting point

`reviews/011-codex-direction-review.md` found that `prepare-php` was
configuring PHP with no SAPI selection, defaulting to building CLI, CGI,
and phpdbg standalone binaries — none of which will ever ship in Pico
firmware. The review's concern: continuing to chase `make -k` failures
across that whole surface risks spending effort on code that will never be
linked into the actual firmware, and directed that the next stage be a
reconfiguration to a minimal embed-style target instead of further
CLI/CGI/phpdbg/FastCGI/OPcache fixes.

## Method

Before changing the official script, a manual `./configure` invocation
with `--enable-embed=static --disable-cli --disable-cgi --disable-phpdbg`
added was run directly to inspect the resulting `Makefile` before committing
to the change. This confirmed the SAPI/binary shape changed as expected and
that already-fixed files remained in `PHP_GLOBAL_OBJS`, before updating
`scripts/build.sh` itself.

## Chosen change

`scripts/build.sh`'s `prepare-php` stage: added
`--enable-embed=static --disable-cli --disable-cgi --disable-phpdbg` to the
`./configure` invocation. No other flags changed;
`CC`/`CXX`/`CFLAGS`/`LDFLAGS` and `--disable-all --without-libxml` are
unchanged.

## What left the object list, and what didn't

**Gone entirely** (no longer compiled, confirmed by their absence from the
new failure list and from `PHP_GLOBAL_OBJS`): `sapi/cli/*.c`,
`sapi/cgi/cgi_main.c`, `main/fastcgi.c`, `sapi/phpdbg/*.c`. These were never
touched by any accepted patch, so nothing is lost by their removal — the
FastCGI/socket-stream subsystem deferred in reviews/008
(`main/fastcgi.c`, `sapi/cgi/cgi_main.c`) no longer needs its own future
stage at all, since it is now confirmed unreachable from this build target.

**Still present, still relevant** (confirmed via `PHP_GLOBAL_OBJS` and by
recompiling directly): everything patches/004 (`main/network.c`), 005 (DIR
family: `Zend/zend_virtual_cwd.c`, `main/streams/plain_wrapper.c`,
`main/php_glob.c`, `main/php_scandir.c`/`.h`), 006 (sockets sweep:
`ext/standard/dns.c`/`net.c`/`file.c`/`ftp_fopen_wrapper.c`/
`http_fopen_wrapper.c`/`proc_open.c`, `main/fopen_wrappers.c`,
`main/php_open_temporary_file.c`), 007 (`ext/date/lib/timelib.h`), and 008
(`main/php_syslog.h`/`.c`, `ext/standard/basic_functions.c`/
`basic_functions_arginfo.h`) touched. **None of patches/004–008 was wasted
effort** — the concern in reviews/011 was specifically about *further*
CLI/CGI/phpdbg/FastCGI work, not the work already done.

**Still present, still an open cause**: `main/streams/xp_socket.c` (deferred
in reviews/008 as too large for that stage — still needed, since it's part
of core `main/streams`, not SAPI-specific) and `ext/opcache/*` (present in
`PHP_GLOBAL_OBJS` despite no visible `--enable-opcache`/`--disable-opcache`
configure flag — it appears to be unconditionally bundled regardless of
SAPI selection or `--disable-all`; not investigated further in this stage,
per reviews/011's prohibition on new opcache-related fixes without first
confirming it belongs in the minimal object list at all — see "Next stage").

## Updated failure survey

```
docker compose run --rm builder sh -c "cd build/php-src && make -k -j1"
```

9 failing targets (down from 41):

| Target | Category (per reviews/007) |
|---|---|
| `ext/opcache/ZendAccelerator.lo` | `sys/mman.h` |
| `Zend/zend_alloc.lo` | `sys/mman.h` |
| `Zend/zend_fibers.lo` | `sys/mman.h` |
| `ext/pcre/pcre2lib/pcre2_jit_compile.lo` | `sys/mman.h` |
| `ext/spl/spl_directory.lo` | `DIR`/`dirent` remnants |
| `main/php_ini.lo` | `DIR`/`dirent` remnants (reviews/006) |
| `main/streams/glob_wrapper.lo` | `DIR`/`dirent` remnants |
| `main/streams/userspace.lo` | `DIR`/`dirent` remnants |
| `main/streams/xp_socket.lo` | BSD sockets (deferred, reviews/008) |

All nine map to the three categories already known from reviews/007 and
reviews/008. No new, previously-unseen cause appeared.

## Before / after commands and exit codes

| Command | Before | After |
|---|---|---|
| `docker compose run --rm builder ./scripts/build.sh prepare-php` | exit 0, `PHP_SAPI = none`, `PHP_BINARIES = cli phpdbg cgi` | exit 0, `PHP_SAPI = embed`, `PHP_BINARIES = ` (empty) |
| `docker compose run --rm builder ./scripts/apply-patches.sh` | 8 patches applied | 8 patches applied, exit 0 (unchanged) |
| Full-tree `make -k -j1` failing target count | 41 | 9 |

`git -C php-src status --porcelain` is empty before and after.

## Disabled functionality / shim semantics

None. This stage changed configure flags only — no source code, patches, or
disable logic were added.

## Patch dependencies

None — this stage did not add a `patches/*.patch` file.

## Remaining failure

Nine targets across three already-known, independent categories: missing
`sys/mman.h` (4 files), the remaining `DIR`/`dirent` occurrences (4 files),
and the deferred `main/streams/xp_socket.c` (1 file, BSD sockets). None
fixed in this stage, per reviews/011's instruction to reconfigure and
re-baseline only.

## Upgrade risk

Low. `--enable-embed`/`--disable-cli`/`--disable-cgi`/`--disable-phpdbg`
are long-standing, stable PHP configure options unlikely to be removed or
restructured in a way that breaks this invocation.

## Next stage

Per reviews/011's completion criteria, before resuming compile-cause fixes:
confirm whether `ext/opcache` genuinely belongs in the minimal object list
at all (Milestone 1 needs no bytecode caching) — if it can be excluded the
same way CLI/CGI/phpdbg were, that removes 1 of the 4 `sys/mman.h`
occurrences for free and may be worth a small follow-up investigation
before treating `sys/mman.h` as a single four-file fix. Beyond that, the
review's own next-stage list (items 1–8 in
`reviews/011-codex-direction-review.md`) — defining `sapi/microphp` or
equivalent, selecting only the sources needed for the first execution
target, building a real `platform/pico/build-php.sh` entry point, and
deciding the `_sbrk`/heap strategy — remains the larger work ahead of
attempting an actual link.

**Update (Stage 014, `reviews/014-exclude-opcache-and-pcre-jit.md`):** this
was addressed directly. `ext/opcache` had no configure-time enable/disable
flag at all — `PHP_NEW_EXTENSION([opcache], ...)` in `ext/opcache/config.m4`
ran unconditionally regardless of `--disable-all` or SAPI selection; the
"Opcache will be disabled" warning printed alongside it never actually
excluded its objects or module registration. `patches/009-exclude-opcache-no-shm.patch`
gates that call behind the same shared-memory-backend detection the warning
already used. Combined with `--without-pcre-jit`, this reduced the full-tree
survey from 9 failing targets (this stage's count) to 7.
