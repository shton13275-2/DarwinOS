# DarwinOS Lite

**DarwinOS Lite** は、対応した環境での macOS 利用を将来的に調査する、軽量ランチャー／仮想マシン管理基盤の試作プロジェクトです。

現在は Windows 向け Qt 6 アプリとして開発しています。**現時点で macOS の起動や仮想マシンの実行はできません。** 仮想化バックエンドはまだ接続されていません。

## 現在の機能

- Qt 6 Widgets による Windows 向けランチャー
- 複数 VM の登録・一覧表示・選択
- VM 設定の作成・編集・削除
- CPU コア数、メモリ、仮想ディスク容量の入力値検証
- バージョン付き JSON による設定保存
- 旧バージョンの単一 VM 設定から複数 VM 形式への自動移行
- Qt Test / CTest による設定モデル・保存機能の自動テスト
- GitHub Actions による Windows ビルドとテスト

## 設定データ

設定ファイルは Qt の QStandardPaths::AppConfigLocation 配下に vm-config.json として保存します。現在のコレクション形式は schemaVersion 2 で、各 VM は安定した ID を持ちます。旧形式の単一 VM 設定は読み込み時に新形式へ移行します。

VM 名と ID はコレクション内で重複できません。保存は QSaveFile を使い、途中で書き込みが失敗した場合に既存ファイルを壊しにくい方式にしています。

## ビルド

必要なもの：C++17 対応コンパイラ、CMake 3.21 以上、Qt 6（Widgets と Test）。

```sh
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## 開発状況

| 項目 | 状態 |
|---|---|
| Windows ランチャーの基本 UI | 実装済み |
| VM 設定の保存・読み込み | 実装済み |
| 複数 VM の作成・選択・編集・削除 | 実装済み |
| 旧単一 VM 設定の移行 | 実装済み |
| 自動テスト | 実装済み・CI確認中 |
| 仮想化バックエンド | 未実装 |
| VM の実際の起動・停止 | 未実装 |
| macOS の起動 | 未実装 |

詳しい計画は docs/roadmap.md を参照してください。

## 方針と制約

- まず既存の対応済み仮想化基盤を調査し、独自ハイパーバイザーの開発は後回しにします。
- CI でのビルド成功と、実機での動作確認を区別します。
- macOS の仮想化は Apple のライセンス条件と対応環境に従います。
- Apple の起動保護、署名、Secure Boot、ライセンス制限の回避は目的に含めません。
- 一般的な Windows PC で macOS が動作するとは限りません。

## リポジトリ

- GitHub: https://github.com/shton13275-2/DarwinOS
- Actions: https://github.com/shton13275-2/DarwinOS/actions
