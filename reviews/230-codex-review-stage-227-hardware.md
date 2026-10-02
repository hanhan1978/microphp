# Stage 227 hardware review: first PHP execution on Pico 2 W

## Verdict

**Milestone 1's core execution criterion is met for the 77-byte diagnostic script.** The real PHP 8.5 lexer/parser and Zend Engine parsed, compiled, and executed an embedded PHP expression on Raspberry Pi Pico 2 W without external memory. The device printed `MICROPHP_RUNTIME_OK` exactly once and the embed caller reported `script executed successfully.` The smaller request intern table resolved the previously observed first-insertion failure.

Firmware implementation commit: `d4744470963b91533dec1477d8e2d0bcc07cc838`.
Approval commit: `6f9c68e`.
Flashed 33-flag UF2 SHA-256: `efd419a262ea4c9f634de272cbf76ec8f8092dff6cbdf5138edfb67617d4d1c9`.

The unedited `reviews/229-stage-227-raw-serial.log` is 16,891 bytes, 179 lines, SHA-256 `46f5e18d63dc44616bbf38fc1275d511d98975ef4e4c1e8ddf40ca17430623a1`.

## Hardware evidence

The previously failing request-table insertion now completes for both string literals in the conditional expression:

```text
MP:NSR:ADD:B
MP:AIS:HASH:B
MP:AIS:HASH:A
MP:NSR:ADD:A
MP:IL:STR:A
...
MP:AIS:HASH:B
MP:AIS:HASH:A
...
MP:CEX:A
MP:CE:EXPR:A
MP:CTS:STMT:A
MP:ZC:STMT:A
MICROPHP_RUNTIME_OK
MicroPHP: script executed successfully.
```

The raw log contains two `MP:AIS:HASH:A` markers, one `MICROPHP_RUNTIME_OK`, no `MICROPHP_RUNTIME_FAILED`, no `failed to allocate memory`, and no `*** PANIC ***`. The PHP script tests arithmetic (`2 + 2 === 4`), a conditional expression, string literals, and `echo`. This demonstrates actual PHP source execution, not merely startup or a C-printed success string: `MICROPHP_RUNTIME_OK` is produced by the embedded PHP source, while the separate `script executed successfully.` line is printed by the C embed caller after `zend_eval_string()` returns success.

The capture continues through `embed_shutdown: RSHUTDOWN done.` and then ends without a newline. It does **not** show `PHP shut down.` or the final halted loop, so complete module shutdown is not verified. This does not negate source execution. The 700-byte full validation script, filesystem loading, Wi-Fi/BLE, and repeatability across boots are not yet tested. The current result uses the 77-byte diagnostic script and the quiet 33-flag profile.

## Next direction

Preserve commit `d474447` and the flashed UF2 as a known-good Milestone 1 execution baseline. Do not make another memory-size change based on this successful trace. The next useful validation is a **repeat hardware boot of the same UF2** with a fresh serial capture, to confirm reproducibility and see whether more of shutdown is observable; no Claude Code source change is needed for that check. After the repeat result is reviewed, plan a separate small stage to document a stable minimal build profile and decide which diagnostic markers can be removed without losing the working behavior. Do not automatically move into filesystem or broader PHP feature work based on this one minimal script.
