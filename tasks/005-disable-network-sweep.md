# Stage 005 (tasks): Sweep the remaining BSD-sockets-dependent files

Review reviews/005-disable-network-core.md and reviews/007-full-make-survey.md
before starting. Work only on this stage.

## Starting point

A full `docker compose run --rm builder sh -c "cd build/php-src && make -k -j1"`
sweep (reviews/007) found 41 failing compile targets across five independent
cause categories. This stage tackles the largest and already-understood one:
BSD sockets, the same root cause `patches/004-disable-network-core.patch`
already resolved for `main/network.c` alone. The following files fail with
their *own*, independent references to `sys/socket.h`/`netinet/in.h`/
`netdb.h`/`arpa/inet.h`/`AF_UNIX`/`MSG_OOB`/`SOMAXCONN`, confirmed via a
clean serial (`-j1`) build log so error-to-file attribution is reliable:

- `ext/standard/dns.c`
- `ext/standard/net.c`
- `ext/standard/file.c`
- `ext/standard/ftp_fopen_wrapper.c`
- `ext/standard/http_fopen_wrapper.c`
- `ext/standard/proc_open.c`
- `main/fastcgi.c`
- `main/fopen_wrappers.c`
- `main/php_open_temporary_file.c`
- `main/streams/xp_socket.c`
- `sapi/cgi/cgi_main.c`
- `ext/opcache/ZendAccelerator.c`
- `ext/standard/basic_functions.c`

Nine of these directly `#include` one or more of `sys/socket.h`/
`netinet/in.h`/`netdb.h`/`arpa/inet.h`/`netinet/tcp.h` unconditionally
(confirmed by grep). Three (`ext/standard/proc_open.c`,
`main/streams/xp_socket.c`, `sapi/cgi/cgi_main.c`) use `AF_UNIX`/`MSG_OOB`/
`SOMAXCONN` directly without their own include, relying on a header that no
longer provides these constants on this target — each needs individual
investigation.

## Objective

Get as many of these 13 files compiling as reasonably possible using the
same disable-with-explicit-failure discipline already proven in
`patches/004` and `patches/005`, without inventing working network behavior.
This is one semantic unit (the sockets gap, swept across its remaining
occurrences), so it is fine for the result to land as one patch — or a small
number of patches if some files turn out to need a genuinely different
approach. It is fully acceptable to resolve fewer than all 13 if a file
reveals something unrelated to sockets, or a problem large enough to warrant
its own separate stage — state that plainly rather than forcing it in.

## Procedure

1. Read PLAN.md, AGENTS.md, PORTING.md, this file, and the reviews above.
   Inspect `git status` and `git diff`.
2. Reconfirm the baseline: `docker compose run --rm builder ./scripts/build.sh
   prepare-php` exits 0.
3. For each file with a direct unconditional include, guard it behind
   `HAVE_SYS_SOCKET_H` (or the specific `HAVE_*` for that exact header),
   matching the precedent in `main/network.c`/`main/php_network.h`. Recompile
   each file individually (one `make <file>.lo` at a time — do not batch with
   `-j` for files you haven't isolated yet, since parallel output
   interleaving makes error attribution unreliable, as seen in this stage's
   own investigation) to find its *real* remaining error list — do not guess
   from reading the file alone.
4. Disable exactly what the compiler flags, function by function or block by
   block, using the narrowest reasonable scope. Every disabled function must
   keep its exact upstream signature and fail with its own normal
   error-return value (matching what it already returns on a real error
   upstream) — never a fabricated success. Reuse the wording/pattern already
   established in `patches/004-disable-network-core.patch` (e.g. setting
   `error_string` to a clear "Networking is not available on this build"
   message where a function already supports one).
5. For `ext/standard/proc_open.c`, `main/streams/xp_socket.c`, and
   `sapi/cgi/cgi_main.c`, find exactly where `AF_UNIX`/`MSG_OOB`/`SOMAXCONN`
   are used and what feature that code implements before deciding how to
   guard it — do not assume it mirrors the include-guard shape of the other
   ten files.
6. After each file compiles, move to the next. Recreate `build/php-src` via
   `scripts/apply-patches.sh` whenever testing the accumulated patch set
   together.
7. Record the result(s) in `reviews/008-disable-network-sweep.md` (or the
   next free review number) and update `PORTING.md`'s Current state.
8. Commit only verified work and the review record(s), report the SHA(s),
   then STOP.

## Acceptance

Each file addressed in this stage compiles (`make <file>.lo` exits 0)
without inventing working network behavior — every disabled path documented
and confirmed to fail explicitly if reached. It is acceptable to resolve
fewer than all 13 files if a genuinely independent or oversized cause
appears — state it plainly. This does not count as full PHP compilation,
linking, or actual-device execution success. The other four cause categories
from reviews/007 (`int32_t`/`uint32_t` conflicts, `sys/mman.h`, the
remaining `DIR`/`dirent` occurrences, and the signal/pthread/syslog
singletons) are explicitly out of scope for this stage.
