# DarwinOS Lite

DarwinOS Lite は、Windows 11 x86-64 を初期ホスト目標として、macOS ゲストの起動を目指す軽量ランチャー／仮想マシン管理基盤の試作です。現在は Windows 向け Qt 6 アプリとして開発しています。

**最初の起動対象は macOS 26 Tahoe です。** macOS 27 以降への対応は、macOS 26 のインストーラー起動・インストール・初回起動を確認した後の段階とします。

## 長期目標：Windowsなしで起動するDarwinOS

Windows版ランチャーは最初の開発・検証段階です。最終目標は、PCの電源投入後にUEFIからDarwinOSを直接起動し、DarwinOS自身がホスト環境となってmacOS仮想マシンを管理・実行できるようにすることです。最終利用時にWindowsのインストールは必要としません。

これはmacOSをベアメタルで直接起動するという意味ではありません。DarwinOSが起動可能なホスト環境と仮想化基盤を提供し、その上でmacOSゲストを動かす構想です。スタンドアロン版のホストOSはDebian 13 minimal amd64を暫定採用し、QEMU/KVMを使う方針です。UEFIブートチェーン、パーティション、更新・復旧方式はまだ確定していません。

Windows版は開発・比較用として維持しつつ、現在はWindowsなしで起動するDebianベースのホストイメージも並行して開発しています。詳細は [docs/roadmap.md](docs/roadmap.md) を参照してください。

## スタンドアロンホストの現在地

- Debian 13 (trixie) amd64のUEFI live ISOをGitHub Actionsで生成。
- DarwinOSLiteをLinux向けにビルドしてイメージへ格納し、起動時にグラフィカルセッションから自動起動。
- QEMU、QEMU utilities、OVMF、Qt 6、Xorg、Openbox、NetworkManagerを同梱。\n- 初回起動時にsystemd oneshotでユーザーディレクトリとセットアップレポートを準備し、完了後にランチャーを起動。
- LinuxではQEMUがKVM対応で、実行ユーザーが`/dev/kvm`へアクセスできる場合だけKVMを選択し、それ以外はTCGへフォールバック。
- ゲスト起動前に`MemAvailable`とcgroup v2のメモリ制限を確認し、ホスト用メモリを残す。
- CIのUEFI/TCGテストはカーネル、デスクトップセッション、DarwinOSLiteプロセスの起動を検査。実機のKVM、デバイス互換性、macOS 26ゲスト起動はまだ未検証。

このISOは開発用ライブイメージであり、インストーラやWindowsディスクを書き換えるものではありません。

**現時点で macOS ゲストの起動成功は未確認です。** QEMU プロセスの起動・停止と QMP 管理に加え、OVMF ファームウェア、OpenCore ディスク、macOS 用仮想ディスク、任意のインストーラー ISO を接続する引数生成を実装しています。実際の OpenCore 起動・インストーラー表示・macOS インストールはまだ検証できていません。

## 現在の機能

- 複数 VM の登録・一覧・選択・編集・削除
- CPU、メモリ、仮想ディスク容量の設定と検証
- バージョン付き JSON 保存（schemaVersion 2）
- 旧単一 VM 設定から複数 VM 形式への自動移行
- 仮想化バックエンド共通インターフェース
- ホスト OS・CPU アーキテクチャ・Windows から利用可能な CPU 仮想化機能の診断表示
- PATH 上の QEMU 実行ファイル・バージョン・QEMU ビルド内の WHPX 対応状況の診断
- DISM による Windows WHPX オプション機能の読み取り専用状態確認（有効・無効・不明）
- QEMU プロセスの非同期起動・QMP 接続・停止（ゲスト OS の起動とは区別）\n- 初期ゲスト CPU プロファイルとして Haswell-noTSX を指定（WHPX 実機検証は未完了）
- OVMF / OpenCore + Recovery EFI ディスク（raw/VHDX）/ system qcow2 の接続と、任意の macOS インストーラー ISO の CD-ROM 接続
- ブート資産設定時のQEMU画面表示、標準VGA、USBキーボード・ポインター
- ブート資産設定時のIntel E1000仮想NICとユーザーモードNAT（ゲスト側の通信は未検証）
- VM ごとの OVMF variables ファイルと sparse qcow2 ディスクの準備
- Qt Test / CTest による自動テスト
- GitHub Actions による Windows ビルド・テスト
- GitHub Actions による Linux 上の QEMU / QMP ヘッドレス動作テスト（ゲスト OS は起動せず、JSON 診断レポートを Artifact 保存）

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
| QEMU 実行ファイル・バージョン・ビルド内 WHPX 対応検出 | 実装済み |
| Windows WHPX オプション機能の状態検出 | 実装済み（照会失敗時は不明） |
| QEMU プロセス・QMP 実行基盤 | 実装済み（最小ヘッドレス構成） |
| QEMU プロセスの起動・停止 | 実装済み |
| UEFI / OpenCore + Recovery disk（raw/VHDX）/ system disk / installer ISO の QEMU 接続 | 実装済み（引数生成・設定保存。実機未検証） |\n| ゲスト CPU プロファイル | Haswell-noTSX を初期候補として指定（実機未検証） |
| OpenCore の実起動・macOS 26 インストーラー表示 | 未検証 |
| 仮想NIC / NAT のQEMU引数設定 | 実装済み（ゲスト側通信は未検証） |
| macOS 26 のインストール・初回起動 | 未検証 |

ホスト初回セットアップは [docs/ja/firstboot-setup.md](docs/ja/firstboot-setup.md) を参照。詳しい計画は docs/roadmap.md、docs/backend-selection.md、docs/standalone-architecture.md、docs/qemu-runtime.md を参照してください。Windows のホスト診断・EFI 検証・ストレージ準備は [docs/setup-automation.md](docs/setup-automation.md) と `scripts/Setup-DarwinOS.ps1` を参照してください。

## 制約

- WHPX の有効状態と、QEMU バイナリが WHPX 対応であることは別々に確認する必要があります。
- QEMU + WHPX が使えても、macOS 26 の起動成功を保証しません。
- CI の成功は実機動作や macOS 起動を保証しません。

## リポジトリ

- GitHub: https://github.com/shton13275-2/DarwinOS
- Actions: https://github.com/shton13275-2/DarwinOS/actions

Pre-boot asset validation is available through `scripts/validate-darwinos-assets.py`. It checks the OpenCore EFI layout, parses `config.plist`, verifies referenced drivers/enabled kext directories, and checks for the macOS Recovery image/chunklist pair. CI tests the validator with synthetic fixtures; private EFI/Recovery assets are not uploaded or required.


OpenCore schema validation is available by passing the matching release's `ocvalidate` executable with `--ocvalidate` to `scripts/validate-darwinos-assets.py`. CI also smoke-tests the official OpenCore 1.0.8 validator against its bundled sample configuration; this does not substitute for validating a user's private EFI.


A standalone OpenCore configuration can be checked without a mounted EFI volume using `scripts/validate-darwinos-assets.py --config-plist <path> --require-config --ocvalidate <matching-ocvalidate-path>`. CI exercises this command against the official OpenCore 1.0.8 Sample.plist and uploads a JSON report.
