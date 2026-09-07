# MicroPHP Plan

## 1. Goal

MicroPHP の目的は、**PHP 本体を Raspberry Pi Pico 上で動作させること**である。

独自の PHP 互換処理系を作ることではない。

PHP 公式ソースコードの lexer / parser / Zend Engine を利用し、機能を制限した PHP ランタイムを Pico 上で動作させる。

最終的には、Pico を **PHP スクリプトを実行する専用マイコン** として利用できる状態を目指す。

---

## 2. Core Principle

PHP のビルドが困難でも、別の実装へ逃げない。

以下は問題そのものではなく、PHP を Pico に移植するために解決すべき課題である。

- OS 依存
- libc / POSIX 依存
- ファイルシステム依存
- メモリ制約
- PHP の不要機能
- SAPI 依存
- クロスコンパイル上の問題

ビルド失敗を理由として PHP の代替処理系を作ってはいけない。

---

## 3. Non-Goals

以下は MicroPHP の目的ではない。

- 独自 PHP parser の実装
- PHP 風の独自 interpreter の実装
- PHP 互換 VM の実装
- PHP → C 等への独自トランスパイル
- PHP 構文を解釈する独自サーバー
- PHP の一部構文だけを模倣したランタイム

MicroPHP は **PHP を Pico に port するプロジェクト**である。

---

## 4. Execution Model

最終的な実行モデルは以下を想定する。

```text
Pico boot
    ↓
C main()
    ↓
hardware initialization
    ↓
filesystem initialization
    ↓
PHP / Zend Engine initialization
    ↓
/app/main.php をロード
    ↓
PHP script execute
```

PHP スクリプトはファームウェアとは分離する。

最終形では `/app/main.php` を変更し Pico を再起動することで、新しい PHP スクリプトを実行できるようにする。

PHP スクリプトを変更するたびにファームウェア全体を再コンパイルする方式は最終形とはしない。

---

## 5. Entry Point

初期段階では PHP 固有のエントリー関数は導入しない。

通常の PHP と同様に、

```php
<?php

echo "Hello MicroPHP\n";
```

のトップレベルコードをそのまま実行する。

MicroPHP の規約は単純に、

```text
起動時に /app/main.php を実行する
```

とする。

`setup()` / `loop()` などのマイコン向け API は、Zend Engine が安定して動作してから検討する。

---

## 6. Repository Structure

```text
microphp/
├── php-src/              # official php-src git submodule
├── patches/              # MicroPHP porting patches
├── platform/
│   └── pico/             # Pico-specific implementation
├── scripts/
│   ├── build.sh
│   ├── apply-patches.sh
│   └── local-agent.sh
├── Dockerfile
├── compose.yml
├── PLAN.md
├── AGENTS.md
└── PORTING.md
```

---

## 7. php-src Policy

`php-src/` は Git submodule として保持する。

MicroPHP repository では upstream PHP の特定バージョン / commit を固定する。

原則として `php-src` 内に MicroPHP 独自の履歴を作らない。

恒久的な変更はすべて MicroPHP 側の patch として管理する。

---

## 8. Patch Strategy

PHP 本体への変更は、小さな意味単位の patch として管理する。

例:

```text
patches/
├── 001-pico-build-support.patch
├── 002-disable-process-features.patch
├── 003-pico-clock-support.patch
├── 004-pico-stream-support.patch
└── 005-pico-sapi.patch
```

1つの巨大 patch にしない。

各 patch は、

- 何を変更するか
- なぜ必要か
- どのビルドエラーを解決したか
- 他の patch への依存

が分かる状態にする。

---

## 9. PHP Version Upgrade Strategy

PHP の新バージョンへ追随できることを重要な設計目標とする。

アップグレード手順は以下とする。

```text
php-src submodule を新バージョンへ更新
    ↓
既存 patches を順番に適用
    ↓
適用できない patch を特定
    ↓
その patch のみ修正
    ↓
build
    ↓
test
```

MicroPHP のアップグレードは「再移植」ではなく、**patch set の rebase** として扱う。

---

## 10. Build Environment

LLM / agent は Ubuntu host 上で動作させる。

ビルド環境は Docker に閉じ込める。

Docker image には以下を固定する。

- ARM toolchain
- Pico SDK
- CMake / Ninja
- PHP build dependencies
- MicroPHP build tools

基本的な build interface は一本化する。

```bash
docker compose run --rm builder ./scripts/build.sh
```

LLM が host に任意の package をインストールすることは禁止する。

---

## 11. Docker Policy

Dockerfile 自体をビルドエラーのたびに変更してはいけない。

原則として、

```text
PHP source / configuration
        ↓
platform implementation
        ↓
toolchain / Docker
```

の順で原因を疑う。

Dockerfile の変更は、ビルド環境そのものに原因があることが確認された場合のみ行う。

---

## 12. AI Agent Development Rules

AI agent は作業開始前に必ず以下を読む。

- PLAN.md
- AGENTS.md
- PORTING.md

AI は常に次の問いを基準に判断する。

> この変更は PHP 本体を Pico 上で動作させることに直接近づいているか？

No なら実装しない。

---

## 13. Build Failure Loop

コンパイルに失敗した場合、一度に多数の問題を修正しない。

基本ループ:

```text
build
 ↓
最初の meaningful error を取得
 ↓
原因を調査
 ↓
最小変更
 ↓
build
 ↓
結果確認
```

原則として **1 loop = 1 cause** とする。

