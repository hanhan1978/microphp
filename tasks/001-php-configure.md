# Stage 001: PHP 8.5 cross-configuration baseline

Review stage 000 before starting. Work only on this stage.

## Objective

Establish a reproducible PHP 8.5.10 cross-configure command for RP2350 Arm Cortex-M33
inside the existing builder, identify the first meaningful configure failure, and
resolve at most one root cause. Do not attempt the whole port in this run.

## Procedure

1. Read PLAN.md, AGENTS.md, PORTING.md and toolchain.lock. Inspect git status and diff.
2. Run `docker compose run --rm builder ./scripts/build.sh prepare-php`.
3. Read the pinned PHP configure sources and generated `./configure --help`.
   Start with optional features disabled. Determine the actual supported options for
   CLI/CGI/phpdbg, SAPI/static embedding, threads and OPcache from this source version.
4. Inspect the platform probe's actual compile commands / headers / link settings.
   Cross tools use arm-none-eabi. Target is Cortex-M33, Thumb, rp2350-arm-s, newlib.
   Do not assume host Linux configure results apply to bare metal.
5. Add a repeatable cross-configure entry point with recorded flags and logs. Keep
   the official build entry point. Unsupported cross-execution probes need evidence;
   never invent cache answers solely to make configure green.
6. Reproduce the first meaningful error. Fix at most one evidenced cause using a small
   patch if needed. Recreate the patched source and rerun the same command.
7. Record the changed diagnostic or full configure success in reviews/001-php-configure.md
   and PORTING.md. Include exact command, exit status and log excerpts.
8. Commit only verified work and the review record, report SHA, then STOP.

## Acceptance

A clean checkout can reproduce the cross-configure attempt. The selected cause is
resolved with evidence, or configure succeeds without guesses. A later independent
failure is allowed and must be stated. This does not count as PHP compilation/linking
or actual-device execution success. If no cause can be resolved, report the evidence
and stop without a success claim.
