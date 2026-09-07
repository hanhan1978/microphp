# Stage 013 — Codex review of minimal embed SAPI rework

Date: 2026-09-08

Reviewed commit: `fcf91b8 Switch prepare-php to the minimal embed SAPI target`

## Verdict

The switch to the static embed SAPI is a valid and useful direction change. Keep commit `fcf91b8`.

This stage is not fully accepted yet because its task acceptance criteria and the generated build disagree about OPcache. Resolve that mismatch before fixing the remaining POSIX compile failures or starting the Pico link stage.

## Independently reproduced

The official command was rerun:

```sh
docker compose run --rm builder ./scripts/build.sh prepare-php
```

Result: exit 0.

The generated `build/php-src/Makefile` contains:

```make
PHP_SAPI = embed
PHP_BINARIES =
OVERALL_TARGET = libphp.la
PHP_SAPI_OBJS = sapi/embed/php_embed.lo main/internal_functions.lo
```

CLI, CGI, phpdbg, and FastCGI objects are absent. This confirms that the main SAPI direction change succeeded.

The full-make survey's nine failing targets also match `logs/full-make-embed-serial.log`:

- `ext/pcre/pcre2lib/pcre2_jit_compile.lo`
- `ext/opcache/ZendAccelerator.lo`
- `ext/spl/spl_directory.lo`
- `main/php_ini.lo`
- `main/streams/glob_wrapper.lo`
- `main/streams/userspace.lo`
- `main/streams/xp_socket.lo`
- `Zend/zend_alloc.lo`
- `Zend/zend_fibers.lo`

Compilation, linking, PHP initialization, PHP execution, and device execution remain unverified.

## Blocking review finding: OPcache is still built and registered

`tasks/006-minimal-embed-sapi.md` states that `ext/opcache/*` disappears from `PHP_GLOBAL_OBJS`, and its procedure expects OPcache to be absent.

The generated Makefile instead contains 15 OPcache objects, including:

- `ext/opcache/ZendAccelerator.lo`
- `ext/opcache/zend_accelerator_module.lo`
- `ext/opcache/zend_shared_alloc.lo`
- `ext/opcache/shared_alloc_mmap.lo`

Generated `main/internal_functions.c` also includes `zend_accelerator_module.h` and registers `phpext_opcache_ptr`.

At the same time, configure prints:

```text
No supported shared memory caching support was found when configuring opcache.
Opcache will be disabled.
```

Therefore the configure message does not describe the generated object and module-registration state. Do not treat OPcache as disabled until its objects and module registration are absent.

The final review noticed that OPcache remained, but accepted the stage despite the original acceptance condition. Correct the task/review record after the implementation is fixed.

## PCRE JIT should be excluded

Configure reports PCRE JIT enabled. The generated configure help provides the supported option:

```text
--without-pcre-jit      Disable PCRE JIT functionality
```

Milestone 1 does not need JIT, and `pcre2_jit_compile.c` is one of the current `sys/mman.h` failures. Add `--without-pcre-jit` rather than patching its mmap implementation.

OPcache JIT and OPcache as a module are separate concerns. `--disable-opcache-jit` alone is not proof that the OPcache module and its objects have left the build.

## Additional risk to track

The ARM toolchain defines `uint32_t` as `unsigned long`, while several PHP call sites use `%u` or `%d`. The survey contains format warnings in core Zend code. Width is 32 bits, but mismatched variadic format types are undefined behavior in C. Do not fix these opportunistically in the next stage; record their count and scope for a dedicated ABI review before runtime testing.

## Required direction

Perform `tasks/007-exclude-opcache-and-pcre-jit.md` as the next isolated stage.

Do not patch `sys/mman.h`, DIR/dirent, sockets, fibers, allocator behavior, or Pico SDK integration in that stage. First reduce the build graph and establish an accurate remaining-failure baseline.
