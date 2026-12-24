# 実機テスト手順（Intel Core i5-14400 / RTX 4060）

この手順は、DarwinOSのDebian 13ベースLive ISOをWindows PCへインストールせず、USBから一時起動して確認するためのもの。最初の合格目標は、実機でDarwinOSのデスクトップを起動し、QEMUの `-accel kvm` でLinuxゲストを実際に起動すること。macOS 26の起動確認とは別の段階として扱う。

## 1. 対象PC

| 部品 | 構成 |
|---|---|
| CPU | Intel Core i5-14400（Intel VT-x / VT-d対応、UHD Graphics 730内蔵） |
| GPU | NVIDIA GeForce RTX 4060 8GB |
| マザーボード | ASUS TUF GAMING Z790-PLUS WIFI D4 |
| メモリ | DDR4 16GB（8GB × 2） |
| 初回の表示接続 | 現在のRTX 4060側のモニター接続を維持して試す |

メモリ16GBでも初期の軽量Linuxゲスト検証は可能。ただし、ホストOS・デスクトップ・QEMU自身もメモリを使うため、ゲストには最初1GBを割り当てる。複数VMやmacOSゲストの実用性を保証するものではない。

## 2. 用意するもの

- USBメモリ（8GB以上を推奨。書き込み時に中身は消去される）
- Windows PCとインターネット接続
- ISOを書き込むツール（Rufusなど）
- Linuxゲスト検証用のAlpine Linux x86_64 Standard ISO
- 可能なら有線LAN。Wi-Fiは無線チップとドライバによって認識状況が異なる

**注意：** USBメモリの内容はISO書き込みで消える。必要なデータを事前に別の場所へコピーし、書き込み先デバイスを容量・名前で必ず確認する。初回テストでは内蔵SSDのパーティション変更、フォーマット、インストールを行わない。

## 3. DarwinOS ISOを取得・検証する

現時点で記録されている実機テスト候補は次のビルド。

- ISO Build #38: https://github.com/shton13275-2/DarwinOS/actions/runs/51516587001
- Artifact名: `DarwinOS-Debian13-host-iso`
- Artifact ID: `17739439122`
- ISO SHA-256: `06bdf363899bc05663698d68538e23e530146f0f484adb3176b414164b8e22e2`
- UEFI Smoke Test #22: https://github.com/shton13275-2/DarwinOS/actions/runs/51517764928

GitHub ActionsのBuild #38ページを開き、Artifactsから `DarwinOS-Debian13-host-iso` をダウンロードする。ZIPを展開してISOを取り出す。Artifactが期限切れなどで取得できない場合は、Actionsの最新成功ビルドを使い、そのビルドのログ・Artifactに記載されたSHA-256へ読み替える。上記ハッシュを別ビルドのISOに流用しない。

Windows PowerShellで、実際のISOパスを指定してハッシュを確認する。

```powershell
Get-FileHash "C:\path\to\DarwinOS.iso" -Algorithm SHA256
```

Build #38を使う場合、結果が次と完全一致すること。

```text
06bdf363899bc05663698d68538e23e530146f0f484adb3176b414164b8e22e2
```

一致しなければUSBへ書き込まず、ISOを再取得する。

## 4. USBを作成する

1. USBメモリをWindows PCへ接続する。
2. Rufusを起動し、「デバイス」で対象USBを選択する。
3. 「ブートの種類」で取得したDarwinOS ISOを指定する。
4. パーティション方式・書き込み方式は、まずRufusがISOに対して提示する推奨値を使う。UEFI起動を想定する。
5. 書き込み先がUSBであることをもう一度確認して開始する。
6. 完了したらWindowsをシャットダウンする。

USB作成時にWindowsからフォーマットを促されても、USB内のパーティションを不用意に初期化しない。

## 5. BIOS / UEFI設定を確認する

ASUS TUF GAMING Z790-PLUS WIFI D4のUEFI設定で、Intel仮想化機能を有効にする。BIOSバージョンにより項目名・配置が異なる場合がある。

