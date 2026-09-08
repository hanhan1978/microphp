# Stage 031 — Codex review of user-stream directory exclusion

Date: 2026-09-09

Reviewed commit: `3560562 Thirteenth porting patch: disable user-stream directory callbacks`

## Verdict

Accepted. Keep commit `3560562`.

The patch removes only the directory-facing part of PHP user-defined stream wrappers on the no-dirent target. Ordinary user-defined byte streams and their registration API remain compiled. Unsupported directory opens fail through PHP's existing `NULL dir_opener` path rather than returning fabricated results.

Proceed to excluding the built-in BSD socket transport implementation and its TCP/UDP registrations on the no-socket target as one isolated stage.

## Independent verification

`git show --check 3560562` reports no whitespace errors.

All thirteen patches apply through the official preparation path. The official PHP build was independently rerun and advances past `main/streams/userspace.c`.

It now stops at:

```text
main/streams/xp_socket.c:438:58: error: 'MSG_OOB' undeclared
main/streams/xp_socket.c:732:69: error: 'SOCK_DGRAM' undeclared
main/streams/xp_socket.c:732:82: error: 'SOCK_STREAM' undeclared
main/streams/xp_socket.c:826:69: error: 'SOCK_DGRAM' undeclared
main/streams/xp_socket.c:826:82: error: 'SOCK_STREAM' undeclared
make: *** [Makefile:1592: main/streams/xp_socket.lo] Error 1
PHP library build failed
```

The same translation unit also emits implicit-declaration warnings for `send`, `recv`, `sendto`, `recvfrom`, and `listen`. These are one BSD-socket capability gap, not separate defects.

PHP library linking, Pico firmware linking, PHP initialization, source execution, and device execution remain unverified.

## Patch review

The patch correctly uses `PHP_WIN32 || HAVE_DIRENT_H` around:

- `user_wrapper_opendir()`;
- the three directory stream callbacks;
- `php_stream_userspace_dir_ops`;
- its public declaration and identification macro.

The no-dirent `user_stream_wops.dir_opener` member is `NULL`. PHP's existing `php_stream_opendir()` path therefore reports the wrapper's directory operation as unimplemented.

The following remain available:

- `stream_wrapper_register()`;
- `stream_wrapper_unregister()`;
- `stream_wrapper_restore()`;
- ordinary stream open/read/write/seek/close/flush/cast/stat operations;
- URL stat, unlink, rename, mkdir, rmdir, and metadata callbacks.

There are no blocking review findings.

## Next isolated stage: exclude xp_socket when no socket API exists

`main/streams/xp_socket.c` is the concrete TCP, UDP, and Unix-domain socket stream implementation. It directly requires the BSD socket API. The Pico target has no `sys/socket.h`, and earlier network patches already make low-level network operations fail honestly.

The transport registry in `main/streams/transports.c` is a generic name-to-factory mechanism and can remain compiled. The target should initialize that registry with no built-in TCP/UDP socket factory.

Windows must retain `xp_socket.c` and its registrations through Winsock. Unix systems with `HAVE_SYS_SOCKET_H` must retain upstream behavior.

## Required work

1. Read every reference to:
   - `php_stream_generic_socket_factory`;
   - `php_stream_socket_ops`;
   - `php_stream_udp_socket_ops`;
   - `php_stream_unix_socket_ops`;
   - `php_stream_unixdg_socket_ops`;
   - `php_stream_xport_register("tcp"`;
   - `php_stream_xport_register("udp"`.
2. Confirm and document both build systems:
   - Unix/autoconf adds `xp_socket.c` through the `main/streams` source list;
   - Windows explicitly adds `xp_socket.c` through `win32/build/config.w32`.
3. On the Unix/autoconf path, append `xp_socket.c` only when `$ac_cv_header_sys_socket_h = yes`.
4. In shared C/header code, preserve socket factory declarations and TCP/UDP registration when either Windows support is active or `HAVE_SYS_SOCKET_H` is defined.
5. On the non-Windows, no-socket target:
   - do not compile `xp_socket.c`;
   - do not reference `php_stream_generic_socket_factory`;
   - do not register `tcp`, `udp`, `unix`, or `udg`;
   - still initialize the wrapper, filter, and generic transport hash tables;
   - make `php_init_stream_wrappers()` return `SUCCESS` after that valid empty transport initialization.
6. Preserve `main/streams/transports.c` and the generic transport registration/create API. Do not remove the transport subsystem wholesale.
7. Ensure attempts to create an unregistered TCP/UDP transport fail through the existing unknown-transport path. Do not add a factory that returns a fake connected stream.
8. Do not define fallback `MSG_*`, `SOCK_*`, socket functions, or socket structures merely to compile `xp_socket.c`.
9. Record the permanent change as one focused new patch, add it to `patches/series`, update `PORTING.md`, and add an implementation review.
10. Run whitespace checks on the patch and documentation.
11. Re-run the official `prepare-php` path.
12. Verify `main/streams/xp_socket.lo` is absent from the generated target Makefile while `main/streams/transports.lo` remains.
13. Compile `main/streams/streams.lo` and `main/streams/transports.lo` directly to catch unresolved factory references.
14. Run the official `scripts/build.sh php` path and record the next first compile or link failure without fixing it.
15. Commit one verified stage and stop for review.

## Acceptance

The stage is complete when:

- `xp_socket.lo` is absent only on non-Windows targets without `sys/socket.h`;
- Windows and socket-capable Unix builds retain their built-in socket transports;
- TCP, UDP, Unix, and UDG are not registered on the Pico target;
- stream wrapper, filter, and generic transport registries still initialize successfully;
- no unresolved socket-factory symbol remains;
- no socket constant, function, structure, connection, or success is fabricated;
- all patches apply cleanly;
- whitespace checks pass;
- the official build advances to the next real result;
- PHP library, firmware, runtime, and device states are reported accurately;
- the repository is clean after one commit.

## Scope limits

Do not implement Pico W Wi-Fi or lwIP integration in this stage.

Do not remove `transports.c` or the generic transport APIs.

Do not modify `Zend/zend_alloc.c` or `Zend/zend_fibers.c` in this stage.

Do not address the existing `VCWD_UTIME`, lock macro, integer format, or pointer-type warnings yet.

Do not add external memory, filesystem, flash, or SD support.

A later compile or link failure is acceptable when it is the first real failure after the socket implementation is cleanly excluded and is recorded without concealment.
