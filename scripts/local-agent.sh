#!/usr/bin/env bash
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$root"
task=${1:?Usage: ./scripts/local-agent.sh tasks/NNN-description.md}
[[ "$task" =~ ^tasks/[0-9]{3}-[a-z0-9-]+\.md$ && -f "$task" ]] || { echo 'Choose a tracked tasks/NNN-description.md file.' >&2; exit 2; }
git ls-files --error-unmatch "$task" >/dev/null
[[ -z "$(git status --porcelain)" ]] || { echo 'Commit or review existing changes before starting a stage.' >&2; exit 1; }
opencode_bin=${MICROPHP_OPENCODE_BIN:-/home/hanhan/.opencode/bin/opencode}
model=${MICROPHP_MODEL:-microphp-gpt-oss:20b}
[[ -x "$opencode_bin" ]] || { echo "OpenCode not found: $opencode_bin" >&2; exit 1; }
ollama show "$model" >/dev/null
stage=$(basename "$task" .md)
branch="codex/$stage"
if [[ "$(git branch --show-current)" != "$branch" ]]; then
    git switch -c "$branch"
fi
mkdir -p logs
log=$(mktemp "logs/agent-$stage.XXXXXXXX.jsonl")
before=$(git rev-parse HEAD)
prompt="Read AGENTS.md, PLAN.md and PORTING.md, then execute exactly this task: $task.
The user has selected this single stage for this invocation. Do not run any later stage.
Work in $root. Build with Docker. Record evidence, commit verified changes, and stop.
Do not delegate or start background agents. Report the commit SHA and remaining errors."

# Project config pins Ollama and permissions; no user-wide config is changed.
export OPENCODE_DISABLE_CLAUDE_CODE=1
set +e
timeout --signal=TERM --kill-after=15s "${MICROPHP_STAGE_TIMEOUT:-1800}" \
    "$opencode_bin" run --pure --model "microphp-ollama/$model" \
    --agent microphp --format json --title "MicroPHP $stage" \
    "$prompt" 2>"$log.stderr" | tee "$log"
result=${PIPESTATUS[0]}
set -e
printf '\nAgent exit: %s\nLog: %s\n' "$result" "$log"
git log -1 --format='%h %s'
git status --short
if [[ "$result" != 0 ]]; then
    echo 'Run stopped. Inspect logs and any worktree changes before retrying.' >&2
    exit "$result"
fi
python3 - "$log" <<'PY'
import json, sys
with open(sys.argv[1]) as stream:
    events = [json.loads(line) for line in stream if line.strip()]
if not events or any(event.get('type') == 'error' for event in events):
    raise SystemExit('OpenCode reported an error or produced no events. Inspect the run log.')
PY
if [[ "$(git rev-parse HEAD)" == "$before" ]]; then
    echo 'No stage commit was produced. This stage is not complete.' >&2
    exit 1
fi
if [[ -n "$(git status --porcelain)" ]]; then
    echo 'Changes remain after the stage commit; review is required.' >&2
    exit 1
fi
git cat-file -e "HEAD:reviews/$stage.md" || { echo 'The stage review record is missing from the commit.' >&2; exit 1; }
echo 'Stage commit ready for user/reviewer inspection. No next stage will be started.'
