# Codex review: Stage 238 diagnostic-patch retirement

Reviewed implementation commit: `5151ce8`.

## Verdict

**Approved for Pico 2 W hardware regression testing. No blocking code finding.** The user-requested visible history is preserved: patches 032, 039, and 040 were moved byte-for-byte into `patches/retired/` and excluded from `patches/series`, leaving 56 active patches. Patch 041 now supplies its own declaration under the still-enabled `MICROPHP_DIAG_SKIP_EMBED_DL_FUNCTION` flag. The old 032-only attempt's silent patch-039 misplacement and patch-040 failure are reproduced and documented in `reviews/238-retire-inactive-post-minit-diagnostics.md`; retiring the three together avoids that particular ambiguity.

I independently confirmed the three retired files have the same SHA-256 as their pre-retirement versions, the series has 56 active entries, the repository and PHP submodule are clean, the generated PHP sources have no active 032/039/040 guards, and the new compile database still has exactly 33 diagnostic definitions with neither retired flag. In the builder image, the candidate ELF has text 2,320,228, data 0, bss 93,464, and zero unresolved symbols — matching the known-good baseline. The new UF2 is 4,633,088 bytes, SHA-256 `7554c12a34bb677d632e1f52619082f46c0c55047d1c435f219c274a8de51342`. The original successful UF2 hash was `efd419a262ea4c9f634de272cbf76ec8f8092dff6cbdf5138edfb67617d4d1c9`. No device run has yet been made for this new artifact.

The reported preprocessed-code comparison is strong evidence that the active execution path is unchanged: `sapi/embed/php_embed.c` matches, and `main/main.c` differs only in one `zend_bailout()` `__LINE__` literal because retired hunks shorten the source. This literal itself is a plausible contributor to the UF2 hash difference, alongside any build metadata; the report's attribution of the hash difference solely to metadata is not established. It does not block hardware testing.

## Documentation follow-ups (non-blocking for this candidate)

- `patches/retired/README.md` says a retired diagnostic can be restored by moving its file back and re-adding its series entry. Restoring 039 would also require reviewing/rebasing patch 041, which was made independent of 039 in this stage. Add that caveat and require semantic placement checks, since the 032-only experiment proved a successful patch exit can still place a hunk incorrectly.
- Patch 041's prose still says the additional-functions “skipped” path was added by the now-retired 039. The underlying skipped branch is existing PHP behavior; the retired 040 patch only added a diagnostic report of whether it was taken. Correct this historical explanation in a later documentation-only change.
- `git diff --check` reports a `space before tab in indent` line inside the modified `.patch` file's context hunk. The stage report correctly discloses it; the space is the unified-diff context prefix, and changing the C indentation to silence it would alter the patch match. This is not a runtime defect.

## Next step

When the user confirms the Pico 2 W is in BOOTSEL mode, flash this exact candidate UF2 (`7554c12a...`) and start a fresh DTR-enabled raw serial capture before normal boot. Save the unedited log and its SHA-256 under `reviews/`. Verify one `MICROPHP_RUNTIME_OK`, `MicroPHP: script executed successfully.`, no `MICROPHP_RUNTIME_FAILED`, allocator failure, or panic, and record how far shutdown proceeds. Compare with `reviews/229-stage-227-raw-serial.log` and `reviews/231-stage-227-repeat-raw-serial.log`. Write a separate hardware review; do not start another patch retirement or Milestone 2 until that result is reviewed. Full `php_embed_shutdown()` completion remains unproven by the earlier captures and should not be inferred from a truncated log.
