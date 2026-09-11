# Stage 69 Codex Review: Minimal URI lifecycle candidate

Date: 2026-09-11

## Verdict

Accepted for hardware validation.

Commit `6e79687` implements the requested dependency-preserving minimal uri diagnostic correctly. I found no blocking code or build defect.

## What was checked

- `uri_module_entry` remains registered under the exact name `uri` with its dependency metadata intact, satisfying ext/standard's `ZEND_MOD_REQUIRED("uri")` relationship.
- `MICROPHP_DIAG_MINIMAL_URI_MODULE` is off by default.
- With the diagnostic enabled, uri MINIT returns success without registering classes, object handlers, the parser hash, or parsers.
- With the diagnostic enabled, uri MSHUTDOWN also returns success and cannot destroy the uninitialized `uri_parsers` table.
- In this build `HAVE_LEXBOR` is undefined, so uri RINIT and post-deactivate are already no-ops and cannot access the omitted state.
- Direct parser-table users are confined to stream/URI operations not exercised by the embedded validation script.
- The diagnostics-off MINIT and MSHUTDOWN bodies remain unchanged under their `#else` branches.
- No unrelated module was removed or modified.
- `git show --check 6e79687` is clean.

## Independent build

All 26 patches were applied to a clean pinned PHP 8.5 tree. A full candidate build succeeded with:

- `MICROPHP_DIAG_SKIP_DATE_MODULE=1`
- `MICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1`
- `MICROPHP_DIAG_SKIP_REFLECTION_MODULE=1`
- `MICROPHP_DIAG_MINIMAL_URI_MODULE=1`

All four flags were observed in the actual compiler invocations for both `main/main.c` and `ext/uri/php_uri.c`. The PHP embed library and Pico 2 W firmware linked successfully. The final ELF contains no unresolved symbols and retains the allocator/heap telemetry symbols.

Independent ELF size, matching the Stage 69 report exactly:

- text: 2,357,444 bytes
- data: 0 bytes
- bss: 93,636 bytes
- total: 2,451,080 bytes

Independent UF2 SHA-256:

`0062c2d3d4c30d6cae1a9a7fe4ada2f2fcc1edede437adbc7ff052a74d632bf0`

The Stage 69 report records a different UF2 hash despite the exact same ELF size. This is consistent with the project's existing non-reproducible firmware output. Use the independent hash above to identify the image for this hardware run. Build reproducibility remains separate technical debt and is not a blocker for this diagnostic.

## Next instruction: hardware validation

Flash the independently built `build/platform/microphp.uf2` to the Raspberry Pi Pico 2 W and capture the complete serial transcript from reset through the final stop or success marker.

Confirm and record:

1. Date and Reflection skip markers.
2. Core, pcre, hash, json, and random MINIT completion and heap readings.
3. uri MINIT completion with zero or minimal heap growth.
4. Completion of module startup and the first request-startup/evaluation markers.
5. The exact `MICROPHP_RUNTIME_OK` marker if all five embedded checks pass.
6. The first incomplete stage, allocation failure, and final heap reading if it does not pass.

Preserve the raw transcript under `reviews/` and summarize the heap readings in a table.

If a new boundary appears, make no source change in the hardware-evidence commit. Report that boundary for the next review and keep the following implementation to one narrow adjustment.

If `MICROPHP_RUNTIME_OK` appears, stop feature reduction. The next implementation stage should convert the proven minimal feature selection into maintained build configuration, remove diagnostic-only startup telemetry, and retain one concise runtime headroom check.
