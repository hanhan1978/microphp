# Stage 009 — Fix timelib's int32_t/uint32_t redefinition conflict

Date: 2026-09-07

Status: ready for user/reviewer inspection. 18 of 19 previously-affected
files now compile. Full compilation, linking, and execution remain
unverified.

## Result

Added `patches/007-fix-int32-conflict.patch`. With all seven accepted
patches applied, all of `ext/date/lib/*.c`, `ext/date/php_date.c`,
`sapi/cli/php_cli.c`, `php_cli_process_title.c`, `ext/standard/mail.c`,
`microtime.c`, `head.c`, `main/internal_functions_cli.c`,
`ext/opcache/zend_accelerator_module.c`, and
`ext/pcre/pcre2lib/pcre2_auto_possess.c` compile cleanly — 18 files from a
single one-line-guard-plus-comment fix. `main/main.c` (the 19th file from
the original survey) is unaffected by this specific cause and still fails,
but on a wholly separate, already-known cause (`syslog.h` constants — same
as `ext/standard/basic_functions.c` in reviews/008). `php-src` remains a
clean, pinned submodule.

## Starting point

`reviews/007-full-make-survey.md` identified this as the largest single
cause category by file count (36 raw error occurrences: 18 `int32_t` +
18 `uint32_t`, matching pairs across the same files), but had not
investigated the actual root cause.

## First error / root cause

```
In file included from ext/date/lib/parse_date.re:26:
ext/date/lib/timelib.h:44:13: error: conflicting types for 'int32_t'; have 'int'
.../stdint.h:40:24: note: previous declaration of 'int32_t' with type 'int32_t' {aka 'long int'}
```

`ext/date/lib/timelib.h` (lines 42-56) defines its own fallback
`int32_t`/`uint32_t` typedefs, guarded by `#ifndef HAVE_INT32_T`/
`HAVE_UINT32_T`. Investigation found **no configure check anywhere in this
codebase ever defines either macro** (`grep -rl HAVE_INT32_T` across the
whole tree matches only this one header) — the fallback typedefs fire
unconditionally, on every platform, always.

This is silently harmless on most real-world targets: on typical hosted
platforms (e.g. glibc), `int32_t` is already `typedef`'d from plain `int`,
and C explicitly permits redeclaring a typedef name to an *identical* type.
On this target, the ARM cross-compiler's own freestanding `<stdint.h>` —
already pulled in unconditionally via timelib.h's own `#include
<inttypes.h>` two lines above, which C99 guarantees provides
`int32_t`/`uint32_t` on any conforming platform, hosted or freestanding —
aliases `int32_t` to `long int` instead of `int`. Redeclaring it as
`typedef int int32_t;` immediately after is then a genuine
conflicting-type redeclaration (different underlying type, same width),
which C rejects.

## Chosen change

`patches/007-fix-int32-conflict.patch`, one file, `ext/date/lib/timelib.h`:

```diff
 #include <inttypes.h>
+
+#define HAVE_INT32_T 1
+#define HAVE_UINT32_T 1
 
 # ifndef HAVE_INT32_T
```

This tells timelib the types are already available (which is always true,
per C99, given `<inttypes.h>` is already unconditionally included right
above) rather than letting its own always-true fallback condition redefine
them with a type that may not match the compiler's own. This does not
disable, stub, or shim anything — it makes timelib use the real,
compiler-provided types instead of its own redundant and here-incompatible
ones. No functionality is lost.

## Disabled functionality / shim semantics

None. This is a correctness fix, not a disable — no functionality changes;
timelib's date/time logic itself is untouched.

## Patch dependencies

None. Independent of all other accepted patches.

## Before / after commands and exit codes

| Command | Before | After |
|---|---|---|
| `make ext/date/lib/timelib.lo` | exit 2, "conflicting types for 'int32_t'" | exit 0 |
| 18-file batch (`ext/date/lib/*`, `php_date.c`, `php_cli.c`, `php_cli_process_title.c`, `mail.c`, `microtime.c`, `head.c`, `internal_functions_cli.c`, `zend_accelerator_module.c`, `pcre2_auto_possess.c`) | all exit 2 with the same conflicting-types error | all exit 0 |
| `main/main.c` | exit 2, "conflicting types for 'int32_t'" | exit 2, undeclared `LOG_NOTICE`/`LOG_ERR`/`LOG_WARNING`/`LOG_INFO` (separate, already-known syslog.h cause from reviews/008) |
| `docker compose run --rm builder ./scripts/apply-patches.sh` | 6 patches applied | 7 patches applied, exit 0 |
| `docker compose run --rm builder ./scripts/build.sh prepare-php` | exit 0 | exit 0 (unaffected; compile-time fix) |

`git -C php-src status --porcelain` is empty before and after.

## Remaining failure

`main/main.c` still fails, but the `int32_t` cause is fully resolved for
it — what remains is the pre-existing, separately-tracked `syslog.h`
constants gap (`LOG_NOTICE`, `LOG_ERR`, `LOG_WARNING`, `LOG_INFO`) already
identified in `reviews/008-disable-network-sweep.md` for
`ext/standard/basic_functions.c`. Not fixed here; both files share this one
remaining independent cause.

## Upgrade risk

Low. This targets a specific, well-understood C language rule (identical
vs. conflicting typedef redeclaration) rather than a version-specific
upstream code shape. If a future `timelib.h` update changes how
`HAVE_INT32_T`/`HAVE_UINT32_T` are used (e.g. actually wiring up a real
configure check for them), this patch would need to be re-evaluated — but
defining them to `1` unconditionally would still be correct as long as
`<inttypes.h>` continues to be included unconditionally above, which is a
C99 baseline unlikely to change.

## Next stage

The `syslog.h` constants gap now blocks both `main/main.c` and
`ext/standard/basic_functions.c` — a good next single-cause target, likely
small (define fallback values for `LOG_NOTICE`/`LOG_ERR`/`LOG_WARNING`/
`LOG_INFO`/`LOG_PID`/`LOG_CONS`/etc., or disable `openlog()`/`syslog()`/
`closelog()` explicitly if newlib has no real syslog support at all).
`sys/mman.h` (`ext/opcache/ZendAccelerator.c`, `Zend/zend_alloc.c`,
`Zend/zend_fibers.c`, phpdbg) and the remaining `DIR`/`dirent` occurrences
are still open from `reviews/007`. The deferred FastCGI/socket-stream
subsystem (`main/fastcgi.c`, `main/streams/xp_socket.c`,
`sapi/cgi/cgi_main.c`) also remains untouched.
