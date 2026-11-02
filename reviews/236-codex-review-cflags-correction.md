# Codex review of Stage 235 CFLAGS comment and inventory correction

Reviewed commit: `9d9290a`.

## Verdict

**Approved, with one minor documentation correction to carry into the next stage.** The corrected `scripts/build.sh` example has the same 33 `MICROPHP_DIAG_*` definitions as the retained `main_php.c` compile command for the known-good UF2. The change touches only comments in the build script and the Stage 233 inventory, plus its new report; no compiler assignment, patch, series entry, PHP source, or firmware source changed. `bash -n scripts/build.sh` and `git diff 3001474..9d9290a --check` pass. The working tree is clean. A rebuild or Pico flash was not needed for this documentation-only correction.

The revised inventory fixes the earlier off-by-one feature-macro count (37 patch feature macros + one platform flag), identifies patch 023's unconditional telemetry, corrects the `TINY_*`/`SMALL_*` flag relationship, enumerates the 33 active flags, and removes the erroneous fresh-UF2-hash equality requirement. The adjacent saved UF2 still hashes to `efd419a262ea4c9f634de272cbf76ec8f8092dff6cbdf5138edfb67617d4d1c9`.

## Minor finding

The new comment under `scripts/build.sh`'s 33-flag example says both retired heap-report switches remain available in `Zend/zend.c / Zend/zend_execute_API.c`. The actual source locations are **`main/main.c`** for `MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS` (patch 032) and **`Zend/zend.c`** for `MICROPHP_DIAG_ZEND_ACTIVATE_HEAP_REPORTS` (patch 033). `Zend/zend_execute_API.c` is not the latter's home. Correct this location note in the next stage; it does not affect this stage's behavior or approval.

## Next instruction for Claude Code

Start the first **actual** diagnostic-patch cleanup as a separate stage. Target **only `patches/032-request-startup-heap-reports.patch`**, whose output-only flag was absent from the hardware-validated 33-flag profile. First verify from the patch body and all references that every code hunk it adds is behind `MICROPHP_DIAG_REQUEST_STARTUP_HEAP_REPORTS` and that the flag is absent from the saved compile commands. Remove patch 032 from `patches/series` and the patch set. If later patches need context rebasing, change only the minimum required hunks; if this grows into a broad patch-stack rewrite, stop and report instead of proceeding. Preserve the numbered history in reviews/PORTING; do not renumber other patches.

Correct the one source-location comment above. Regenerate the patched PHP tree from the pinned, clean submodule and verify all remaining patches apply with `--fuzz=0`. Build the same quiet 33-flag PHP/Pico candidate through the official Docker entry point, checking the compile database, link, section sizes, and the embedded 77-byte script. Do not require an identical UF2 hash from a fresh build. Record the exact diff, commands, exit codes, sizes, hash, and the absence of any active-behavior change in a new review file; commit the stage and stop for Codex/user review. **Do not flash the Pico in this implementation stage.** Hardware regression testing will follow after the build is reviewed and the user is ready to reconnect the board. Do not clean up another patch or begin Milestone 2 in this stage.
