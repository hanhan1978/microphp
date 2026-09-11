# Stage 65 Hardware Review: URI MINIT boundary

Date: 2026-09-11

## Verdict

Stage 65 is accepted as a successful diagnostic step. Reflection omission works on the Pico 2 W and moves the exact startup boundary to the `uri` module's MINIT.

The firmware still does not complete startup and `MICROPHP_RUNTIME_OK` was not reached.

The raw transcript is preserved as `reviews/067-stage-065-raw-serial.log`.

Flashed UF2 SHA-256:

`53836092e26c530983ae572d5899060c16b07fee772797bf26ebe2ed2ce4efc7`

## Hardware result

Both expected omission markers appeared:

- `register_extensions: skipped date (diagnostic)`
- `register_extensions: skipped Reflection (diagnostic)`

Core, pcre, hash, json, and random completed with the same page-granular heap readings as Stage 61. Startup then entered `uri` MINIT with 12,288 bytes remaining and stopped on a 256-byte allocation:

`malloc 256 failed to allocate memory`

| Stage | Heap before | Heap after | Delta | Remaining after |
|---|---:|---:|---:|---:|
| Core MINIT | 306,848 | 368,288 | 61,440 | 53,248 |
| pcre MINIT | 368,288 | 372,384 | 4,096 | 49,152 |
| hash MINIT | 372,384 | 376,480 | 4,096 | 45,056 |
| json MINIT | 376,480 | 396,960 | 20,480 | 24,576 |
| random MINIT | 396,960 | 409,248 | 12,288 | 12,288 |
| uri MINIT | 409,248 | incomplete | at least 256 requested | allocation failed |

No standard or SPL MINIT line appears between random and uri because those module entries do not provide a startup callback in this build. They were registered normally before module startup.

## Dependency finding

Do not omit the `uri` module using the date/Reflection registration-skip pattern.

`ext/standard/basic_functions.c` declares `ZEND_MOD_REQUIRED("uri")`. Removing the uri module entry would therefore leave the retained standard module with an unsatisfied required dependency and would test a different failure mode.

The current uri MINIT registers the RFC3986 URI class family, exception/error classes, object handlers, a persistent parser hash, and parser implementations. The embedded validation script uses none of the URI classes, `parse_url()`, or stream operations. Its curated ext/standard surface remains only `count()` and `strtoupper()`.

## Next instruction for Claude Code

Add one off-by-default diagnostic switch that retains a registered module named `uri` so ext/standard's required dependency is satisfied, while replacing uri's runtime lifecycle with the smallest safe no-op lifecycle for this embedded test. A suggested name is `MICROPHP_DIAG_MINIMAL_URI_MODULE`.

Before choosing the exact patch shape, audit every uri module callback and every direct call from the retained standard module or PHP core. The diagnostic must meet these requirements:

1. The `uri_module_entry` remains registered under the exact name `uri` and keeps its dependency metadata.
2. URI class registration, object-handler setup, and parser-table population do not run.
3. Shutdown must not destroy an uninitialized `uri_parsers` table.
4. Request startup and post-deactivate callbacks must be safe when the diagnostic is active.
5. The normal diagnostics-off module entry remains byte-for-byte equivalent in behavior.
6. Do not remove json, random, standard, SPL, or any other module in the same stage.

Prefer conditional fields in `uri_module_entry` or small diagnostic-only callbacks over changes spread through individual class-registration functions. Keep all URI code compiled and linked for this experiment unless the linker naturally discards unreachable sections.

Build the next candidate with these four active switches:

- `MICROPHP_DIAG_SKIP_DATE_MODULE=1`
- `MICROPHP_DIAG_CURATED_STANDARD_FUNCTIONS=1`
- `MICROPHP_DIAG_SKIP_REFLECTION_MODULE=1`
- `MICROPHP_DIAG_MINIMAL_URI_MODULE=1`

Retain the existing startup telemetry. Add one focused patch to `patches/series`, update `PORTING.md`, and write the next implementation report.

Before handing the work back:

1. Apply every patch to a clean pinned PHP 8.5 tree.
2. Build both diagnostics-off and four-flag candidate variants.
3. Confirm zero unresolved symbols and all four flags in actual compiler commands.
4. Verify from source/preprocessed output that the candidate's uri lifecycle cannot access an uninitialized parser table.
5. Record ELF/UF2 sizes and UF2 SHA-256.
6. Do not claim runtime completion without another hardware transcript.

The next hardware run should show uri completing with zero or minimal heap growth, followed by module-startup completion or a newly identified boundary in request startup or script evaluation. If a new boundary appears, preserve it without combining another reduction into the same implementation stage.
