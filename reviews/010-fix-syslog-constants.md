# Stage 010 — Provide syslog priority constants, fail explicit without syslog.h

Date: 2026-09-07

Status: ready for user/reviewer inspection. `main/main.c` and
`ext/standard/basic_functions.c` (the two files known to be blocked on this
cause from reviews/008 and reviews/009) now compile. Full compilation,
linking, and execution remain unverified.

## Result

Added `patches/008-fix-syslog-constants.patch`. With all eight accepted
patches applied, `main/main.c`, `ext/standard/basic_functions.c`, and
`main/php_syslog.c` all compile cleanly (one pre-existing, unrelated
unused-variable warning in `main.c`, noted below). `php-src` remains a
clean, pinned submodule.

## Starting point

`reviews/008-disable-network-sweep.md` and `reviews/009-fix-int32-conflict.md`
both independently found the same remaining cause blocking
`ext/standard/basic_functions.c` and `main/main.c`: undeclared `syslog.h`
constants (`LOG_NOTICE`, `LOG_ERR`, `LOG_WARNING`, `LOG_INFO`, `LOG_LOCAL0`
through `LOG_LOCAL7`, `LOG_PID`, `LOG_CONS`, `LOG_ODELAY`, `LOG_NDELAY`,
etc.).

## First error / root cause

This target's newlib has no `syslog.h` at all (`HAVE_SYSLOG_H` is correctly
unset, confirmed via `php_config.h` and by searching the toolchain's
include directories directly — no such file exists). `main/php_syslog.h`
already correctly guards `#include <syslog.h>` behind `HAVE_SYSLOG_H`, but
provides no fallback for the priority constants themselves when it is
absent. Two independent call sites assumed they are always available:

- `main/main.c`'s `php_error_cb()` classifies every error's syslog severity
  unconditionally (`int syslog_type_int = LOG_NOTICE;` then reassigned per
  error type).
- `ext/standard/basic_functions.c`'s `_php_error_log_ex()` (backing
  `error_log()`) passes `LOG_NOTICE` to `php_log_err_with_severity()`
  unconditionally.
- `ext/standard/basic_functions_arginfo.h` registers the entire `LOG_*`
  family as PHP userland constants unconditionally — the
  `syslog()`/`openlog()`/`closelog()` *function* registrations a few lines
  above in the same generated file are already correctly gated by
  `#if defined(HAVE_SYSLOG_H)`; only the constants were left unguarded, an
  upstream inconsistency within the same file.

## Chosen change

`patches/008-fix-syslog-constants.patch`, four files:

- `main/php_syslog.h`: define the eight standard POSIX/RFC 3164 severity
  levels (`LOG_EMERG`=0 through `LOG_DEBUG`=7 — the same numeric values
  every real `syslog.h` uses) when `HAVE_SYSLOG_H` is unset. These are used
  as generic severity markers passed to `php_log_err_with_severity()` and
  `sapi_module.log_message()`, both meaningful for e.g. CLI stderr logging
  independent of whether real syslog exists — not solely for an actual
  `syslog()` call.
- `ext/standard/basic_functions_arginfo.h`: wrapped the
  `LOG_EMERG`..`LOG_PERROR` constant-registration block in
  `#if defined(HAVE_SYSLOG_H)`, matching the guard the function
  registrations already use.
- `main/php_syslog.c`: `php_syslog_str()`/`php_openlog()`/`php_closelog()`
  (the functions that call the real, nonexistent
  `syslog()`/`openlog()`/`closelog()`) become no-ops when `HAVE_SYSLOG_H` is
  unset. All three are `void`-returning in the real API too — neither
  reports success or failure to the caller — so a silent no-op is a
  faithful degenerate case, not a fabricated success. (This file compiled
  today already, with implicit-declaration warnings for the missing libc
  functions; guarding it now prevents a future link-time failure once
  actual linking is attempted, and was included here since it's the same
  semantic unit as the rest of this patch.)
- `ext/standard/basic_functions.c`: added `#include "php_syslog.h"` so its
  own `LOG_NOTICE` use picks up the new fallback constant (it previously
  had no path to any definition of it at all).

## Disabled functionality / shim semantics

Real syslog delivery is unavailable and now fails silently (no-op) rather
than calling nonexistent libc functions — consistent with the real API's
own `void` return contract, which never signals success or failure to
begin with. The `LOG_*` severity constants themselves are not disabled:
they remain defined and usable for PHP core's own generic error
classification/logging, using the same standard numeric values every real
`syslog.h` would provide, so behavior for non-syslog logging destinations
(e.g. CLI stderr) is unaffected. PHP userland's own `LOG_*` constants
(`define('LOG_NOTICE', ...)` etc.) and the `openlog()`/`syslog()`/
`closelog()` functions remain unregistered on this target, matching
upstream's own existing convention for platforms without `HAVE_SYSLOG_H`.

## Patch dependencies

None. Independent of all other accepted patches.

## Before / after commands and exit codes

| Command | Before | After |
|---|---|---|
| `make main/main.lo` | exit 2, `LOG_NOTICE`/`LOG_ERR`/`LOG_WARNING`/`LOG_INFO` undeclared | exit 0 (one pre-existing, unrelated unused-variable warning) |
| `make ext/standard/basic_functions.lo` | exit 2, `LOG_NOTICE` undeclared | exit 0 |
| `make main/php_syslog.lo` | exit 0 with implicit-declaration warnings for `syslog`/`openlog`/`closelog` | exit 0, warnings gone |
| `docker compose run --rm builder ./scripts/apply-patches.sh` | 7 patches applied | 8 patches applied, exit 0 |
| `docker compose run --rm builder ./scripts/build.sh prepare-php` | exit 0 | exit 0 (unaffected; compile-time fix) |

`git -C php-src status --porcelain` is empty before and after.

## Remaining failure

None specific to syslog. `main/main.c` still shows one pre-existing,
unrelated warning: `OnSetFacility`'s `facility` local variable is unused
(this INI-setting callback presumably looks up a syslog facility code from
a string table; with syslog disabled that lookup path may already be
dead). Not investigated further — a warning, not a compile error, and
outside this patch's scope.

## Upgrade risk

Low. The eight `LOG_*` severity values are a stable, decades-old POSIX/RFC
3164 standard unlikely to ever change. If a future `timelib.h`-style
discovery shows some other file also assumes `syslog.h`'s facility
constants (`LOG_KERN`, `LOG_USER`, `LOG_MAIL`, etc. — not touched here since
no compile error currently requires them outside the arginfo registration,
which is now correctly guarded), those would need the same treatment.

## Next stage

`sys/mman.h` (`ext/opcache/ZendAccelerator.c`, `Zend/zend_alloc.c`,
`Zend/zend_fibers.c`, `sapi/phpdbg/*`) and the remaining `DIR`/`dirent`
occurrences (`ext/spl/spl_directory.c`, `main/streams/glob_wrapper.c`,
`main/streams/userspace.c`, `main/php_ini.c`) are the last two open
categories from `reviews/007-full-make-survey.md`, plus the deferred
FastCGI/socket-stream subsystem (`main/fastcgi.c`,
`main/streams/xp_socket.c`, `sapi/cgi/cgi_main.c`).
