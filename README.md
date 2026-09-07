# MicroPHP

公式 PHP 8.5 を Raspberry Pi Pico 2 W に移植するプロジェクト。
最優先は最小構成でのクロスコンパイルとリンク。外付けメモリは使用しない。

開発場所: `hanhan@192.168.10.26:/home/hanhan/dev/microphp`

## Build

```bash
git submodule update --init
docker compose build builder
docker compose run --rm builder ./scripts/build.sh platform
docker compose run --rm builder ./scripts/build.sh prepare-php
docker compose run --rm builder ./scripts/build.sh
```

`platform` は SDK とツールチェーンの検証用。PHP は含まれない。
`prepare-php` は固定した PHP に patches を適用し、configure を生成する。
引数なしの正式ビルドは PHP 移植用で、未実装時は終了コード 2 で停止する。
ELF / UF2 は `build/platform/`、生成ソースは `build/php-src/`、ログは `logs/`。
実機動作は別途検証する。UID/GID が 1000 でない場合は MICROPHP_UID/GID を指定する。

## One stage, one review

1. ユーザーとレビュー担当が直前のコミットを確認する。
2. 明示的に承認された tasks のファイルを 1 つ指定してエージェントを起動する。
3. エージェントはその段階の実装、検証、reviews の記録、コミットで停止する。
4. 二人で `git show <SHA>` とログを確認する。次段階へ自動進行させない。

`PLAN.md` が計画、`AGENTS.md` が作業ルール、`PORTING.md` が移植判断の記録。
初期 Git author は `MicroPHP Agent <microphp-agent@localhost>`。設定はこの repo 限定。

## Local model

既存の Ollama `gpt-oss:20b` と Claude Code を利用する。接続先は localhost の Ollama。
起動手順は `scripts/local-agent.sh`。`Modelfile` は既存の重みを使う 64K context の別名を定義する。
初回のみ `ollama create microphp-gpt-oss:20b -f Modelfile` を実行する。
モデルの読取・編集・ビルド能力は実際の小課題で評価する。
GPU VRAM と context の使用量は別に測る。PHP ソース全体をプロンプトに投入しない。

```bash
# 前段階のレビュー完了後、指定した 1 段階を実行する
./scripts/local-agent.sh tasks/001-php-configure.md
```

起動スクリプトは現在のレビュー済み HEAD から `codex/<stage>` ブランチを作り、
1 回だけ実行して終了する。30 分で停止し、失敗・未コミット・未保存差分も検出する。
非対話で許可しているツールはファイル操作、Git、Docker Compose と明示した読取コマンド。
追加のコマンドが必要な場合は許可拒否を報告する。これはホスト全体の sandbox ではない。
`MICROPHP_STAGE_TIMEOUT`、`MICROPHP_MODEL`、`MICROPHP_CLAUDE_BIN` は起動時に上書きできる。

モデル公式情報: https://developers.openai.com/api/docs/models/gpt-oss-20b

Ollama 接続手順: https://docs.ollama.com/integrations/claude-code
