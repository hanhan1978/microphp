#!/usr/bin/env bash
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$root"
task=${1:?Usage: ./scripts/local-agent.sh tasks/NNN-description.md}
[[ "$task" =~ ^tasks/[0-9]{3}-[a-z0-9-]+\.md$ && -f "$task" ]] || { echo 'Choose a tracked tasks/NNN-description.md file.' >&2; exit 2; }
git ls-files --error-unmatch "$task" >/dev/null
[[ -z "$(git status --porcelain)" ]] || { echo 'Commit or review existing changes before starting a stage.' >&2; exit 1; }
claude_bin=${MICROPHP_CLAUDE_BIN:-/home/hanhan/.local/bin/claude}
model=${MICROPHP_MODEL:-microphp-gpt-oss:20b}
[[ -x "$claude_bin" ]] || { echo "Claude Code not found: $claude_bin" >&2; exit 1; }
ollama show "$model" >/dev/null
stage=$(basename "$task" .md)
branch="codex/$stage"
if [[ "$(git branch --show-current)" != "$branch" ]]; then
    git switch -c "$branch"
fi
mkdir -p logs
log=$(mktemp "logs/agent-$stage.XXXXXXXX.log")
before=$(git rev-parse HEAD)
prompt="$(cat AGENTS.md)

Read PLAN.md and PORTING.md, then execute exactly this task: $task.
The user has selected this single stage for this invocation. Do not run any later stage.
Work in $root. Build with Docker. Record evidence, commit verified changes, and stop.
Do not delegate or start background agents. Report the commit SHA and remaining errors."

# Ollama's local Anthropic-compatible endpoint. No user-wide config is changed.
export ANTHROPIC_BASE_URL=http://127.0.0.1:11434
export ANTHROPIC_API_KEY=ollama
export ANTHROPIC_AUTH_TOKEN=ollama
export CLAUDE_CODE_DISABLE_NONESSENTIAL_TRAFFIC=1
export ANTHROPIC_DEFAULT_HAIKU_MODEL="$model"
export ANTHROPIC_DEFAULT_SONNET_MODEL="$model"
export ANTHROPIC_DEFAULT_OPUS_MODEL="$model"
set +e
timeout --signal=TERM --kill-after=15s "${MICROPHP_STAGE_TIMEOUT:-1800}" \
    "$claude_bin" --bare --model "$model" --no-session-persistence \
    --tools Read,Edit,Write,Glob,Grep,Bash --permission-mode dontAsk \
    --allowedTools Read Edit Write Glob Grep \
      'Bash(git *)' 'Bash(docker compose *)' 'Bash(./scripts/*)' \
      'Bash(ls *)' 'Bash(cat *)' 'Bash(rg *)' 'Bash(pwd)' \
    --system-prompt 'You are the implementation agent for MicroPHP. Follow the user task and repository rules. Use tools to inspect actual source and build results. Never invent successful tests. Complete only the requested stage, commit verified work, report, and stop.' \
    --output-format text -p "$prompt" 2>&1 | tee "$log"
result=${PIPESTATUS[0]}
set -e
printf '\nAgent exit: %s\nLog: %s\n' "$result" "$log"
git log -1 --format='%h %s'
git status --short
if [[ "$result" != 0 ]]; then
    echo 'Run stopped. Inspect logs and any worktree changes before retrying.' >&2
    exit "$result"
fi
if [[ "$(git rev-parse HEAD)" == "$before" ]]; then
    echo 'No stage commit was produced. This stage is not complete.' >&2
    exit 1
fi
if [[ -n "$(git status --porcelain)" ]]; then
    echo 'Changes remain after the stage commit; review is required.' >&2
    exit 1
fi
echo 'Stage commit ready for user/reviewer inspection. No next stage will be started.'
