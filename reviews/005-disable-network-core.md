# Stage 005 (tasks/003) — Disable main/network.c's BSD sockets dependency

Date: 2026-09-07

Status: ready for user/reviewer inspection. `main/network.c` compiles cleanly.
Full compilation, linking, and execution remain unverified.

## Result

Added `patches/004-disable-network-core.patch`. With all four accepted
patches applied, `main/network.c` compiles with **zero warnings or errors**
(`make main/network.lo` exits 0). `Zend/zend.c` still compiles cleanly too
(one pre-existing, unrelated upstream format-string warning, unchanged from
stage 004). `php-src` remains a clean, pinned submodule.

## Starting point

Per `tasks/003-disable-network-core.md`: `main/network.c` failed with
`fatal error: netinet/in.h: No such file or directory`, the already-known
cause from `reviews/002` and `reviews/004`. The decision to disable this via
patches (not a compat shim) was already made in reviews/002.

## First error / root cause

Applied the include-guard fix alone first (see "Method" below) to get the
*complete*, real list of compile errors empirically rather than guessing from
reading the file. Root causes found, in order:

1. `main/network.c` includes `<netinet/in.h>` and `<netdb.h>` unconditionally
   on any non-Windows target (only `<arpa/inet.h>`, two lines below, is
   correctly guarded by `HAVE_ARPA_INET_H`).
2. `main/php_network.h` includes `<netinet/tcp.h>` unconditionally on any
   non-Windows target, with no guard at all.
3. With those two include-guard fixes alone, compilation reaches real code and
   fails with dozens of errors — `invalid use of undefined type 'struct
   sockaddr'`, `'AF_INET' undeclared`, `invalid application of 'sizeof' to
   incomplete type 'struct sockaddr_in'`, `'SOL_SOCKET'/'SO_ERROR'/'SOCK_DGRAM'
   undeclared`, `'INADDR_ANY' undeclared`, plus implicit-declaration warnings
   for `connect`, `getsockopt`, `socket`, `bind`, `htons`, `getpeername`,
   `getsockname`, `accept`, `inet_ntop`, `htonl`, `gethostbyname` — all inside
   exactly 13 functions: `php_network_freeaddresses`, `php_network_getaddresses`,
   `php_network_connect_socket`, `php_network_bind_socket_to_local_addr`,
   `php_network_parse_network_address_with_port`,
   `php_network_populate_name_from_sockaddr`, `php_network_get_peer_name`,
   `php_network_get_sock_name`, `php_network_accept_incoming`,
   `php_network_connect_socket_to_host`, `php_any_addr`, `php_sockaddr_size`,
   and `php_network_gethostbyname`.

This target's newlib genuinely has none of `sys/socket.h`, `netinet/in.h`,
`netdb.h`, `arpa/inet.h` (confirmed both via configure results and by
searching the toolchain's include directories directly — no such files
exist anywhere in the image).

## Method (why this stage didn't guess)

Before writing the patch, `main/network.c` was read in full and the public
surface of `main/php_network.h` was checked for every consumer. This
initially suggested a much larger disable scope, including
`_php_stream_sock_open_from_socket` and `_php_stream_sock_open_host`.
Static reading turned out to be an unreliable way to scope this: applying
only the include-guard fix and recompiling showed the *actual* complete error
list, which did **not** include those two functions, `php_socket_strerror`,
`php_socket_error_str`, `php_set_sock_blocking`, `_php_emit_fd_setsize_warning`,
or `php_poll2` — all of which turned out to be genuinely portable (they use
`fcntl`, `sys/select.h` — which this target's newlib does provide — or plain
`strerror`, none of which need `sys/socket.h`/`netinet/in.h`). Disabling them
would have removed working, compiler-verified-portable code for no reason.
The empirical list of errors, not the initial reading, is what the patch is
scoped to.

## Chosen change

`patches/004-disable-network-core.patch`, two files:

- `main/php_network.h`: guard `#include <netinet/tcp.h>` behind
  `HAVE_SYS_SOCKET_H`, matching how the header already guards
  `<netinet/in.h>`/`<sys/socket.h>` two lines below.
