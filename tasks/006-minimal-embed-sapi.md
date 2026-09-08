# Stage 006 (tasks): Switch to the minimal embed SAPI build target

Review reviews/011-codex-direction-review.md before starting. Work only on
this stage.

## Starting point

reviews/011 found that `scripts/build.sh prepare-php` has been configuring
PHP with no SAPI selection at all, which defaults to building the CLI, CGI,
and phpdbg standalone binaries (`PHP_SAPI = none`, `PHP_BINARIES = cli
phpdbg cgi` in the generated Makefile). None of these will ever ship in
Pico firmware — the actual target is a custom, minimal SAPI embedded
directly into `platform/pico`'s C `main()`, matching PLAN.md's Milestone 1.
Chasing `make -k` failures across CLI/CGI/phpdbg/FastCGI (as
patches/004-008 partly did for the sockets/DIR/int32/syslog categories)
risks spending effort on code that will never be linked into the firmware.

A manual test reconfigure with
`--enable-embed=static --disable-cli --disable-cgi --disable-phpdbg`
(kept alongside the existing `--disable-all --without-libxml`) confirmed:

- `PHP_SAPI` becomes `embed`, `PHP_BINARIES` becomes empty — a static
  `libphp.a` is produced instead of standalone executables.
- `main/fastcgi.c`, `sapi/cgi/cgi_main.c`, and `sapi/phpdbg/*` disappear from
  `PHP_GLOBAL_OBJS` entirely.
- Everything patches/004 (`main/network.c`), 005 (DIR family), 006 (sockets
  sweep: `dns.c`, `net.c`, `file.c`, etc.), 007 (`timelib.h`), and 008
  (syslog) touched is **still present** in the object list — that work was
  not wasted and remains necessary for this minimal build too.
- `main/streams/xp_socket.c` and `main/php_ini.c` (both previously deferred
  or left as known-remaining causes) are also still present.

**Correction (see reviews/013-codex-review-embed-rework.md and
reviews/014-exclude-opcache-and-pcre-jit.md):** the claim above that
`ext/opcache/*` disappears from `PHP_GLOBAL_OBJS` was wrong — it was based
on a truncated terminal dump of the object list during the manual test and
was never actually verified by grepping for `ext/opcache`. In fact OPcache's
15 object files and its `phpext_opcache_ptr` module registration remained
in the generated build through Stage 012, unaffected by the SAPI/binary
changes — OPcache has no configure-time enable/disable flag of its own and
was registered unconditionally by `ext/opcache/config.m4` regardless of
`--disable-all` or SAPI selection. This was caught in the Stage 013 review
and fixed in Stage 014 with a small `patches/009-exclude-opcache-no-shm.patch`.

## Objective

Make the embed-SAPI, no-CLI/CGI/phpdbg configuration the project's official
`prepare-php` entry point, verify the already-accepted patches still apply
and the already-fixed files still compile under it, and get an updated,
accurate picture of what compile work actually remains for a real firmware
build. Do not attempt to fix any new causes in this stage — this is a
reconfiguration and re-baselining stage only, per reviews/011's explicit
prohibition on new CLI/CGI/phpdbg/FastCGI/OPcache patches.

## Procedure

1. Read PLAN.md, AGENTS.md, PORTING.md, this file, and
   reviews/011-codex-direction-review.md.
2. Update `scripts/build.sh`'s `prepare-php` stage to add
   `--enable-embed=static --disable-cli --disable-cgi --disable-phpdbg` to
   the `./configure` invocation, alongside the existing flags. Keep
   `CC`/`CXX`/`CFLAGS`/`LDFLAGS` unchanged.
3. Run `docker compose run --rm builder ./scripts/build.sh prepare-php` and
   confirm it still exits 0, and confirm via the generated Makefile that
   `PHP_SAPI = embed` and `PHP_BINARIES` is empty.
4. Re-apply all eight accepted patches via the same command (this happens
   automatically as part of prepare-php) and confirm none fail to apply.
5. Recompile every file previously confirmed working
   (`Zend/zend.lo`, `Zend/zend_virtual_cwd.lo`, `main/network.lo`, the DIR
   family, the sockets-sweep files, the int32-affected files, the
   syslog-affected files) to confirm they still compile cleanly under the
   new configuration.
6. Run a fresh `make -k -j1` full-tree survey (same method as
   reviews/007) under this new minimal configuration and record the new,
   smaller failure list and its categories — expect `sys/mman.h` and the
   remaining `DIR`/`dirent` occurrences to still appear;
   `main/fastcgi.c`/`sapi/cgi/cgi_main.c`/`sapi/phpdbg/*`/`ext/opcache/*`
   should no longer appear at all.
7. Record the result in `reviews/012-minimal-embed-sapi.md` and update
   `PORTING.md`'s Current state, including the updated failure count/list.
8. Commit only verified work and the review record, report the SHA, then
   STOP.

## Acceptance

`scripts/build.sh prepare-php` exits 0 with `PHP_SAPI = embed` and no
`PHP_BINARIES`, all eight existing patches still apply cleanly, all
previously-confirmed files still compile, and a fresh full-tree survey
under this configuration is recorded showing the updated (expected smaller)
remaining-work picture. This does not count as full compilation, linking,
initialization, execution, or on-device success — those remain separately
tracked per reviews/011's completion criteria. Do not fix any newly
discovered or previously-known failure in this stage; that is deliberately
left for the next stage(s), scoped only to what actually belongs in the
firmware per reviews/011.
