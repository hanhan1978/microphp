# Codex review: Stage 141 standard `user_filters` omission

## Verdict

**Accepted for hardware validation.**

Commit reviewed: `34a96fe00ddeb0aba3b2951534f6e1fb871bb506`

The new off-by-default `MICROPHP_DIAG_SKIP_STANDARD_USER_FILTERS_SUBMODULE` flag makes the requested narrow lifecycle change:

- under the flag, `BASIC_MINIT_SUBMODULE(user_filters)` is replaced by the existing allocation-free heap report;
- the matching `BASIC_RSHUTDOWN_SUBMODULE(user_filters)` is skipped under the same flag;
- both original calls remain unchanged in their respective `#else` paths; and
- `ext/standard/user_filters.c`, its build entry, generated arginfo, functions, classes, constants, allocator behavior, stack boundary, and 4 KiB compiler arena are unchanged.

This preserves lifecycle symmetry: shutdown cannot run when startup was omitted. The active curated standard function table exposes only `count()` and `strtoupper()`, so no PHP-visible API in this candidate depends on the omitted user-filter registrations.

The patch is last in the 42-entry series. `PORTING.md` and the reproducible diagnostic flag example were updated consistently. No blocking source issue was found.

## Independent clean build

I cloned the exact commit and pinned PHP 8.5.10 source into `/tmp/microphp-review-141`, reapplied all 42 patches with the repository scripts, reran PHP configuration, and built the RP2350 firmware with the sixteen Stage 137 flags plus the new flag.

- build: successful
- active `MICROPHP_DIAG_*` definitions: exactly 17
- `MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS`: absent
- `MICROPHP_DIAG_POST_MINIT_HEAP_REPORTS`: absent
- ELF text: `2,322,876` bytes
- ELF data: `0` bytes
- ELF BSS: `93,460` bytes
- ELF total: `2,416,336` bytes (`0x24ded0`)
- UF2 size: `4,638,208` bytes
- undefined symbols: `0`
- `standard MINIT: skipped user_filters (diagnostic)`: present exactly once
- all seven compact compiler markers: present exactly once each

Independent UF2 SHA-256:

`8b992b13e584cffde3a4ceea3dca98fd962179bc000db5de19b4278202682de2`

The implementation report's source-tree build has the same ELF section sizes and UF2 byte size, but its UF2 SHA-256 is `78076a01cce3992bdfffdd296012143611da6d85c49d6dadb45cebcaa5d3ccdf`. The differing build directory produces a different artifact hash; this does not indicate a source or linked-size mismatch. Hardware validation must use the independently reviewed artifact and record its hash.

`git diff --check` reports whitespace warnings inside the newly added patch file because ordinary unified-diff context lines are themselves stored as added text in that file. The prepared PHP source applies with `--fuzz=0` and contains the intended indentation. This is non-functional and does not block hardware validation.

## Next action

Use this exact image:

`/tmp/microphp-review-141/build/platform/microphp.uf2`

1. Put the RP2350 Pico 2 W into BOOTSEL mode.
2. Recheck the independent SHA-256 above and load it with `picotool` verification enabled.
3. Start the privileged serial reader before rebooting into application mode.
4. Capture at least 180 seconds and preserve the complete unedited transcript.

The decisive checks are:

- `standard MINIT: skipped user_filters (diagnostic)` appears;
- the heap break remains near `0x2007E000`, with approximately 8,192 bytes left through request startup;
- `MP:ZA:IC:B` appears;
- `MP:IC:ARENA` appears for the first time;
- progress continues through `MP:IC:DATA`, `MP:IC:RSRC`, `MP:IC:STREAM`, `MP:IC:EXIT`, and `MP:ZA:IC:A`; and
- script evaluation reaches `MICROPHP_RUNTIME_OK`, or the transcript identifies the next exact boundary.

Do not combine the hardware evidence run with another source change or memory reduction.
