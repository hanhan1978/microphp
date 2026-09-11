# Stage 69 Hardware Review: SPL MINIT boundary

Date: 2026-09-11

## Verdict

Stage 69 is accepted as a successful diagnostic step. The dependency-preserving minimal uri lifecycle works on the Pico 2 W: uri MINIT completes with zero heap growth. The next exact boundary is SPL MINIT.

PHP startup and `MICROPHP_RUNTIME_OK` are not yet reached.

The raw transcript is preserved as `reviews/071-stage-069-raw-serial.log`.

Flashed UF2 SHA-256:

`0062c2d3d4c30d6cae1a9a7fe4ada2f2fcc1edede437adbc7ff052a74d632bf0`

## Hardware result

The date and Reflection skip markers appeared. Core, pcre, hash, json, and random completed. The uri module then completed without requesting another heap page:

| Stage | Heap before | Heap after | Delta | Remaining after |
|---|---:|---:|---:|---:|
| Core MINIT | 306,996 | 368,436 | 61,440 | 53,248 |
| pcre MINIT | 368,436 | 372,532 | 4,096 | 49,152 |
| hash MINIT | 372,532 | 376,628 | 4,096 | 45,056 |
| json MINIT | 376,628 | 397,108 | 20,480 | 24,576 |
| random MINIT | 397,108 | 409,396 | 12,288 | 12,288 |
| uri MINIT | 409,396 | 409,396 | 0 | 12,288 |
| SPL MINIT | 409,396 | incomplete | at least 88 requested | allocation failed |

The 148-byte increase in reported `used` values relative to the preceding image comes from the changed static layout/heap starting address; the page boundaries and per-stage deltas remain consistent.

SPL began with 12,288 bytes remaining and stopped at:

`malloc 88 failed to allocate memory`

followed by `*** PANIC ***` and `Out of mem`.

## Dependency and scope findings

- The firmware's retained modules do not declare SPL as a required dependency.
- SPL dependents found in the PHP tree (PDO, SNMP, mysqli, SimpleXML, Phar, and optional session integration) are not compiled into this firmware.
- The embedded script uses arrays, `foreach`, functions, closures, and exceptions only as core language/runtime facilities. It does not instantiate or call an SPL class, interface, iterator, exception, or function.
- Therefore an isolated whole-module registration omission is appropriate for the next diagnostic. There is no need to curate individual SPL classes at this stage.

## Next instruction for Claude Code

Add one off-by-default diagnostic switch named `MICROPHP_DIAG_SKIP_SPL_MODULE`.

When enabled, omit the entire SPL internal module during `php_register_internal_extensions_func`, using the same narrow iteration/report/advance/continue pattern as `MICROPHP_DIAG_SKIP_DATE_MODULE` and `MICROPHP_DIAG_SKIP_REFLECTION_MODULE`.

Requirements:

1. Match the exact registered module name `SPL`.
2. Emit `register_extensions: skipped SPL (diagnostic)` with the existing heap reporter.
3. Keep SPL compiled and linked in this diagnostic stage; do not edit its generated tables or MINIT implementation.
4. Leave the minimal uri module registered so ext/standard's required uri dependency remains satisfied.
5. Do not remove or alter json, random, standard, pcre, hash, or any other module in the same stage.
6. Keep the switch off by default and preserve the normal loop behavior when it is absent.

Build the next candidate with five switches:

- `MICROPHP_DIAG_SKIP_DATE_MODULE=1`
- `MICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1`
- `MICROPHP_DIAG_SKIP_REFLECTION_MODULE=1`
- `MICROPHP_DIAG_MINIMAL_URI_MODULE=1`
- `MICROPHP_DIAG_SKIP_SPL_MODULE=1`

Retain the existing startup telemetry. Add one focused patch to `patches/series`, update `PORTING.md`, and write the implementation report.

Before handing the work back:

1. Confirm from the retained-module dependency declarations that none requires SPL.
2. Apply all patches to a clean pinned PHP 8.5 tree.
3. Build diagnostics-off and five-flag candidates.
4. Confirm all five flags in actual compiler commands and zero unresolved final ELF symbols.
5. Record ELF/UF2 sizes and the UF2 SHA-256.
6. Do not claim runtime completion until the image is flashed and observed.

The next hardware run should show the SPL skip marker, then either finish module startup and enter request/script execution or expose one new exact boundary. If `MICROPHP_RUNTIME_OK` appears, stop feature reduction and move to converting the proven selections into maintained build configuration.
