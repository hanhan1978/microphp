# Stage 61 Codex Review: Date omission and curated standard functions

Date: 2026-09-11

## Verdict

Accepted for hardware validation.

Commit `f058604` is internally consistent and builds successfully from a clean PHP source tree with all 24 patches. I found no blocking code defect in the date-module diagnostic omission, curated standard function table, or generic MINIT heap reporting.

## What was checked

- `MICROPHP_DIAG_SKIP_DATE_MODULE` is off by default and skips the date module without breaking the module iteration.
- `MICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS` is off by default and retains the full standard module lifecycle while exposing only `count()` and `strtoupper()` from its PHP function table.
- The retained function entries use the same handlers, arginfo, and flags as PHP 8.5's generated standard function table.
- Generic before/after heap reports preserve the original MINIT success and failure handling.
- No retained extension in this build declares a hard dependency on the date extension.
- `git show --check f058604` reports no whitespace errors.
- A complete independent container build succeeded, including all 24 patches, final linking, and unresolved-symbol inspection.

Independent candidate UF2 SHA-256:

`58da5131de1c80749dbe953eaf1d1222b41c57722386ac4549aede6b3b8e37d3`

ELF size from the independent build:

- text: 2,383,492 bytes
- data: 0 bytes
- bss: 93,760 bytes
- total: 2,477,252 bytes

The hash differs from the Stage 61 report, consistent with the already observed non-reproducible build output. Use the hash above to identify the independently verified image for this hardware run.

## Documentation correction

`reviews/061-date-omission-and-curated-standard.md` suggests that the closure/loop checks might fail because most standard functions were removed. That is inaccurate for the current embedded test: arithmetic, user functions, closures, and loops are language features, and its only required standard functions are `count()` and `strtoupper()`. Both are retained. Therefore this candidate can potentially reach the exact `MICROPHP_RUNTIME_OK` success marker.

Correct that statement in the next documentation commit. The source implementation does not need a change for this point.

## Next instruction: hardware validation

Flash the independently built `build/microphp.uf2` to the Raspberry Pi Pico 2 W and capture the complete serial transcript from reset through the final stop or success marker.

Record at least:

1. The date-module skip marker.
2. The before/after heap values for every reached MINIT, especially Core, pcre, hash, json, random, Reflection, standard, SPL, and uri.
3. Whether module startup completes and request startup/evaluation begins.
4. Whether the transcript ends with the exact `MICROPHP_RUNTIME_OK` marker.
5. The first failing or incomplete stage and the last heap reading if success is not reached.

Summarize the readings as a table containing module/stage, heap before, heap after, and delta. Preserve the raw serial transcript in the repository.

If all five embedded checks pass, stop changing the runtime and report the successful memory headroom. The following stage should then turn the proven diagnostic selections into maintained build configuration and clean up the diagnostic-only switches.

If startup stops in another module, do not make a broad change. Use the new per-MINIT readings to identify that module's exact allocation cost and propose the smallest next reduction.
