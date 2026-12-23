# DarwinOS Lite

DarwinOS Lite は、対応した環境での macOS 利用を将来的に調査する、軽量ランチャー／仮想マシン管理基盤の試作です。現在は Windows 向け Qt 6 アプリとして開発しています。

**現時点で macOS や仮想マシンの実行はできません。** 仮想化バックエンドの共通インターフェースと、未対応環境を明示する安全な仮バックエンドまでを実装しています。

## 現在の機能

- 複数 VM の登録・一覧・選択・編集・削除
- CPU、メモリ、仮想ディスク容量の設定と検証
- バージョン付き JSON 保存（schemaVersion 2）
- 旧単一 VM 設定から複数 VM 形式への自動移行
- 仮想化バックエンド共通インターフェース
- ホスト OS・CPU アーキテクチャ・Windows から利用可能な CPU 仮想化機能の診断表示
- 未対応バックエンドでは Start/Stop を失敗として返し、起動したと誤表示しない
- Qt Test / CTest による自動テスト
- GitHub Actions による Windows ビルド・テスト

## ビルド

必要なもの：C++17 対応コンパイラ、CMake 3.21 以上、Qt 6（Widgets と Test）。

```sh
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## 状況

| 機能 | 状態 |
|---|---|
| ランチャー UI | 実装済み |
| 複数 VM 管理・設定保存 | 実装済み |
| 旧設定の移行 | 実装済み |
| バックエンド共通インターフェース | 実装済み |
| ホスト環境の基本診断 | 実装済み |
| 実際の仮想化バックエンド | 未実装 |
| VM の実起動・停止 | 未実装 |
| macOS の起動 | 未実装 |
| 最新変更の CI 検証 | 実行待ち／確認中 |

詳しい計画は docs/roadmap.md を参照してください。

## 制約

- macOS の仮想化は Apple のライセンス条件と対応環境に従います。
- 一般的な Windows PC で macOS が動作するとは限りません。
- Apple の起動保護、署名、Secure Boot、ライセンス制限の回避は目的に含めません。
- CI の成功は実機動作や macOS 起動を保証しません。

## リポジトリ

- GitHub: https://github.com/shton13275-2/DarwinOS
- Actions: https://github.com/shton13275-2/DarwinOS/actions