1. PC起動時に `Delete` キーを押してUEFI設定へ入る。
2. `F7` でAdvanced Modeへ切り替える。
3. `Advanced > CPU Configuration` を開く。
4. `Intel (VMX) Virtualization Technology` を `Enabled` にする。
5. `Advanced > System Agent (SA) Configuration` などに `VT-d` が表示される場合は `Enabled` にする。
6. 変更を保存して再起動する。

Secure Bootやストレージモードなど、関係のない設定は初回テストのために変更しない。BitLockerを使っているWindows環境では、ファームウェア設定変更の前に回復キーを確認しておく。

### 映像出力

初回は現在のRTX 4060側のHDMI / DisplayPort接続のままで起動を試す。画面が出ない場合の切り分けとして、PCをシャットダウンしてからモニターケーブルをマザーボード側の映像出力へ移し、UHD Graphics 730でも試す。

マザーボード側の映像出力を使うには、UEFIで内蔵グラフィックスが無効化されていないことが必要。設定名はBIOSバージョンにより異なる。最初からRTX 4060のGPUパススルーやNVIDIAドライバ設定を行う必要はない。

## 6. USBからLive起動する

1. USBを接続して電源を入れる。
2. メーカーのブートメニューキーを押す（ASUSデスクトップでは `F8` が一般的。機種・設定によって異なる）。
3. `UEFI: <USB名>` の項目を選ぶ。
4. DarwinOSの起動を待つ。

初回はLive環境の起動だけを行う。インストール、内蔵SSDのパーティション操作、Windows領域の変更は行わない。

起動後、以下を確認する。

- デスクトップが表示される。
- DarwinOS Liteランチャーが表示される。
- New VM / START / STOPなどの操作部品が画面内に表示される。
- キーボードとマウスが使える。
- 画面解像度・表示に大きな問題がない。
- 有線LANまたはWi-Fiが認識される（Wi-Fiはチップ依存）。

## 7. ホスト診断を保存する

DarwinOSの端末を開き、診断スクリプトを実行する。

```bash
/usr/local/bin/darwinos-host-diagnostics
```

初回起動時には自動セットアップも実行され、`~/Documents`、`~/Downloads`、`~/VMs`、`~/Assets`、`~/Logs` などの作業用ディレクトリが準備される。初回セットアップ結果は `~/DarwinOS-firstboot-report.txt` に記録される。\n\n```bash\ncat ~/DarwinOS-firstboot-report.txt\n```\n\nこのレポートはLiveセッション内の状態確認用。永続化オーバーレイや専用データ領域をまだ構成していないため、再起動後の保持は保証されない。\n\nホスト詳細診断スクリプトは次のレポートを作成する。

```text
~/DarwinOS-host-diagnostics.txt
```

内容を表示する。

```bash
cat ~/DarwinOS-host-diagnostics.txt
```

特に以下を確認する。

- Architectureが `x86_64`
- CPU virtualization flagがpresent（Intelでは `vmx`）
- `/dev/kvm` が存在する
- 現在の `darwinos` ユーザーが `/dev/kvm` を読み書きできる
- KVM API version 12
- QEMUのバージョンと利用可能アクセラレータ
- KVM acceleration initialization probeがPASSED

追加の基本確認コマンド：

```bash
id
grep -m1 -oE '\\b(vmx|svm)\\b' /proc/cpuinfo
ls -l /dev/kvm
test -r /dev/kvm && echo "KVM read: OK" || echo "KVM read: NG"
test -w /dev/kvm && echo "KVM write: OK" || echo "KVM write: NG"
free -h
```

診断スクリプトのKVM初期化プローブは、ゲストCPUを `-S` で停止したままQEMUのKVM初期化を試すもの。PASSEDだけではゲスト命令がKVMで実行された証明にはならない。

## 8. KVMでLinuxゲストを実際に起動する

### 8.1 ゲストISOを用意する

Alpine Linux公式サイトから、x86_64のStandard ISOを別途取得する。

- 公式ダウンロード: https://alpinelinux.org/downloads/
- アーキテクチャ: x86_64
- 種類: Standard

ISOをDarwinOSから読み取れる場所へ置く。USBストレージなどを使う場合は、デバイス名を決めつけず、`lsblk -f` で対象を確認してからマウントする。内蔵Windowsディスクを誤って操作しない。

