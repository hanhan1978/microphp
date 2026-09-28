# Codex review — Stage 157 hardware validation and next direction

Date: 2026-09-28

## Verdict

**Stage 157 is accepted. The reduced Zend object store succeeds on hardware,
executor initialization completes, and the next exact blocker is the
2,048-byte first allocation of `EG(symbol_table)`.**

Implementation commit: `0005d06af5a0c89018bfebe468d256122d99050f`

Approval commit: `c12e4d60c3f86f36b4f9a9065447cfe30efa610a`

Hardware artifact:

- path: `/tmp/microphp-review-157/build/platform/microphp.uf2`
- SHA-256: `d0b8cd82c90568b3f41b0dca01cd1ba5142797345fb08c30d495a187aa61313b`
- load: verified successfully by `picotool load -v`
- target: RP2350 Pico 2 W
- capture duration: 190 seconds after USB serial enumeration
- raw transcript: `reviews/159-stage-157-raw-serial.log`
- transcript size: 20,749 bytes, 144 newline-terminated lines
- transcript SHA-256:
  `b91ee0d4d44a4469949e7dda7425d272412cca2c1be2b5d3ce669d796c54d58d`

## Hardware result

The established compiler sequence completed through `MP:ZA:IC:A`. Both
executor discriminators then appeared in order:

```text
MicroPHP: MP:IE:VMSTACK
MicroPHP: MP:IE:OBJSTORE
```

The transcript continued through:

```text
MicroPHP: HEAP[zend_activate: after init_executor]
MicroPHP: HEAP[zend_activate: success exit]
```

This proves the 256-byte initial object-store array succeeded and that the
whole of `init_executor()` and `zend_activate()` completed on real hardware.
Request startup then advanced through SAPI activation, timeout setup, response
header initialization, and output-buffer initialization. The last boundary was:

```text
MicroPHP: HEAP[request RINIT: before php_hash_environment]
malloc 2048 failed to allocate memory
```

No `after php_hash_environment` marker appeared.

## Source localization

`php_hash_environment()` first clears `PG(http_globals)`. Because this embed
SAPI is invoked as `php_embed_init(0, NULL)`, `php_build_argv(NULL, NULL)`
returns without inserting argc/argv. It then calls
`zend_activate_auto_globals()`.

`_GET`, `_POST`, and `_COOKIE` are registered as eager auto globals. The first
callback creates its array and calls `zend_hash_update(&EG(symbol_table), ...)`.
`EG(symbol_table)` was initialized earlier in `init_executor()` with:

```c
zend_hash_init(&EG(symbol_table), 64, NULL, ZVAL_PTR_DTOR, 0);
```

That initialization is lazy, so the first update calls
`zend_hash_real_init_mixed_ex()`. On this 32-bit target:

- `sizeof(zval)` = 16
- `sizeof(zend_ulong)` = 4
- `sizeof(zend_string *)` = 4
- therefore `sizeof(Bucket)` = 24
- the hash index area uses two 4-byte entries per table slot
- `HT_SIZE_EX(64, HT_SIZE_TO_MASK(64))` = `64 × (24 + 8)` = 2,048 bytes

This exactly matches the hardware failure. Zend's normal HashTable resize path
already doubles `nTableSize` when necessary, so reducing the initial capacity
preserves growth behavior.

## Next implementation instruction

Add one new off-by-default diagnostic flag:

`MICROPHP_DIAG_SMALL_SYMBOL_TABLE`

Under that flag, in `Zend/zend_execute_API.c` inside `init_executor()`:

1. Replace only:

   `zend_hash_init(&EG(symbol_table), 64, NULL, ZVAL_PTR_DTOR, 0);`

   with:

   `zend_hash_init(&EG(symbol_table), 8, NULL, ZVAL_PTR_DTOR, 0);`

2. Preserve the original 64-capacity call byte-for-byte in the `#else` path.
3. Do not change HashTable allocation, lookup, insertion, resize, destruction,
   bucket layout, or the initial sizes of any other table.
4. Immediately after `zend_activate_auto_globals()` returns in
   `php_hash_environment()`, emit one allocation-free compact marker:
   `MP:HE:AUTOGLOBALS`. Guard its declaration and call with the same new flag,
   and ensure the diagnostics-off source path remains unchanged.
5. Add patch 046 after the existing 45 patches. Update the series,
   `PORTING.md`, and the reproducible flag example. Keep the new behavior off
   by default.

Build the next quiet candidate with the twenty Stage 157 flags plus
`MICROPHP_DIAG_SMALL_SYMBOL_TABLE=1`, exactly 21 active definitions. Keep both
detailed telemetry flags absent.

Perform a clean RP2350 build and report the exact commit, 46-patch order/count,
flag list/count, ELF sizes, UF2 size/SHA-256, unresolved symbols, both executor
markers, `MP:HE:AUTOGLOBALS`, and all established compiler markers. Do not
flash hardware during implementation.

## Expected hardware discriminator

The next run should again reach `MP:IE:VMSTACK`, `MP:IE:OBJSTORE`, and
`zend_activate: success exit`. If the reduced symbol table crosses the current
boundary, `MP:HE:AUTOGLOBALS` and the existing
`request RINIT: after php_hash_environment` report should appear. Continue
recording through request startup, PHP evaluation, successful runtime output,
or the next exact failure. Do not combine this with another memory reduction.
