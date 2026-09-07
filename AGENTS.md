# MicroPHP agent rules

作業前に `PLAN.md`、`PORTING.md`、今回指定された `tasks/` のファイルを読む。
ユーザーの最新の明示指示を優先する。

## Scope

- 公式 PHP 8.5 の lexer / parser / Zend Engine を Pico 2 W に移植する。
- 独自 parser、PHP 風 interpreter、代替 VM、独自 transpiler に置き換えない。
- 初期優先順位は最小構成のクロスコンパイルとリンク。外付けメモリは禁止。
- Wi-Fi、BLE、GPIO API、ファイル転送は後続段階。今回指定された課題だけを扱う。
- PHP 初期化や実行を無条件成功の stub に置き換えて成功扱いしない。

## Build and changes

- ビルド依存は Docker 内。ホストには実装の都合でパッケージを追加しない。
- `docker compose run --rm builder ./scripts/build.sh` を正式ビルド入口とする。
- ソース / 設定 → platform → toolchain の順に原因を調査する。Dockerfile は環境に原因がある証拠を得てから変更する。
- 作業開始時と終了時に `git status --short`、`git diff` を確認する。
- 原則 1 loop = 1 cause。ログの最初の意味のある失敗を調査し、最小変更して同じコマンドを再実行する。
- upstream を優先する。php-src は固定 commit の clean な submodule として保つ。
- PHP の編集実験は `build/php-src` で行う。恒久変更は小さな `patches/*.patch` と `patches/series` に残す。
- patch に目的、根拠となるエラー、依存を記載し、`PORTING.md` に移植判断を記録する。
- 実験コピーを再生成し、patch の再適用と結果を検証する。未検証の実験差分を次の原因へ持ち越さない。
- 全体が未完成でも、対象原因の解消を前後ログで証明できれば、その小段階は成功としてよい。次の失敗を記録し、全体成功とは呼ばない。
- 既存ユーザー変更を破棄しない。不要なファイル、バイナリ、大量の生成ログをコミットしない。

## Stage and review

- 作業は `codex/<stage>` ブランチ。main へ自動マージしない。
- 1 回の起動で指定された小段階だけを実装し、検証、レビュー記録、コミットまで行って終了する。
- `reviews/<stage>.md` に目的、原因、変更、実行コマンド、終了コード、ログの要点、メモリ数値、未確認事項を残す。
- コンパイル成功、リンク成功、実機実行成功を区別する。実機を見ていないときは「未検証」と書く。
- `git diff --check` と staged diff を確認し、当該変更だけを明示的に stage してコミットする。
- ツール呼び出し完了とコマンド成功を混同しない。終了コードとエラー本文を確認し、失敗したコマンドは原因を解消して全体を再実行する。
- レビュー記録を作成してから stage し、`git diff --cached --stat` で全対象が含まれることを確認する。コミット後は `git status --porcelain` が空であることを確認する。
- Git の author は設定済みの `MicroPHP Agent <microphp-agent@localhost>` を利用する。ユーザー名義を推測しない。
- コミット後は SHA、検証結果、残る失敗を報告して停止する。
- 次の段階の開始と main への取り込みは、ユーザーとレビュー担当の確認を待つ。自分で承認しない。
- 課題を解消できない場合は根拠を報告して停止する。成功コミットを偽造しない。
