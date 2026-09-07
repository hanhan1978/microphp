# Stage 002 — First php-src patch: stop requiring inet_ntop/inet_pton at configure time

Date: 2026-09-07

Status: ready for user/reviewer inspection. Configure does not yet succeed end to end.

## Result

Added the first accepted porting patch, `patches/001-configure-optional-inet-functions.patch`,
and confirmed it applies cleanly through the official entry point
(`docker compose run --rm builder ./scripts/build.sh prepare-php`, which calls
`scripts/apply-patches.sh`). The `php-src` submodule itself remains clean and
pinned; only `patches/001-configure-optional-inet-functions.patch` and
`patches/series` changed.

## Context: why this stage exists

Stage 001 (`reviews/001-php-configure.md`) left configure failing on:

```
configure: error: Required inet_ntop not found.
```

Investigation (this stage) showed the real shape of the problem is larger than
two missing functions:

- `configure.ac:612-613` unconditionally hard-fails if `inet_ntop`/`inet_pton`
  are missing (`AC_CHECK_FUNC([inet_ntop],, [AC_MSG_FAILURE(...)])`).
- `main/network.c` (PHP core, always built regardless of SAPI/extension
  selection — not an optional extension) unconditionally uses the full BSD
  sockets surface: `AF_INET`, `struct sockaddr_in`, `struct in_addr`,
  `socklen_t`, `inet_ntop`, `inet_pton`, with no `#ifdef HAVE_*` guards around
  the actual calls (only the header `#include`s are guarded).
- The target's newlib has none of `sys/socket.h`, `netinet/in.h`,
  `arpa/inet.h` (confirmed via stage 001's configure log: all three probed
  `no`). PHP ships no portable compat implementation for this gap (checked
  `win32/*inet*`; none exists — Windows already has winsock).

Decision (with user, this stage): pursue disabling the network-dependent core
code via patches, rather than building a full BSD-sockets-compatible shim
layer. Networking is out of scope until Milestone 5 (PLAN.md); a sockets shim
would be speculative work with no consumer yet and no way to verify it's
correct without a real network stack.

This stage does the smallest first step toward that: stop the *configure-time*
hard failure. Disabling the `main/network.c` body itself is separate,
follow-on work — deliberately not attempted in this stage (one cause per
patch; see PORTING.md).

## First error / root cause

See "Context" above. Root cause: `configure.ac` treats the total absence of
BSD sockets as fatal before any target-specific accommodation is possible.

## Chosen change

`patches/001-configure-optional-inet-functions.patch` (applies to `configure.ac`):

```diff
-AC_CHECK_FUNC([inet_ntop],, [AC_MSG_FAILURE([Required inet_ntop not found.])])
-AC_CHECK_FUNC([inet_pton],, [AC_MSG_FAILURE([Required inet_pton not found.])])
+dnl MicroPHP: newlib bare-metal targets have no BSD sockets and no inet_ntop/
+dnl inet_pton yet; probe only, do not hard-fail configure over it.
+AC_CHECK_FUNC([inet_ntop])
+AC_CHECK_FUNC([inet_pton])
```

`AC_CHECK_FUNC` without a failure action still probes and caches the result;
it just stops treating absence as fatal. No `HAVE_INET_NTOP`/`HAVE_INET_PTON`
define is introduced either way — `main/network.c` does not consult one, so
this patch alone changes nothing about whether that file will eventually
compile.

## Disabled functionality / shim semantics

Nothing is disabled or shimmed yet by this patch. It only removes a premature,
configure-time abort. `main/network.c` still unconditionally references types
and functions the target does not have; that failure has not been reached yet
because `sigsetjmp` (Zend Engine fiber support, unrelated to networking) now
fails first (see "Remaining failure"). Actually disabling
network-dependent core code is intentionally left to a later patch so each
patch stays a single semantic unit.

## Patch dependencies

None. This is the first patch in `patches/series`.

## Before / after commands and exit codes

| Command | Before | After |
|---|---|---|
| `docker compose run --rm builder ./scripts/apply-patches.sh` | n/a (no patches existed) | exit 0; "patching file configure.ac" then "Prepared PHP sources: ..." |
| `docker compose run --rm builder ./scripts/build.sh prepare-php` | exit 1, "Required inet_ntop not found." | exit 1, "Required sigsetjmp not found." (configure runs substantially further: full extension list, PEAR, into "Configuring Zend") |

`git -C php-src status --porcelain` is empty before and after; the submodule
stays clean and pinned to `34308a6666b2d489c509541ea9befea9e2b42348`.

## Remaining failure

```
checking for fiber switching context... arm_aapcs_elf_gas
...
checking for sigsetjmp... no
checking whether sigsetjmp is declared... no
configure: error: in `/work/build/php-src':
configure: error: Required sigsetjmp not found.
```

This is a new, independent cause unrelated to networking: Zend Engine's fiber
implementation found a working ARM AAPCS/ELF/GAS context-switch method but
separately hard-requires `sigsetjmp` (signal-safe setjmp). newlib's libc
implementation on this target does not provide it. `main/network.c` has not
been reached yet. Full cross-configure success remains unverified. PHP
compilation, linking, and execution remain unverified.

## Upgrade risk

None specific to this patch beyond the general patch-rebase risk already
documented in PLAN.md section 9: if a future PHP version restructures this
check (different line numbers, macro, or file), the patch will fail to apply
and must be re-derived, not force-applied.

## Next stage

Investigate `sigsetjmp` as the next single evidenced cause (Zend fiber
support). Disabling `main/network.c`'s BSD-sockets-dependent body is still
pending and will need its own stage/patch once reached.