同時に複数の推測修正を入れない。

---

## 14. Agent Change Management

LLM に PHP 本体を長時間直接編集させ続けない。

一つの問題について、

```text
issue
 ↓
isolated working tree / branch
 ↓
minimal modification
 ↓
build
 ↓
success
 ↓
patch 化
 ↓
commit
```

という単位で処理する。

成功していない実験的変更を次の問題へ持ち越さない。

既存 patch と新しい修正が競合した場合は、無理に積み重ねず原因を整理する。

---

## 15. PORTING.md

`PORTING.md` は MicroPHP の移植知識を蓄積する場所とする。

コードそのものではなく、

- PHP がどの OS API に依存していたか
- Pico ではどう扱ったか
- なぜ機能を無効化したか
- なぜ shim が必要だったか
- upstream のどの実装に依存しているか

を記録する。

将来 PHP を更新するときの判断材料にする。

---

## 16. AGENTS.md

`AGENTS.md` では AI の作業規則を定義する。

最低限、以下を含める。

- 独自 PHP 処理系を作らない
- PHP 本体を置き換えない
- 一度に1つの原因を修正する
- 変更前後で git diff を確認する
- 不要な新規ファイルを作らない
- upstream の既存実装を優先する
- 成功した変更は patch として残す
- 失敗した実験変更は残さない
- Dockerfile を安易に変更しない
- ビルド失敗を理由に設計目標を変更しない

---

## 17. Development Milestones

### Milestone 1

Pico 向け firmware 内に PHP コードを文字列として埋め込み、Zend Engine で実行する。

```php
<?php
echo "Hello MicroPHP\n";
```

成功条件:

**Pico 上で本物の PHP lexer / parser / Zend Engine がコードを実行する。**

---

### Milestone 2

PHP スクリプトを firmware resource として保持し、起動時に実行する。

PHP と firmware の実行モデルを確立する。

---

### Milestone 3

Pico 上に filesystem を導入する。

```text
/app/main.php
```

を起動時に読み込み、Zend Engine で実行する。

---

### Milestone 4

`main.php` を差し替え、

```text
script 更新
↓
Pico reboot
↓
新しい script 実行
```

を firmware 再ビルドなしで実現する。

---

### Milestone 5

MicroPHP 向けに必要な hardware API を設計する。

例:

```php
gpio_write(...);
gpio_read(...);
sleep_ms(...);
```

ただし、この段階までは PHP 本体を Pico 上で安定稼働させることを優先する。

---

## 18. Definition of Success

MicroPHP の最初の大きな成功条件は、

```php
<?php
echo "Hello MicroPHP\n";
```

が Pico 上で **PHP 本体によって parse / compile / execute されること**。

最終的には、

> PHP ファイルを Pico に配置し、再起動すると、その PHP が実行される。

という体験を実現する。

---

## 19. Confirmed decisions — 2026-09-07

この節は計画書を読んだ後にユーザーと確認した具体条件であり、前節の一般記述を具体化する。

- 対象: Raspberry Pi Pico 2 W / RP2350。まず Arm Cortex-M33 の core 0 を使う。
- PHP: 8.5 系。初期 pin は PHP 8.5.10 / `34308a6666b2d489c509541ea9befea9e2b42348`。
- 最優先: PHP の機能を最小限にして、Pico 向けのコンパイル・リンクを通す。
- 外付けメモリは禁止。内蔵 SRAM 520 KB とフラッシュ 4 MB を前提にする。
- 開発 host: Ubuntu 24.04.4 LTS x86_64、`hanhan@192.168.10.26`。
- 正式な作業場所: `/home/hanhan/dev/microphp`。
- Dockerfile と compose.yml は repository root。ビルド依存は Docker 内に保持する。
- Ubuntu に sudo 権限はある。既存 Docker が利用可能なので、初期構築では host package を追加しない。
- Ubuntu のローカル LLM が小段階を実装し、検証とレビュー記録を残してコミットする。
- 実装エージェントは OpenCode、モデル実行は Ollama を使う。初期モデルは既存の gpt-oss:20b。
- コミットごとに停止し、ユーザーとレビュー担当が確認してから次の小段階を開始する。
- 全体ビルドが未完成でも、対象の原因が解消したことをログで示せれば、小段階を完了できる。
  次の独立したエラーと、全体ビルドがまだ成功していないことを明示する。

## 20. Milestone 1 leading steps

Milestone 1 を次の小段階に分ける。後段階を自動的に開始しない。

0. Docker と固定ツールチェーン、Pico 2 W 検証ファームウェア、Git、計画とレビュー運用を整える。
   PHP を含まない検証ファームウェアを PHP 移植成功とは扱わない。
1. PHP 8.5 の bare-metal クロス configure を再現し、最初の意味のある失敗原因を 1 つ解消する。
2. コンパイル失敗を原因ごとの小段階で解消する。必要に応じて小段階を追加する。
3. Pico 向け SAPI / platform 実装とリンクを成立させる。公式 lexer / parser / Zend Engine を実際に含める。
4. フラッシュ・静的 RAM・スタック・ヒープを検証し、実機で PHP 初期化を確認する。
5. 実機で PHP 自身が `echo "Hello MicroPHP\n";` を parse / compile / execute することを確認する。

実機の接続場所、書き込みとデバッグ手段は実機段階の前に決める。
ファイルシステム、更新経路、スクリプト終了・失敗時の最終動作は後続 milestone で決める。
