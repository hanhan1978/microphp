# Stage 000 — Ubuntu project bootstrap

Date: 2026-09-07

Status: ready for user/reviewer inspection. Stage 001 has not been started.

## Result

`hanhan@192.168.10.26:/home/hanhan/dev/microphp` に Git repository と Docker ビルド環境を作成した。
PHP 8.5.10 を公式 php-src submodule の固定 commit として管理する。
元の計画書を PLAN.md に配置し、今回決まった条件とレビュー単位を追記した。

ローカル LLM は Ollama の既存 gpt-oss:20b を利用し、Claude Code から接続する。
指定課題 1 つを実装・検証・コミットして停止する起動スクリプトを用意した。

## Fixed inputs

| Input | Value |
|---|---|
| PHP | 8.5.10 / `34308a6666b2d489c509541ea9befea9e2b42348` |
| Pico SDK | 2.3.1 / `079c6f39023649b154152db30f1d781e884879bc` |
| picotool | 2.3.1 / `2041936441b48a3cc53ae3da9e805229fe8f4e18` |
| GCC target | arm-none-eabi-gcc 12.2.1 |
| Board/platform | pico2_w / rp2350-arm-s |
| Docker base | `debian:bookworm-slim@sha256:88200866dfff7ea7f5cbcb6ec7c8a701889efe6fe859fe64d6990e4b07ea4171` |
| Built image ID | `sha256:c4a0870b9efa01e73cff14f0e227fb175f3c56322004eac981917ffbd97d63c3` |
| Claude Code | 2.1.241, existing installation |
| Ollama | 0.32.15, existing installation |
| Base model digest | `17052f91a42e97930aa6e28a6c6c06a983e6a58dbb00434885a0cf5313e376f7` |
| Local alias | microphp-gpt-oss:20b, num_ctx 65536 |
| Alias digest | `36f80c24f1036e0a75072dad7e899938e97f8a143c11b9282047bb61aa2e4705` |

## Validation

| Command / check | Exit / result |
|---|---|
| `docker compose config --quiet` | 0 |
| `docker compose build builder` | 0 |
| `bash -n scripts/build.sh scripts/apply-patches.sh scripts/local-agent.sh` | 0 |
| `docker compose run --rm builder ./scripts/build.sh platform` | 0, ELF / UF2 / map generated |
| `docker compose run --rm builder ./scripts/build.sh prepare-php` | 0, PHP configure generated |
| One temporary patch, then clean source regeneration | PASS; patch removed and php-src submodule remains clean |
| `docker compose run --rm builder ./scripts/build.sh` | 2, expected: PHP cross-build is not implemented |
| ELF header | ELF32, ARM, executable |
| picotool UF2 metadata | RP2350, ARM Secure, pico2_w, SDK 2.3.1 |
| Local agent Read tool probe | 0; read a generated nonce from a file; 13.9 s |
| `ollama ps` during probe | 100% GPU, 65536 context, RTX 5060 Ti 16 GB |

Generated platform probe:

- ELF file: 445140 bytes (contains metadata/debug information; not a flash budget figure).
- UF2 file: 35328 bytes (container size; not a direct flash budget figure).
- `arm-none-eabi-size`: text 21348, data 0, bss 2632 bytes.
- These figures exclude PHP. Stack/heap peak usage and actual-device behavior remain unmeasured.

Logs are under `logs/`: docker-build.log, validation-results.json,
validation-platform.log, validation-prepare-php.log, validation-patch-application.log,
validation-php-not-implemented.log, toolchain-versions.log, agent-probe.json.
Large generated files and logs are intentionally not tracked. All key results are recorded here.

## Review points and limits

- PHP compilation, linking and execution have not succeeded yet. Stage 0 verifies prerequisites.
- Default build fails explicitly until the PHP cross-build implementation exists; it never substitutes the platform probe.
- No actual Pico device has been flashed or tested. USB console behavior remains unverified.
- picotool is built for file conversion/inspection without host USB access. Flashing/debug setup comes later.
- Key tools are pinned. Transitive Debian dependencies are recorded in the image's `/opt/build-packages.lock`,
  but historical apt availability is not guaranteed. See PORTING.md.
- Local model file reading is verified. A PHP porting task, editing quality and autonomous commit production are not yet verified.
- The agent launcher is finite and requires a clean starting tree. It reports failure if no commit is produced or changes remain.
  It does not start another stage or merge the branch. Command permissions are limited but are not a host-wide sandbox.
- No Ubuntu host packages were installed. Git identity is repository-local: MicroPHP Agent <microphp-agent@localhost>.

## Next stage after review

Read `tasks/001-php-configure.md`: establish a reproducible cross-configure command,
then resolve at most one evidenced cause and commit the result.

```bash
cd /home/hanhan/dev/microphp
./scripts/local-agent.sh tasks/001-php-configure.md
```

After that commit, inspect `git show <SHA>`, reviews/001-php-configure.md and logs together.
Do not begin the next stage automatically.