### 8.2 QEMUを起動する

以下はISOが `$HOME/Downloads/alpine-standard-x86_64.iso` にある場合の例。実際のファイル名・場所に合わせて変更する。

```bash
qemu-system-x86_64 \
  -machine q35 \
  -accel kvm \
  -cpu host \
  -m 1024 \
  -smp 2 \
  -cdrom "$HOME/Downloads/alpine-standard-x86_64.iso" \
  -boot order=d \
  -netdev user,id=net0 \
  -device virtio-net-pci,netdev=net0 \
  -display gtk
```

最初はゲストメモリ1GB、CPU 2個で試す。ホスト診断でMemAvailableが少ない場合は実行を中止し、不要なアプリを閉じるか、より軽い条件にする。メモリ不足時にホストが不安定になるような割り当てはしない。

### 8.3 合格条件

Alpine Linuxの起動後、ゲスト側のシェルで実行する。

```sh
uname -m
```

`x86_64` と表示されることを確認する。さらにネットワークインターフェースを確認する。

```sh
ip addr
```

必要に応じてAlpineの起動・ログイン手順に従ってネットワークを確認する。テスト終了時はゲスト内で `poweroff` を実行する。

**KVM実動作の合格条件：** QEMUを明示的に `-accel kvm` で起動し、Linuxゲストが起動して、ゲスト内コマンドを実行できること。QEMUウィンドウが開いただけ、またはKVM初期化プローブがPASSEDになっただけでは合格にしない。TCGへ自動フォールバックした結果をKVM成功として記録しない。

## 9. トラブルシューティング

| 症状 | 確認すること |
|---|---|
| USBがブートメニューに出ない | ISO書き込み、USBポート、UEFIブート項目 |
| USBから起動しない | ISOのSHA-256、Rufusの書き込み結果、UEFI設定 |
| 起動中に画面が消える | RTX 4060側とマザーボード側の映像出力を切り替えて比較 |
| `vmx` が見つからない | BIOSのIntel VMX設定、CPU情報 |
| `/dev/kvm` がない | BIOS仮想化設定、Linuxカーネル・KVMモジュールの状態 |
| Permission denied | `id`、`ls -l /dev/kvm`、ユーザーのグループ・デバイス権限 |
| KVM APIが使えない | 診断レポート全文、`dmesg` のKVM関連ログ |
| QEMUのGTK表示に失敗 | QEMU display backend、デスクトップセッション |
| Alpineゲストが起動しない | QEMUのエラー全文、ISOパス、MemAvailable |

問題が起きたら、エラー全文と `~/DarwinOS-host-diagnostics.txt` を保存する。原因が分からないまま内蔵ディスクやBIOSの無関係な設定を変更しない。

## 10. Windowsへ戻る

ゲストVMを終了し、DarwinOSをシャットダウンする。PCの電源が切れてからUSBを抜き、通常どおりWindows Boot Managerから起動する。今回の手順では内蔵ストレージに変更を加えない。

## 11. 実機テスト記録

次の項目を記録する。

- PC構成とBIOSバージョン
- ISOのビルド番号とSHA-256
- USBからのUEFI起動結果
- 画面出力（RTX 4060 / UHD 730のどちらか）
- キーボード・マウス・ストレージ・ネットワーク認識
- `DarwinOS-host-diagnostics.txt`
- `/dev/kvm` の権限とKVM API結果
- KVM指定のQEMUコマンド、終了コード、ゲスト画面・ゲスト内コマンドの結果

## 現在の検証範囲と未確認事項

CIではBuild #38のISO構造検証と、Build #38のArtifactを使ったUEFI Smoke Test #22（OVMF + 外側QEMU TCG）に成功している。CIスクリーンショットではDarwinOS Liteランチャーと操作ボタンの表示も確認済み。

ただし、これは対象PCでのUSB起動、RTX 4060の表示、実機KVMゲスト実行を証明しない。これらはこの手順で初めて確認する。macOS 26ゲストの起動・インストールも別途未検証であり、LinuxゲストのKVM実行成功後に進める。
