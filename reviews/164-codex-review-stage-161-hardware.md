# Codex review — Stage 161 hardware result and next direction

Date: 2026-09-28

## Verdict

**Stage 161 changed the former failure mode, but hardware success is not yet
proven. Keep the small symbol-table candidate and add allocation-free boundary
markers only. Do not add another memory reduction.**

Implementation commit: `246e04455542bb62f095e6aef1b7731797d7ff82`

Approval commit: `0a880cacf505d1b63dd9b46db864d988c8075234`

Hardware artifact:

- path: `/tmp/microphp-review-161/build/platform/microphp.uf2`
- SHA-256: `2f096dc375920c6f7a27a8819c0a36ab212a3f83b65e923b13cb922bd23ba01c`
- load: verified successfully by `picotool load -v`
- target: RP2350 Pico 2 W
- capture duration: 190 seconds after USB serial enumeration
- raw transcript: `reviews/163-stage-161-raw-serial.log`
- transcript size: 20,632 bytes, 139 newline-terminated lines
- transcript SHA-256:
  `4d3dfad00f6b692db396c3f08f4cf3975227963c1c46925b5ee777a360e407d0`

## Hardware result

The established startup path was reproduced through all compiler markers,
`MP:IE:VMSTACK`, `MP:IE:OBJSTORE`, `init_executor()`, and
`zend_activate: success exit`. Request startup again reached:

```text
MicroPHP: HEAP[request RINIT: before php_hash_environment]: ...
```

The previous Stage 157 run then printed `malloc 2048 failed to allocate
memory` and panicked. Stage 161 printed neither that allocation failure nor a
panic. It also printed none of the following:

- `MP:HE:AUTOGLOBALS`
- `request RINIT: after php_hash_environment`
- `MICROPHP_RUNTIME_OK`

The serial transcript remained unchanged for the rest of the 190-second
capture. The USB CDC device remained enumerated.

This is evidence that reducing `EG(symbol_table)` from 64 to 8 changed the
former exact 2,048-byte failure path. It is not evidence that
`zend_activate_auto_globals()` returned. The board stopped silently somewhere
inside `php_hash_environment()` before the new post-autoglobals marker.

## Why the next step is instrumentation

At this point, `php_hash_environment()` contains three broad operations:

1. clear `PG(http_globals)`;
2. call `php_build_argv(NULL, NULL)` (expected to return immediately for
   `php_embed_init(0, NULL)`);
3. call `zend_activate_auto_globals()`, which invokes eager auto-global
   callbacks and their array/symbol-table operations.

The current marker is only after all of step 3. A silent stop cannot identify
the callback or operation. Inferring another allocation and reducing it now
would combine diagnosis with an unproven behavioral change.

## Next implementation instruction

Add one new off-by-default, allocation-free marker flag:

`MICROPHP_DIAG_AUTOGLOBAL_BOUNDARIES`

Keep all 21 Stage 161 flags, including
`MICROPHP_DIAG_SMALL_SYMBOL_TABLE=1`, unchanged. Add no memory reduction.

Under the new flag:

1. In `php_hash_environment()` emit:
   - `MP:HE:ARGV` immediately after `php_build_argv(NULL, NULL)` returns;
   - `MP:HE:AG:B` immediately before `zend_activate_auto_globals()`.
2. In `zend_activate_auto_globals()`, immediately around every armed,
   non-JIT callback, emit only allocation-free markers in this order:
   - `MP:AG:B`;
   - the auto-global's existing interned name via
     `microphp_compact_marker(ZSTR_VAL(auto_global->name))`;
   - invoke the callback unchanged;
   - `MP:AG:A` after it returns.
   This makes the last printed name identify the callback without allocating a
   formatted string.
3. In `php_auto_globals_create_get()`, add fixed compact markers at these exact
   boundaries:
   - `MP:AG:G:B` on entry;
   - `MP:AG:G:ARR` after the `treat_data(PARSE_GET, ...)` or fallback
     `array_init()` branch has completed;
   - `MP:AG:G:UP:B` immediately before
     `zend_hash_update(&EG(symbol_table), ...)`;
   - `MP:AG:G:UP:A` immediately after that update returns.
4. Reuse `microphp_compact_marker()` with declarations guarded so the new flag
   compiles independently. Do not allocate, format, copy, or concatenate
   marker text.
5. Do not modify auto-global order, armed/JIT decisions, callbacks, arrays,
   symbol-table capacity, HashTable behavior, allocator behavior, stack
   boundary, or any other memory size.
6. Add patch 047 after the existing 46 patches. Update the series,
   `PORTING.md`, and reproducible flag example. Keep it off by default.

Build with the 21 Stage 161 flags plus
`MICROPHP_DIAG_AUTOGLOBAL_BOUNDARIES=1`, exactly 22 active definitions. Keep
both detailed telemetry flags absent. Report commit, patch order/count, flags,
ELF/UF2 sizes and SHA-256, unresolved symbols, and exact occurrence counts for
all new fixed marker strings plus the prior markers. Do not flash hardware in
the implementation stage.

## Expected hardware discriminator

The next hardware transcript should at least show `MP:HE:ARGV` and
`MP:HE:AG:B`. The last `MP:AG:B` plus following auto-global name identifies
the callback entered. The four GET-specific markers then distinguish array
creation/treatment from the first symbol-table update. If `MP:AG:G:UP:A`
appears, the reduced symbol-table allocation succeeded and the stop belongs to
a later auto-global. Preserve the full transcript and stop for review before
changing memory behavior.
