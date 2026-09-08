# Stage 017 — Codex review of the Pico embed integration boundary

Date: 2026-09-08

Reviewed commit: `91420d7 Implement the Pico firmware integration boundary (reviews/015)`

## Verdict

Keep commit `91420d7`. It establishes a useful and correctly scoped integration boundary:

- the official `scripts/build.sh php` path now exists;
- a separate Pico SDK `microphp` target exists;
- the standard embed SAPI is used without inventing an unnecessary replacement;
- PHP, firmware, initialization, execution, and device states are reported separately;
- the real build stops at the first reachable known error instead of hiding it with broad POSIX stubs.

The stage is conditionally accepted. Before fixing the reachable DIR/dirent error, correct the execution-status handling and the heap-verification claim described below.

## Independent reproduction

The following command was rerun:

```sh
docker compose run --rm builder ./scripts/build.sh php
```

It reproduced the documented first failure:

```text
ext/spl/spl_directory.c:1468: error: 'DT_DIR' undeclared
ext/spl/spl_directory.c:1470: error: 'DT_REG' undeclared
PHP library build failed.
PHP objects compiled: partial. PHP library linked: no.
```

The CMake firmware step was not reached. PHP library linking, Pico firmware linking, PHP initialization, PHP source execution, and device execution remain unverified.

The repository and php-src worktrees were clean after review.

## Required correction 1: do not report failed evaluation as success

`platform/pico/main_php.c` currently ignores the return value from:

```c
zend_eval_string(MICROPHP_SCRIPT, NULL, "MicroPHP main.php");
```

It also uses `zend_first_try` without a `zend_catch` branch. A normal `FAILURE` return or a Zend bailout therefore falls through to:

```text
MicroPHP: script execution finished
```

That message can report success when compilation or execution failed. This conflicts with the repository rule against unconditional success treatment.

The next stage must:

1. initialize an evaluation result to `FAILURE`;
2. assign the return value of `zend_eval_string()`;
3. use `zend_catch` to record a bailout explicitly;
4. print distinct messages for successful evaluation, ordinary failure, and bailout;
5. call `php_embed_shutdown()` only after successful PHP initialization, while documenting the chosen behavior after a bailout;
6. keep PHP initialization, evaluation, and device observation as separate states.

Do not replace evaluation with a success stub.

## Required correction 2: narrow the heap claim to what was verified

`reviews/016-pico-embed-integration.md` says the Stage 0 probe already proved a working Pico SDK malloc/`_sbrk` path. It did not.

The Stage 0 probe only calls `puts()` and `sleep_ms()`. It does not call `malloc()`, `free()`, or `_sbrk()`, and its linked ELF does not contain those symbols because they were not needed.

Source inspection during this review confirmed that Pico SDK 2.3.1 provides a weak newlib `_sbrk(int incr)` in `pico_clib_interface/newlib_interface.c`. It starts at linker symbol `end` and checks growth against `__StackLimit`. The standard linker script also defines the heap region in internal RAM. This supports the proposed design, but it is source evidence rather than a completed MicroPHP link or runtime test.

Correct the documentation to say:

- Pico SDK's internal-RAM `_sbrk` implementation and linker symbols were inspected;
- the Stage 0 probe did not exercise malloc;
- symbol selection at the final MicroPHP link remains unverified;
- allocation success and usable headroom remain unverified on device.

## Next isolated stage

Perform only the two corrections above and add a small allocator-link probe before changing PHP's DIR behavior.

The allocator probe should:

1. remain a separate Pico SDK target or a clearly isolated extension of the existing platform probe;
2. call `malloc()`, write through the allocated memory, and call `free()`;
3. build without `--specs=nosys.specs`;
4. produce an ELF and map;
5. use `arm-none-eabi-nm` and the map to identify which `_sbrk` implementation was selected;
6. record Flash/RAM size;
7. state clearly that successful compilation/linking is not device execution;
8. avoid claiming allocation works at runtime until the board has executed it.

Update `reviews/016-pico-embed-integration.md` or add a clearly linked correction note. Record the work in a new review and commit it as one isolated stage.

## Scope limits for that stage

Do not modify `ext/spl/spl_directory.c`, other DIR/dirent code, socket streams, mmap handling, fibers, or Zend allocation internals.

Do not attempt to make `libphp.a` link by adding unrelated stubs.

Do not flash hardware unless the user explicitly makes the board available and requests it.

Do not add external RAM or external Flash.

Stop after the execution-status correction, documentation correction, allocator probe link evidence, review record, and one verified commit.

## Direction after the correction stage

Once the correction stage is reviewed, investigate the now-proven reachable `ext/spl/spl_directory.c` dependency as its own cause.

Before patching it, determine whether SPL directory classes can be excluded from registration and the build while retaining the required PHP 8.5 lexer/parser/Zend functionality. Prefer removing unreachable filesystem functionality from the minimal build graph. If PHP core requires the source, implement explicit unsupported behavior for directory operations without fabricating entries or success.

Do not combine that DIR decision with the correction stage above.
