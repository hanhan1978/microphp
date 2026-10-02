# Stage 227 repeat hardware review: PHP execution reproduced

## Verdict

**Milestone 1 minimal PHP execution reproduced on a second ordinary boot of the same firmware.** No reflash or source change occurred between the two runs. The real PHP 8.5 lexer/parser and Zend Engine again compiled and executed the 77-byte embedded script on Pico 2 W without external memory, printing `MICROPHP_RUNTIME_OK` once and returning success to the embed caller.

Known-good firmware implementation commit: `d4744470963b91533dec1477d8e2d0bcc07cc838`.
UF2 SHA-256: `efd419a262ea4c9f634de272cbf76ec8f8092dff6cbdf5138edfb67617d4d1c9`.
First hardware result: `reviews/229-stage-227-raw-serial.log`; review: `reviews/230-codex-review-stage-227-hardware.md`.

The unedited repeat capture is `reviews/231-stage-227-repeat-raw-serial.log`: 16,933 bytes, 181 lines, SHA-256 `19768f7eb07cd79ea08194997a388de48d48443fbbe814965b329a8b349820a3`.

## Repeat result

The repeat trace again contains the completed request-table hash insertion for both string literals, all conditional-expression completion markers, and:

```text
MICROPHP_RUNTIME_OK
MicroPHP: script executed successfully.
MicroPHP: shutting PHP down.
MicroPHP: embed_shutdown: RSHUTDOWN...
MicroPHP: embed_shutdown: RSHUTDOWN done.
MicroPHP: embed_shutdown: MSHUTDOWN...
```

There is one `MICROPHP_RUNTIME_OK`, no `MICROPHP_RUNTIME_FAILED`, no `failed to allocate memory`, and no `*** PANIC ***`. Request shutdown completed. The capture stops after module shutdown begins; it does not establish whether module shutdown completed, hung, or merely lost its final USB serial output. Do not claim complete `php_embed_shutdown()` from this evidence. Full validation script, filesystem loading, and other planned milestones remain untested.

## Next direction

Keep the current commit and UF2 as the reproducible, known-good Milestone 1 baseline. No additional source change is required to establish minimal PHP execution. Document the 33-flag quiet profile and 77-byte script as the exact validated configuration when consolidating diagnostics. If the project pursues shutdown completeness or broader PHP features next, treat each as a separate small stage with its own build and hardware trace; do not combine those changes with removal of the diagnostics that made this success observable. Per `PLAN.md`, do not automatically start the filesystem milestone from this minimal execution result.
