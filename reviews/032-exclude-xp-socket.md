# Stage 032 (reviews/031 next stage) — Exclude the built-in BSD socket transport without sys/socket.h

Date: 2026-09-09

Status: ready for user/reviewer inspection. `main/streams/xp_socket.c` is
excluded and the real build advances well past it — through the rest of
`main/streams`, `ext/uri/uriparser`, and much of `Zend/Optimizer` — before
stopping at a different, already-known, out-of-scope cause. PHP library
linking, Pico firmware linking, and device execution all remain
unverified.

## Result

Added `patches/014-exclude-xp-socket.patch`. With all fourteen accepted
patches applied:

- `main/streams/xp_socket.lo` is **absent** from the generated Makefile;
  the other eight `main/streams` objects (`cast.lo`, `filter.lo`,
  `memory.lo`, `mmap.lo`, `plain_wrapper.lo`, `streams.lo`,
  `transports.lo`, `userspace.lo`) remain — `transports.c`'s generic
  transport registry is fully preserved.
- `main/streams/streams.lo`, `main/streams/transports.lo`,
  `main/network.lo`, and `ext/standard/php_fopen_wrapper.lo` all compile
  cleanly with no reference to the excluded socket implementation.
- Running the official `docker compose run --rm builder ./scripts/build.sh
  php` now advances **substantially further** than any previous stage —
  past all of `main/streams`, `Zend/Optimizer`'s dataflow/SSA/inference
  passes, and into `Zend/zend_alloc.c` — before stopping at a `#include
  <sys/mman.h>` "No such file or directory" fatal error, a different,
  already-known, out-of-scope cause (tracked since `reviews/007`'s
  original survey).

## Starting point

`reviews/031-codex-review-userstream-dir-exclusion.md` accepted the Stage
030 user-stream directory exclusion and directed this stage: exclude
`main/streams/xp_socket.c`'s built-in TCP/UDP/Unix-domain socket transport
and its registrations when no BSD sockets API exists, using the same
three-way capability boundary (Windows / Unix-with-`sys/socket.h` /
no-socket-non-Windows) already established, while preserving
`main/streams/transports.c`'s generic transport registry and ensuring
`php_init_stream_wrappers()` still returns `SUCCESS` after a valid, empty
transport initialization.

## Investigation before patching

Grepped every reference to `php_stream_generic_socket_factory`,
`php_stream_socket_ops`, `php_stream_udp_socket_ops`,
`php_stream_unix_socket_ops`, `php_stream_unixdg_socket_ops`, and
`php_stream_xport_register("tcp"/"udp", ...)` across the whole prepared
tree — this surfaced more reference points than the review's own symbol
list named, all of which needed a decision:

1. `ext/openssl/xp_ssl.c` and `ext/openssl/openssl.c` reference
   `php_stream_socket_ops` and `php_stream_xport_register("tcp", ...)`
   too, but the configure log shows `checking for OpenSSL support... no`
   — this extension is never built here, so no change was needed.
2. `main/streams/streams.c`'s `php_init_stream_wrappers()` unconditionally
   registers `"tcp"`/`"udp"`/`"unix"`/`"udg"` via
   `php_stream_generic_socket_factory`, immediately after initializing the
   wrapper, filter, and generic transport hash tables — the function the
   review explicitly named.
3. `main/php_network.h` declares `php_stream_socket_ops` and
   `php_stream_generic_socket_ops` as `extern` and defines
   `PHP_STREAM_IS_SOCKET` — not in the review's symbol list, but the
   natural home for guarding these two ops tables' declarations, mirroring
   the pattern `patches/012`/`013` already established for the glob
   wrapper and user-stream headers.
4. **`main/network.c`'s `_php_stream_sock_open_from_socket()`** (a
   "deprecated" helper wrapping an already-open socket descriptor in a
   `php_stream`) references `php_stream_generic_socket_ops` directly.
   `patches/004`'s own commit message explicitly listed this function as
   deliberately left untouched: *"none of them reference a BSD-sockets-only
   type directly (confirmed empirically by compiling with only the
   include-guard fix applied first)"* — true at the time, since
   `xp_socket.c` (which defines `php_stream_generic_socket_ops`) was still
   being compiled. Excluding `xp_socket.c` in this stage makes this
   function's one remaining dependency unresolved, so `patches/004`'s
   decision needed correcting here — found only by reading every reference
   to the ops-table symbols, not by re-reading `patches/004` itself.
5. **`ext/standard/php_fopen_wrapper.c`**'s `php://stdin`/`stdout`/`stderr`
   opener references `php_stream_socket_ops` inside an `#if
   defined(S_IFSOCK) && !defined(PHP_WIN32)` block that detects whether a
   standard fd is actually a socket. Confirmed via a preprocessor probe
   that `S_IFSOCK` **is** defined by newlib's `sys/stat.h` (it is a plain
   file-type mode-bit constant, unrelated to whether real sockets exist),
   so this block is not already excluded by its existing guard and needed
   a narrower one.
