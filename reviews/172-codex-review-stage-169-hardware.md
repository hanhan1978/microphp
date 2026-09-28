# Codex review — Stage 169 hardware milestone and next direction

Date: 2026-09-28

## Verdict

**Stage 169 is accepted. PHP module initialization and request initialization
now complete on real RP2350 hardware. Execution reaches the embedded script;
the next exact failure is the 720-byte source-string copy made by
`zend_eval_stringl()`.**

Implementation commit: `505c9f7f3fcffb0d34ee6987299c00563b926148`

Approval commit: `906ba4a1060d72f7853a8ab11973fbd2856ef27a`

Hardware artifact:

- path: `/tmp/microphp-review-169/build/platform/microphp.uf2`
- SHA-256: `58dcf3620d3bb13c9e2c867924738d103c8158dfbadac95988aec0293eca8f29`
- load: verified successfully by `picotool load -v`
- target: RP2350 Pico 2 W
- capture duration: 195 seconds after USB serial enumeration
- raw transcript: `reviews/171-stage-169-raw-serial.log`
- transcript size: 21,827 bytes, 155 newline-terminated lines
- transcript SHA-256:
  `028d7ab5e8d0003039b7b00d22f4ccd4e91908571a0f1465195090de85aa423f`

## Hardware result

The eager auto-global callback loop was skipped as intended. The transcript
showed:

```text
MicroPHP: MP:HE:ARGV
MicroPHP: MP:HE:AG:B
MicroPHP: MP:HE:AUTOGLOBALS
MicroPHP: HEAP[request RINIT: after php_hash_environment]
MicroPHP: HEAP[request RINIT: after zend_activate_modules]
MicroPHP: HEAP[request RINIT: success exit]
MicroPHP: embed_init: RINIT done.
MicroPHP: PHP initialized; executing embedded script.
malloc 720 failed to allocate memory
*** PANIC ***
Out of memory
```

This proves the lazy GPCF registrations crossed the prior 48-byte `_COOKIE`
boundary while retaining the registered callbacks. More significantly, both
PHP module initialization and the complete request-startup path now succeed on
the Pico 2 W. The failure has moved from PHP initialization to the first step
of source evaluation.

## Source localization

The linked `MICROPHP_SCRIPT` symbol is `0x2bd` bytes (701 bytes including its
terminating NUL), so `strlen(MICROPHP_SCRIPT)` is 700.
`zend_eval_string()` calls `zend_eval_stringl()`, which, because `retval_ptr`
is `NULL`, immediately executes:

```c
code_str = zend_string_init(str, str_len, 0);
```

On this 32-bit target the `zend_string` header is 16 bytes. Header + 700 source
bytes + NUL is 717 bytes, rounded by the allocator to the observed 720-byte
request. This allocation occurs before `zend_compile_string()` is called.

The existing script intentionally tests functions, a closure, arrays, a loop,
strings, and arithmetic all at once. That broad script is useful after basic
execution works, but its source copy currently prevents observing even the
compiler entry. A short staged validation is the smallest reversible next
step.

## Next implementation instruction

Add one new off-by-default flag:

`MICROPHP_DIAG_MINIMAL_EVAL_SCRIPT`

Under that flag in `platform/pico/main_php.c`:

1. Use a short script that still proves parsing, bytecode execution,
   arithmetic, strict comparison, conditional selection, string output, and
   the success/failure distinction:

   ```php
   echo (2 + 2 === 4) ? "MICROPHP_RUNTIME_OK\n" : "MICROPHP_RUNTIME_FAILED\n";
   ```

   Do not include an opening `<?php` tag; `zend_eval_string()` receives PHP
   source after the open-tag position.
2. Preserve the complete existing 700-byte validation script byte-for-byte in
   the `#else` path.
3. Keep the existing `zend_eval_string()` call, bailout handling, result
   handling, shutdown path, and success/failure messages unchanged.
4. Do not change Zend string allocation, compiler data structures, arenas, VM
   stack, object store, symbol table, allocator, or stack boundary.
5. Add no new PHP-src patch. This is a direct, reversible platform diagnostic;
   document it in `PORTING.md` and update the reproducible flag example. Keep
   it off by default.

Build with all 23 Stage 169 flags plus
`MICROPHP_DIAG_MINIMAL_EVAL_SCRIPT=1`, exactly 24 active definitions. Keep both
detailed telemetry flags absent. The patch count must remain 48. Report the
exact commit, flags/count, ELF and UF2 sizes/SHA-256, unresolved symbols, the
linked minimal-script symbol size, and prior marker counts. Do not flash
hardware during implementation.

## Expected hardware discriminator

The next run should again reach `PHP initialized; executing embedded script.`
without a 720-byte allocation. Continue recording through compilation and
execution. Success requires both `MICROPHP_RUNTIME_OK` and
`MicroPHP: script executed successfully.`. Preserve any allocation failure,
bailout, compile failure, shutdown output, or new last boundary exactly. Do
not combine another memory change.
