# Stage 238 hardware regression review: PHP execution preserved

## Verdict

**Approved.** After retiring inactive diagnostic patches 032/039/040 and rebasing 041, the newly built firmware still executes the embedded 77-byte PHP script on Pico 2 W. The device printed `MICROPHP_RUNTIME_OK` exactly once, and the C embed caller printed `MicroPHP: script executed successfully.` No `MICROPHP_RUNTIME_FAILED`, allocation failure, or panic appears in the raw capture. This is hardware validation of the minimal Milestone 1 execution path for the retirement candidate, not a claim that broader PHP features or full shutdown work.

Implementation commit: `5151ce8`; build approval: `reviews/239-codex-review-diagnostic-retirement.md` (commit `60f1678`). Flashed candidate UF2 SHA-256: `7554c12a34bb677d632e1f52619082f46c0c55047d1c435f219c274a8de51342`. `sudo picotool info -d` identified an RP2350 with 4096K flash; `sudo picotool load -v build/platform/microphp.uf2` exited 0 and reported `Verifying Flash: 100% OK` before reboot.

## Raw serial evidence

The unedited capture is `reviews/240-stage-238-raw-serial.log`, 16,891 bytes (179 newline-terminated lines plus a final unterminated line), SHA-256 `46f5e18d63dc44616bbf38fc1275d511d98975ef4e4c1e8ddf40ca17430623a1`. The privileged DTR-enabled serial recorder was armed before the user's ordinary unplug/replug and kept recording for 180 seconds after the first byte. Earlier zero-byte capture attempts caused by host serial permissions and an expired wait window were overwritten before this successful ordinary-boot capture; they are not evidence about firmware behavior.

The raw USB output uses CRLF line endings and is kept byte-for-byte unchanged. For the staged whitespace check, use `git -c core.whitespace=cr-at-eol diff --cached --check` so Git does not misclassify the raw carriage returns as trailing spaces.

The raw log is **byte-for-byte identical** to the first known-good Milestone 1 capture, `reviews/229-stage-227-raw-serial.log` (`cmp` exit 0, same SHA-256). The second prior capture, `reviews/231-stage-227-repeat-raw-serial.log`, independently showed the same PHP success and slightly more shutdown output. The new capture ends after `MicroPHP: embed_shutdown: RSHUTDOWN done.` and does not show `MSHUTDOWN` or `PHP shut down.` Complete `php_embed_shutdown()` therefore remains unverified; this was also true of the first known-good capture.

## Next direction

The retirement is complete for this candidate. Do not retire another patch merely to reduce the count; the 33 enabled flags include real module omissions and memory-size changes. In a separate documentation-only correction, fix the two non-blocking notes in `reviews/239`: `patches/retired/README.md` must warn that restoring 039 also requires reviewing/rebasing 041 and checking semantic placement, and patch 041's prose must distinguish the existing additional-functions skip behavior from the retired diagnostic report. After that small correction is reviewed, move to planning Milestone 2's separate firmware resource for the PHP script. Do not combine the documentation correction with a new firmware behavior change.
