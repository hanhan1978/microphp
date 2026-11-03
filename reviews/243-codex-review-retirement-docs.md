# Codex review: Stage 242 retirement documentation correction

Reviewed commit: `dc3dc92`.

## Verdict

**Approved. No blocking findings.** Only prose above the actual diff in `patches/041-skip-embed-dl-function.patch`, `patches/retired/README.md`, and the Stage 242 report changed. The patch 041 code hunks, `patches/series`, PHP source, build scripts, and Pico firmware are unchanged. `git diff 82b189e..dc3dc92 --check` passes and the working tree is clean. No rebuild or hardware run was needed for this documentation-only correction.

The README now correctly warns that restoring retired patch 039 requires reviewing patch 041 and checking semantic hunk placement, rather than trusting a successful `patch` exit. Patch 041's prose now correctly identifies the additional-functions skip as existing upstream PHP behavior; retired diagnostics only reported whether that branch ran. The current candidate UF2 remains the hardware-tested Stage 238 artifact, SHA-256 `7554c12a34bb677d632e1f52619082f46c0c55047d1c435f219c274a8de51342`, with the successful raw capture in `reviews/240-stage-238-raw-serial.log` and hardware review in `reviews/241-codex-review-stage-238-hardware.md`.

## Next instruction for Claude Code: first Milestone 2 build stage

Move **only the 76-byte source text of the hardware-validated minimal PHP diagnostic** (77 bytes including the terminating NUL) out of `platform/pico/main_php.c` into a tracked, standalone firmware-resource source file. The exact evaluated bytes and `zend_eval_string()` call must remain unchanged under the known-good 33-flag build. The resource must be compiled into onboard flash as a NUL-terminated read-only byte/string array, with no filesystem, external memory, runtime file I/O, or custom PHP parser. Name and document the resource honestly as source intended for `zend_eval_string()`; it currently has no `<?php` opening tag because it is evaluated as a string. Do not claim that this stage implements `/app/main.php` file loading or script replacement without a firmware rebuild.

Use a reproducible build-time generation/embedding method inside the existing Docker/CMake environment, with the resource file tracked and a build dependency so editing its contents causes the firmware target to rebuild. Preserve the current longer validation script branch and its behavior; do not expand PHP features or change Zend memory sizes in this stage. The known-good `MICROPHP_DIAG_MINIMAL_EVAL_SCRIPT` path should consume the new resource and print the same marker after hardware testing. Keep PHP's pinned submodule and the 56-patch series untouched.

Build with the exact 33-flag profile through the official Docker entry point. Verify patch application, compile/link success, zero unresolved symbols, the resource's exact 76 source bytes plus NUL in the firmware, absence of an unintended duplicate source copy, and ELF/UF2 sizes. Record the build commands, exit codes, sizes, artifact hashes, and remaining limits in a new stage report; commit only this bounded implementation and stop for Codex review. **Do not flash the Pico in the implementation stage.** We will perform a separate hardware regression capture after reviewing the build.