6. `ext/standard/streamsfuncs.c`'s `stream_socket_pair()` also calls
   `php_stream_sock_open_from_socket()`, but the whole function is already
   wrapped in the pre-existing upstream `#ifdef HAVE_SOCKETPAIR`, and
   `HAVE_SOCKETPAIR` is unset on this target (confirmed via
   `main/php_config.h`) — already excluded, no change needed.
7. `ext/standard/proc_open.c` calls `php_stream_sock_open_from_socket()`
   for a `DESCRIPTOR_TYPE_SOCKET` pipe descriptor, but the existing `if
   (stream) { ... }` check immediately after already handles a `NULL`
   return gracefully — confirmed by reading the surrounding code, no
   change needed.

Confirmed both build systems, per the review's explicit instruction:
Unix/autoconf adds `xp_socket.c` through `configure.ac`'s `main/streams`
`PHP_ADD_SOURCES` call (the same shell-variable list `patches/012` already
converted); Windows adds it unconditionally through
`win32/build/config.w32` (confirmed by reading that file directly: `"...
userspace.c transports.c xp_socket.c mmap.c glob_wrapper.c"`).

## Root cause

`main/streams/xp_socket.c` unconditionally uses `MSG_OOB`, `SOCK_DGRAM`,
`SOCK_STREAM`, and the underlying `socket()`/`listen()`/`send()`/`recv()`/
`sendto()`/`recvfrom()` BSD sockets API. This target has no
`sys/socket.h` (`HAVE_SYS_SOCKET_H` unset, confirmed absent from the
toolchain since `reviews/001`) — the same root cause `patches/004`/`006`
already addressed for `main/network.c` and the DNS/network-facing parts of
`ext/standard`, now reached from the stream-transport side.

## Chosen change

`patches/014-exclude-xp-socket.patch`, five files:

- **`configure.ac`**: appends `xp_socket.c` to the `main/streams`
  shell-variable source list only when `$ac_cv_header_sys_socket_h =
  yes` — the same pattern `patches/010`/`012` established, confirmed
  available in time (`AC_CHECK_HEADERS([sys/socket.h ...])` runs at line
  ~402, well before the `main/streams` `PHP_ADD_SOURCES` call).
- **`main/php_network.h`**: guards the `php_stream_socket_ops` and
  `php_stream_generic_socket_ops` extern declarations, and the
  `PHP_STREAM_IS_SOCKET` macro, with `#if defined(PHP_WIN32) ||
  defined(HAVE_SYS_SOCKET_H)`.
- **`main/network.c`**: guards `_php_stream_sock_open_from_socket()`'s
  real implementation the same way; the no-socket branch returns `NULL`
  — the same value the real implementation already returns when
  `php_stream_alloc_rel()` fails, matching `patches/004`'s own established
  discipline for this exact file (same signature, same normal
  error-return value, no new shape).
- **`ext/standard/php_fopen_wrapper.c`**: narrows the `S_IFSOCK` detection
  block's guard to `#if defined(S_IFSOCK) && !defined(PHP_WIN32) &&
  defined(HAVE_SYS_SOCKET_H)`.
- **`main/streams/streams.c`**: guards `php_init_stream_wrappers()`'s
  `tcp`/`udp`/`unix`/`udg` registration the same way; the no-socket branch
  still performs all three `zend_hash_init()` calls (wrapper, filter, and
  generic transport hashes) unconditionally, then returns `SUCCESS` with
  no transport registered.

No fallback `MSG_*`/`SOCK_*` constants, socket functions, or socket
structures were defined merely to compile `xp_socket.c`. No fake connected
stream or transport factory was introduced. `main/streams/xp_socket.c` and
`main/streams/transports.c` were not modified.

## Disabled functionality / shim semantics

`tcp://`, `udp://`, `unix://`, and `udg://` stream transports are not
registered on this target — creating one (e.g. via `stream_socket_client()`
or `fsockopen()`) fails through `main/streams/transports.c`'s existing,
unmodified "unknown transport" path, exactly as any unregistered scheme
already does. `php_init_stream_wrappers()` still returns `SUCCESS`: the
wrapper, filter, and generic transport hash tables are genuinely
initialized and valid — this is accurate reporting of a real, empty,
working registry, not a fabricated success hiding a failure.
`stream_socket_pair()` was already unreachable (needs `HAVE_SOCKETPAIR`,
unset). `php_fopen_wrapper.c`'s stdin/stdout/stderr-is-a-socket detection
is skipped (there is no real socket API to have produced such a
descriptor on this target regardless). `_php_stream_sock_open_from_socket()`
now always returns `NULL`, consistent with there being no way to have
obtained a real socket descriptor to wrap in the first place.
`main/streams/transports.c`'s generic registry — `php_stream_xport_register()`,
`php_stream_xport_create()`, and the transport hash itself — remains fully
functional for any future real transport (e.g. a Pico W lwIP-backed one).

## Patch dependencies

