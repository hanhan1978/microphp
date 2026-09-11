# Stage 73 Codex Review: SPL omission candidate

Date: 2026-09-11

## Verdict

Accepted for hardware validation.

Commit `6dd5915` implements the requested isolated SPL omission correctly. No blocking code or build defect was found.

## What was checked

- `MICROPHP_DIAG_SKIP_SPL_MODULE` is off by default.
- The registration skip matches the exact module name `SPL`.
- The branch emits the diagnostic heap marker, advances the module pointer exactly once, and continues the existing loop safely.
- SPL's own source, generated tables, and lifecycle functions are unchanged and remain compiled.
- SPL depends on json; json and the other retained modules do not depend on SPL.
- Wider-tree SPL dependents are not present in this firmware.
- The embedded validation script uses no SPL API.
- Date omission, curated standard functions, Reflection omission, and the dependency-preserving minimal uri lifecycle remain unchanged.
- `git show --check 6dd5915` is clean.

## Independent build

All 27 patches were applied to a clean pinned PHP 8.5 tree. A complete candidate build succeeded with these five flags:

- `MICROPHP_DIAG_SKIP_DATE_MODULE=1`
- `MICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1`
- `MICROPHP_DIAG_SKIP_REFLECTION_MODULE=1`
- `MICROPHP_DIAG_MINIMAL_URI_MODULE=1`
- `MICROPHP_DIAG_SKIP_SPL_MODULE=1`

All five appeared in the actual `main/main.c` compiler invocation. The PHP embed library and Pico 2 W firmware linked successfully. The final ELF contains no unresolved symbols and retains the allocator/heap telemetry symbols.

Independent ELF size, matching the Stage 73 report exactly:

- text: 2,357,460 bytes
- data: 0 bytes
- bss: 93,636 bytes
- total: 2,451,096 bytes

Independent UF2 SHA-256:

`aeab45abafc89175358f2c2c0c8a556b8f1556fce835b66592b8c76dc6f4f3fe`

The Stage 73 report records a different UF2 hash despite the exact same ELF size. This repeats the known firmware reproducibility issue. Use the independent hash above to identify the image for the next hardware run; reproducibility remains separate technical debt.

## Next instruction: hardware validation

Flash the independently built `build/platform/microphp.uf2` to the Raspberry Pi Pico 2 W and capture the complete serial transcript from reset through the final stop or success marker.

Confirm and record:

1. Date, Reflection, and SPL skip markers.
2. Completion and heap readings for Core, pcre, hash, json, random, and minimal uri.
3. Completion of overall module startup.
4. Request startup and embedded-script evaluation output.
5. Every `MICROPHP_CHECK_OK` or failure line and the exact final runtime marker.
6. The final available heap/headroom if reported.

Preserve the raw transcript under `reviews/` and summarize the important readings.

If a new boundary appears, make no runtime change in the hardware-evidence commit. Record its exact phase, allocation failure, and last heap reading for the next review.

If `MICROPHP_RUNTIME_OK` appears, stop feature reduction. The next implementation stage should turn the proven feature selection into maintained build configuration, remove diagnostic-only startup telemetry, and retain one concise runtime headroom check.
