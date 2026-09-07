# Codex review: patch 8 時点の方向性確認

## 結論

パッチ 1〜8 は破棄せず維持してよい。ただし、現在のまま full make の失敗を上から順に修正し続けてはいけない。

次の段階は「残存 POSIX API の一括スタブ化」ではなく、Pico 2 W 専用の最小 SAPI と最小ビルド対象を定義すること。パッチ 9 以降で CLI、CGI/FastCGI、phpdbg、OPcache などのエラーを修正する作業は一旦停止する。

## 確認した状態

レビュー対象 HEAD:

- `fb380c4 Eighth porting patch: syslog priority constants, explicit no-op without syslog.h`
- ブランチ: `codex/opencode-runner`
- php-src: PHP 8.5.10 の固定 submodule
- working tree: レビュー開始時は clean

現時点で確認済みなのは次の範囲。

- クロス configure 成功
- 個別オブジェクト約 36 個のコンパイル成功
- PHP 全体リンク: 未検証
- Pico SDK とのリンク: 未検証
- PHP 初期化: 未検証
- PHP コードのコンパイル・実行: 未検証
- 実機実行: 未検証

`scripts/build.sh php` は `platform/pico/build-php.sh` が存在しないため、まだ実装されていない。

## 最優先の懸念

生成された `build/php-src/Makefile` は以下の状態だった。

- `PHP_SAPI = none`
- `PHP_BINARIES = cli phpdbg cgi`
- `PHP_GLOBAL_OBJS` に OPcache、Lexbor、Standard 拡張、socket/file/DIR 系など大量のオブジェクトが含まれる
- `all` は CLI、phpdbg、CGI をビルドする

つまり、Pico 用 SAPI がないまま、ホスト OS 用実行形態を ARM ベアメタルへ移植しようとしている。これが `sys/mman.h`、FastCGI、シグナル、ソケットなど、Pico の最初の実行目標に不要な失敗を多数発生させている。

この状態で full make のエラーを順番に潰すと、最終ファームウェアに含めないコードへ大量のパッチを追加することになる。外付けメモリ禁止、内蔵 RAM/Flash 制約、最小機能優先というプロジェクト方針とも合わない。

## パッチ別評価

### パッチ 1〜6

inet、socket、DIR/dirent がない環境を configure とソースで扱う方向は妥当。変更理由と失敗時動作も概ね記録されている。

ただし、一部は最終的にビルド対象から除外すべきソースへ入っている。追加の広範なスタブ化は、最小ビルド対象を決めるまで止める。

### パッチ 7

`ext/date/lib/timelib.h` の `int32_t/uint32_t` 再定義衝突について、原因分析と修正は妥当。ARM newlib が提供する正しい型を利用する変更なので維持してよい。

将来 upstream 追従を考える場合は configure に型検出を追加する方法も検討できるが、現段階のコンパイル修正として問題は見つからなかった。

### パッチ 8

syslog がない環境で severity 定数を内部利用可能にし、userland の syslog 関数・定数登録を抑止する方向は概ね妥当。

残る懸念:

1. `ext/standard/basic_functions_arginfo.h` は生成物なので、arginfo 再生成で変更が消える可能性がある。再生成工程を確認し、必要なら生成元または生成手順で再現可能にする。
2. パッチ説明とヘッダコメントには「明示的に失敗」とあるが、`php_syslog_str/php_openlog/php_closelog` の実装は silent no-op。userland API が登録されない点はよいが、説明と実動作を一致させる。
3. syslog 出力先が選択され得る内部経路でログが無言で消えないか、Pico SAPI のログ設定時に確認する。

## 次の段階で実施すること

次の小段階は、以下に限定する。

1. `sapi/microphp` などの Pico 専用最小 SAPI を作成する。
2. CLI、CGI/FastCGI、phpdbg、OPcache をビルド対象から完全に除外する。
3. Zend Engine、lexer/parser、文字列、配列、基本演算など、最初の実行に必要なソースだけを選ぶ。
4. Pico SDK の CMake ターゲットへ PHP オブジェクトを組み込む正式な `platform/pico/build-php.sh` または同等のビルド入口を作る。
5. `nosys.specs` の仮 `_sbrk` を実行時ヒープとして成功扱いしない。Pico 内蔵 RAM に限定したメモリ領域と allocator 接続方針を決める。
6. 最初の到達点を「ファームウェア内の固定 PHP ソースをコンパイル・実行し、結果を UART に出す」とする。
7. コンパイル、リンク、PHP 初期化、PHP 実行、実機実行を別々に記録する。
8. リンクできた時点で `arm-none-eabi-size` と map file を保存し、Flash/RAM 使用量を記録する。

## 次段階の禁止事項

- CLI/phpdbg/CGI のコンパイルエラーを直すための新規パッチ
- FastCGI、POSIX signal、mmap、共有メモリを Pico 上でスタブ化する作業
- full make の失敗件数だけを成功指標にすること
- PHP 初期化や実行を無条件成功の stub に置き換えること
- 外付け RAM/Flash を前提にすること

## 完了条件

次のレビュー時には、少なくとも以下を提示する。

- Pico 専用 SAPI または同等の組み込みエントリポイント
- CLI/CGI/phpdbg/OPcache が対象外だと分かる生成済みビルド構成
- 正式ビルド入口の終了コード
- 最初のリンク失敗、またはリンク成功の根拠ログ
- 成功した場合は Flash/RAM サイズ
- 未検証事項の明記

この方向転換後であれば、実装を続行してよい。
