# Codex review — Stage 165 hardware localization and next direction

Date: 2026-09-28

## Verdict

**Stage 165 is accepted. The reduced symbol table is proven on hardware: the
`_GET` symbol-table update and `_POST` callback complete. The next exact
failure is the 48-byte empty HashTable allocation for `_COOKIE`.**

Implementation commit: `5d7f94b778cbaec28373c343975a3575a3cc5718`

Approval commit: `cc0fa29ee59ffc9aef65feb58d528f947d3c1004`

Hardware artifact:

- path: `/tmp/microphp-review-165/build/platform/microphp.uf2`
- SHA-256: `78e70f79d05f1bbe1f801e995b754f33d7176df9628e4a539ee37a2043635a72`
- load: verified successfully by `picotool load -v`
- target: RP2350 Pico 2 W
- capture duration: 195 seconds after USB serial enumeration
- raw transcript: `reviews/167-stage-165-raw-serial.log`
- transcript size: 21,016 bytes, 157 newline-terminated lines
- transcript SHA-256:
  `fc821a08c7ca02304c95faaed2f20dfea3c5e0728d753ae11720b9f24dc224ae`

## Hardware result

The established path completed through `zend_activate: success exit` and the
new markers localized request initialization exactly:

```text
MicroPHP: MP:HE:ARGV
MicroPHP: MP:HE:AG:B
MicroPHP: MP:AG:B
MicroPHP: _GET
MicroPHP: MP:AG:G:B
MicroPHP: MP:AG:G:ARR
MicroPHP: MP:AG:G:UP:B
MicroPHP: MP:AG:G:UP:A
MicroPHP: MP:AG:A
MicroPHP: MP:AG:B
MicroPHP: _POST
MicroPHP: MP:AG:A
MicroPHP: MP:AG:B
MicroPHP: _COOKIE
malloc 48 failed to allocate memory
*** PANIC ***
```

`MP:AG:G:UP:A` proves the initial-capacity-8 `EG(symbol_table)` completed its
first real allocation and `_GET` insertion. `_POST` also returned. The failure
occurs inside `_COOKIE` before its callback returns.

## Source localization

`php_auto_globals_create_cookie()` calls
`sapi_module.treat_data(PARSE_COOKIE, NULL, NULL)`. The default handler enters
the `PARSE_COOKIE` case and immediately calls `array_init(&array)`. `array_init`
expands to `zend_new_array(0)`, and `_zend_new_array_0()` performs:

```c
HashTable *ht = emalloc(sizeof(HashTable));
```

The observed 48-byte allocation is therefore the empty `_COOKIE` HashTable
object itself. There is no cookie data on this embed target; the allocation is
only happening because `_GET`, `_POST`, `_COOKIE`, and `_FILES` are registered
with hard-coded `jit = 0`, making them eager even though Zend already supports
callback-backed JIT auto globals.

## Next implementation instruction

Add one new off-by-default flag:

`MICROPHP_DIAG_LAZY_GPCF_AUTO_GLOBALS`

Under that flag, in `php_startup_auto_globals()`:

1. Change only the `jit` argument of the `_GET`, `_POST`, `_COOKIE`, and
   `_FILES` `zend_register_auto_global()` calls from `0` to `1`.
2. Preserve all four original calls byte-for-byte in the `#else` path.
3. Do not change their names, callbacks, callback bodies, registration order,
   the `_SERVER`/`_ENV`/`_REQUEST` registrations, `PG(auto_globals_jit)`,
   symbol-table capacity, HashTable code, allocator, or stack boundary.
4. Do not remove these superglobals. Zend's existing auto-global lookup must
   still invoke the same callback on first access, so a PHP script that uses
   one receives the normal array; this change only defers creation.
5. Keep all Stage 165 boundary markers active. The existing
   `MP:HE:AUTOGLOBALS` marker and `request RINIT: after
   php_hash_environment` report are the hardware discriminator; add no new
   marker unless compilation requires a declaration adjustment.
6. Add patch 048 after the existing 47 patches. Update the series,
   `PORTING.md`, and reproducible flag example. Keep the behavior off by
   default.

Build with all 22 Stage 165 flags plus
`MICROPHP_DIAG_LAZY_GPCF_AUTO_GLOBALS=1`, exactly 23 active definitions. Keep
both detailed telemetry flags absent. Report the commit, 48-patch order/count,
flag list/count, ELF/UF2 sizes and SHA-256, unresolved symbols, and prior
marker counts. Do not flash hardware during implementation.

## Expected hardware discriminator

On the next run, the eager callback loop should skip `_GET`, `_POST`,
`_COOKIE`, and `_FILES`; the already-JIT `_SERVER`, `_ENV`, and `_REQUEST`
should remain deferred under the current configuration. Therefore
`zend_activate_auto_globals()` should return, producing
`MP:HE:AUTOGLOBALS` followed by `request RINIT: after
php_hash_environment`. Continue recording through the rest of request startup,
PHP evaluation, success output, or the next exact failure. Do not combine this
with another memory reduction.
