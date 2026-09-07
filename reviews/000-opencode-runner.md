# Stage 000 follow-up — OpenCode runner

Date: 2026-09-07

## Change

ユーザーの提案を受けて、MicroPHP の実装エージェントを OpenCode に変更する。
Ubuntu に既存の `/home/hanhan/.opencode/bin/opencode` 1.18.29 があったため、
追加インストールやグローバル設定の変更は行っていない。

- `opencode.json` にローカル Ollama provider、モデル、権限、40 ステップ上限を定義。
- モデルは既存の `microphp-gpt-oss:20b`。context 65536、output 上限 8192。
- AGENTS.md を自動読込し、PLAN.md と PORTING.md を追加 instructions とする。
- `scripts/local-agent.sh` は `opencode run --pure` を非対話で 1 回だけ呼ぶ。
- 30 分で停止。JSON イベントと stderr を別々のログに残す。
- エラーイベント、コミットなし、未コミット差分、コミット内のレビュー記録欠落を検出して失敗終了する。
- Claude Code 専用の環境変数設定と CLAUDE.md を削除。旧構成の検証結果は 000-bootstrap.md に履歴として保持。
- Dockerfile、compose.yml、PHP submodule、Pico 検証ファームウェアの内容は変更していない。

## Validation

- OpenCode `debug config --pure`: 設定を受理。model と small_model、enabled_providers がローカル provider を指すことを確認。
- `bash -n scripts/local-agent.sh`: 成功。
- `git diff --check`: 成功。
- 一時 Git repository で nonce 読取、ファイル作成、Docker Compose version 実行、
  レビュー記録、1 回のコミット、終了を実際のローカルモデルで検証。

最初の試行では、モデルがレビュー記録を作る前に git add して失敗し、修正後に一方の
ファイルだけを stage した。終了時の未コミット差分検査が失敗を検出した。
コピー先の末尾改行も欠けていた。これを成功とは扱っていない。

二度目の試行では、出力ファイルの内容は一致したが、未完了で終了した。
モデルのパス誤記に加え、終了コードを表示する echo コマンドをこちらの権限設定が
拒否していた。通常のテキスト確認・表示コマンドを許可し、コマンド失敗時の再実行と
stage 前後の確認手順を具体化した。

三度目は出力ファイルの内容は一致したが、存在しないレビュー記録のパスを読もうとした後、
レビュー記録もコミットも作らず終了した。起動スクリプトはコミットなしを検出し、終了コード 1 とした。

| Attempt | Time | File bytes match | Stage commit | Clean tree | Result |
|---|---|---|---|---|---|
| 1 | 49.8 s | No (missing final LF) | Yes, incomplete | No | FAIL, launcher detected dirty tree |
| 2 | 71.7 s | Yes | No | No | FAIL, launcher detected missing commit |
| 3 | 34.2 s | Yes | No | No | FAIL, launcher detected missing commit |

OpenCode の設定読込・ローカルモデルへの接続・個々のファイル/シェル/Git ツールの動作は確認できた。
しかし、指定課題を完了してコミットする一連の自動実行は 3 回とも不合格。
PHP の実装段階は開始していない。設定切替の記録としてレビューし、自律実行の成功とは扱わない。

公式 repository の issue #42677 に、Ollama 接続でツール呼び出しや回答が反映されず、
未完了のまま終了コード 0 で停止する類似報告がある。今回も一部で JSON のツール引数が
通常テキストとして出力された。通信内容との突き合わせを行っていないため、同一原因とは断定できない。
モデル側のパス誤記とコミット漏れも観測しており、モデル性能だけ・接続不具合だけの問題とは断定しない。

Evidence: logs/opencode-config-summary.json, logs/opencode-probe-summary.json,
logs/opencode-retest-summary.json, logs/opencode-check3-summary.json,
logs/probe-agent-*.jsonl, logs/retest-agent-*.jsonl, logs/check3-agent-*.jsonl.

Next: diagnose the OpenCode/Ollama tool-call handling or validate another local model/connection,
then pass this same stage-completion check before starting PHP stage 001.

## Limits

- この検証は PHP 移植能力の評価ではない。PHP クロスビルドには未着手。
- モデルの完了報告と Git の実状態が食い違うことを観測した。各段階でコード・検証証拠のレビューが必要。
- 権限設定はコマンドの許可規則であり、ホスト全体の sandbox ではない。
- OpenCode 設定形式は既存の 1.18.29 で検証。V2 の設定形式とは別なので更新時は再確認する。

## Sources

- https://opencode.ai/docs/providers/#ollama
- https://opencode.ai/docs/rules/
- https://opencode.ai/docs/agents/#max-steps
- https://opencode.ai/docs/cli/#run
- https://github.com/anomalyco/opencode/issues/42677
