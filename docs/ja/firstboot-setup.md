# DarwinOSホストの初回セットアップ

DarwinOS Debian 13 Liveホストは、起動時にsystemdから初回セットアップを実行してからデスクトップを開始する。

## 自動処理

`darwinos-firstboot.service` が `darwinos-desktop.service` より先に実行される。セットアップスクリプトは `/usr/local/sbin/darwinos-firstboot-setup`。

- 専用ユーザー `darwinos` のホーム配下に作業用ディレクトリを準備する。
  - `Documents` / `Downloads`
  - `VMs` / `Assets` / `Logs`
  - `~/.config/DarwinOS/DarwinOS Lite` / `~/.local/share/DarwinOS/DarwinOS Lite`
- QEMU実行ファイル、NetworkManager、`/dev/kvm` のアクセス可否を確認する。
- `~/DarwinOS-firstboot-report.txt` に初回セットアップ結果を記録する。
- `/var/lib/darwinos/first-boot-v1.complete` を作成し、同じLiveセッション内での再実行を安全にスキップする。
- 完了時にシリアルログへ `DARWINOS_FIRSTBOOT_SETUP_COMPLETE` を出力する。

KVMが使えなくても初回セットアップは失敗扱いにしない。ランチャー側の既存バックエンド選択に任せ、KVMが利用できなければTCGを使用できる。

## 永続化について

現在のISOはLive環境。上記マーカー、ユーザーディレクトリ、レポートはLiveセッション内に作られる。永続化オーバーレイや専用データ領域を構成しない限り、再起動後に保持される保証はない。これは初回セットアップの自動化とは別の実装項目。

初回レポートとホスト診断レポートは別ファイル。

- `~/DarwinOS-firstboot-report.txt`: 初回セットアップが準備した項目と依存コンポーネントの確認
- `~/DarwinOS-host-diagnostics.txt`: CPU仮想化、メモリ、KVM API、QEMU、デスクトップ環境の詳細診断

## テスト

ローカルまたはCIで次を実行する。

```sh
sh tests/firstboot-setup-smoke.sh
```

テストは一時ディレクトリを使い、初回実行で必要なディレクトリとレポートが作られること、2回目の実行でレポートが変更されないことを確認する。UEFIスモークテストでは、初回セットアップ完了のシリアルマーカーも検査する。