None new. Complementary to `patches/003`, `004`, `005`, `010`, `012`, and
`013` (all guard different platform-capability surfaces behind the same
kind of `HAVE_*`-based check); independent of `patches/001`, `002`, `006`–
`009`, `011`.

## Before / after commands and exit codes

| Command | Before | After |
|---|---|---|
| `grep -o 'main/streams/[a-zA-Z0-9_]*\.lo' Makefile \| sort -u` | includes `xp_socket.lo` (9 objects) | `xp_socket.lo` absent (8 objects); `transports.lo` still present |
| `make main/streams/streams.lo` | not previously attempted after this stage's guard | exit 0, no warnings |
| `make main/streams/transports.lo` | — | exit 0, no warnings |
| `make main/network.lo` | not previously attempted after guarding `_php_stream_sock_open_from_socket()` | exit 0, no warnings |
| `make ext/standard/php_fopen_wrapper.lo` | not previously attempted after narrowing the `S_IFSOCK` guard | exit 0, no warnings |
| `docker compose run --rm builder ./scripts/apply-patches.sh` | 13 patches applied | 14 patches applied, exit 0 |
| `docker compose run --rm builder ./scripts/build.sh prepare-php` | — | exit 0, confirmed on the exact 14-patch tree used for the final build attempt |
| `docker compose run --rm builder ./scripts/build.sh php` | exit 1, stopped at `main/streams/xp_socket.c`'s `MSG_OOB`/`SOCK_DGRAM`/`SOCK_STREAM` undeclared | exit 1, now stops much later, at `Zend/zend_alloc.c:91`'s `#include <sys/mman.h>` fatal error (a different, already-known, out-of-scope cause) |
| `git diff --check` on the new patch and doc changes | — | 0 warnings, exit 0 |

`git -C php-src status --porcelain` is empty before and after (checked
against the top-level `php-src` submodule, not the ephemeral
`build/php-src` working copy). `xp_socket` does not appear anywhere in the
full `scripts/build.sh php` build log, confirming it was never compiled.

## Remaining failure

```
/work/build/php-src/Zend/zend_alloc.c:91:11: fatal error: sys/mman.h: No such file or directory
   91 | # include <sys/mman.h>
      |           ^~~~~~~~~~~~
compilation terminated.
make: *** [Makefile:1661: Zend/zend_alloc.lo] Error 1
PHP library build failed. See logs/php-build.log for the first error.
PHP objects compiled: partial. PHP library linked: no.
```

This is the already-known, independently reachable cause tracked since
`reviews/007`'s full-tree survey and restated across every stage's
remaining-cause list since Stage 022 (`Zend/zend_alloc.c`/
`Zend/zend_fibers.c` need `sys/mman.h`). Not fixed here, per this stage's
explicit scope limit (`Zend/zend_alloc.c` was on `reviews/031`'s own
do-not-modify list). Between the Stage 030 stopping point and this one,
the build compiled the remainder of `main/streams`, all of
`ext/uri/uriparser`, and a substantial portion of `Zend/Optimizer`
(`zend_dump.c`, `zend_func_info.c`, `zend_inference.c`, `zend_optimizer.c`,
`zend_ssa.c`, and more) — no new, previously-unseen cause was found in
that span, only the pre-existing, unrelated `-Wformat=` warnings in
`Zend/Optimizer/zend_dump.c` about `uint32_t` vs `%u` (the same class of
ARM integer-format warning already tracked as out-of-scope since earlier
stages).

## Scope limits observed

Per `reviews/031`'s explicit prohibitions: Pico W Wi-Fi / lwIP integration
was not implemented; `main/streams/transports.c` and the generic transport
APIs were not removed or modified; `Zend/zend_alloc.c` and
`Zend/zend_fibers.c` were not modified; the pre-existing `VCWD_UTIME`,
lock-macro, integer-format, and pointer-type warnings were not addressed;
no external memory, filesystem, flash, or SD support was added; no fake
socket constant, function, structure, connection, or success was
introduced.

## Upgrade risk

Low-to-moderate. `HAVE_SYS_SOCKET_H` and the `PHP_WIN32`/`ZEND_WIN32`-style
platform guard are the same kind of standard artifacts already relied on
by `patches/003`, `004`, `010`, `012`, and `013`. The one point of new,
non-trivial risk: this patch reverses part of `patches/004`'s original
scoping decision for `main/network.c`'s `_php_stream_sock_open_from_socket()`
— that decision was correct when made (before `xp_socket.c` was excluded)
and is now correctly updated; a future contributor re-reading only
`patches/004`'s commit message without also finding `patches/014` could be
misled about that function's current guard status, which is why this
patch's own commit message explains the correction explicitly rather than
silently changing the function.

## Next stage

`Zend/zend_alloc.c`/`Zend/zend_fibers.c`'s `sys/mman.h` dependency is the
next, and last currently known, independent, reachable cause on the real
firmware build path — no other causes remain in the tracked list as of
this stage.