- `main/network.c`:
  - Guard `#include <netinet/in.h>` and `#include <netdb.h>` behind
    `HAVE_SYS_SOCKET_H`, same reasoning.
  - Wrap the 12 contiguous functions from `php_network_freeaddresses` through
    `php_sockaddr_size` in `#ifdef HAVE_SYS_SOCKET_H` (unchanged original
    body) / `#else` (new stub bodies) / `#endif`.
  - Wrap `php_network_gethostbyname`'s body similarly (it sits separately,
    near the end of the file, already inside its own `#if
    !defined(HAVE_GETHOSTBYNAME_R)` / `#else` structure — added
    `#ifndef HAVE_SYS_SOCKET_H` as a new leading branch of that same
    `#if`/`#elif`/`#else` chain).

Every stub keeps the function's exact upstream signature and returns exactly
the value that function's own real implementation already returns on error:
`-1` / `SOCK_ERR` / `NULL` / `FAILURE` / `0` as appropriate, with output
parameters (`textaddr`, `addr`, `addrlen`, `error_string`, `error_code`) set
to safe empty values when the caller supplied a non-NULL pointer for them.
`php_network_getaddresses`, `php_network_connect_socket`,
`php_network_bind_socket_to_local_addr`, `php_network_connect_socket_to_host`,
and `php_network_accept_incoming` additionally set `error_string` to
"Networking is not available on this build" when the caller asked for one,
so a future PHP-level caller sees a clear, honest reason rather than a blank
error.

## Disabled functionality / shim semantics

All BSD-sockets-dependent core networking is disabled: address resolution
(`php_network_getaddresses`/`php_network_gethostbyname`), socket
connect/bind/accept (`php_network_connect_socket*`,
`php_network_bind_socket_to_local_addr`, `php_network_accept_incoming`),
socket name/peer inspection (`php_network_get_sock_name`/`get_peer_name`),
address parsing/formatting (`php_network_parse_network_address_with_port`,
`php_network_populate_name_from_sockaddr`, `php_any_addr`,
`php_sockaddr_size`). Every one fails immediately and explicitly if ever
called; none silently succeed or return fabricated data. This is not a
compatibility shim — it does not attempt to emulate any of this behavior.

Explicitly **not** disabled, since they do not need any BSD sockets header or
type (confirmed by the empirical method above):
`_php_stream_sock_open_from_socket`, `_php_stream_sock_open_host`,
`php_socket_strerror`, `php_socket_error_str`, `php_set_sock_blocking`,
`_php_emit_fd_setsize_warning`, `php_poll2`.

## Patch dependencies

None. Independent of `patches/001`–`003`; listed fourth in `patches/series`
in discovery order.

## Before / after commands and exit codes

| Command | Before | After |
|---|---|---|
| `docker compose run --rm builder sh -c "cd build/php-src && make main/network.lo"` | exit 2, "fatal error: netinet/in.h: No such file or directory" | **exit 0**, zero warnings |
| `docker compose run --rm builder sh -c "cd build/php-src && make Zend/zend.lo"` | exit 0 (unaffected by this patch; already fixed in stage 004) | exit 0 (unchanged) |
| `docker compose run --rm builder ./scripts/apply-patches.sh` | 3 patches applied | 4 patches applied, exit 0 |
| `docker compose run --rm builder ./scripts/build.sh prepare-php` | exit 0 | exit 0 (unaffected; this is a compile-time, not configure-time, fix) |

`git -C php-src status --porcelain` is empty before and after.

## Remaining failure

None yet identified for `main/network.c` or `Zend/zend.c` specifically. Not
yet attempted: any other individual object file, and the previously-known,
separate `DIR`/`opendir`/`readdir`/`closedir` family
(`Zend/zend_virtual_cwd.c`, `main/streams/plain_wrapper.c`,
`main/php_glob.c`, `main/php_scandir.c` — see reviews/004). No attempt was
made to `make` the whole tree.

## Upgrade risk

Same class of risk as prior patches: a future PHP version restructuring
`main/network.c`'s function set or signatures will make this patch fail
`--fuzz=0` and require re-derivation — likely more work to re-derive than
patches/001–003, given its size. The stub error message string ("Networking
is not available on this build") is new user-facing text with no upstream
equivalent to track; if PHP's own error string conventions change nearby, no
action is needed since this string is entirely MicroPHP's own.

## Next stage

The `DIR`/`opendir`/`readdir`/`closedir` family from reviews/004 is the next
known, independent compile blocker (`Zend/zend_virtual_cwd.c`,
`main/streams/plain_wrapper.c`, `main/php_glob.c`, `main/php_scandir.c`).
Beyond that, no other individual object files have been attempted yet, so a
full `make` attempt (or a broader sweep of individual targets) may surface
further, still-unknown causes. A new task file should specify which to
tackle next.
