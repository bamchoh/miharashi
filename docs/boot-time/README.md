# Raspberry Pi 4 の起動時間を縮める実験

2026-12-24 に、電源投入から最初の画面が出るまでの時間を、ブートローダーと初期 RAM ディスク（initramfs）の側から縮められるか試した記録です。**miharashi には採用していません。** ほかの開発の参考のために残します。

## 結論

- 効いたのは **initramfs を小さくすること**。用途専用の 1.3 MB の initramfs で、約 31 秒が約 28 秒になった（約 3 秒短縮）。
- `config.txt` の細かい設定は効果がなかった。
- カーネルを展開済みにしても 0.35 秒しか縮まない。展開の時間は消えるが、読み込みが長くなる。
- ファームウェアは SD カードを **約 5 MB/秒** でしか読まない。カーネルが起動する前に読むファイルの大きさが、そのまま待ち時間になる。
- 見送った理由: 目標の 35 秒はすでに切っている。専用の initramfs は中のモジュールをカーネルの版に合わせる必要があり、更新のたびに作り直しがいる。忘れると起動しない。

## 環境

- Raspberry Pi 4（8 GB）、microSD カード、Raspberry Pi OS Lite 64bit（trixie）、カーネル 6.18.65+rpt-rpi-v8
- ルートは `overlayroot` で読み取り専用。HDMI は 3440×1440 のモニター
- 画面は miharashi（WPE WebKit 2.54）と、同じ Pi で動くデモ HMI

## 結果

| 試したこと | initramfs | カーネル開始まで | そこから最初の画面まで | 合計 |
| --- | --- | --- | --- | --- |
| 元の設定（2 回） | 12.4 MB | 13.8 / 14.4 秒 | 17.1 / 17.1 秒 | 30.9 / 31.5 秒 |
| A: 不要なファイルを抜く | 7.9 MB | 13.4 秒 | 17.0 秒 | 30.4 秒 |
| **B: 専用の initramfs** | 1.3 MB | 12.2 秒 | 15.8 秒 | **28.0 秒** |
| B + 展開済みカーネル（10.3 → 25.5 MB） | 1.3 MB | 11.8 秒 | 16.0 秒 | 27.8 秒 |
| B + `config.txt` の設定 | 1.3 MB | 12.2 秒 | 15.9 秒 | 28.0 秒 |

- 元の設定のほかは 1 回ずつの計測。元の設定でも 0.6 秒の差があったので、1 秒未満の差は誤差かもしれない。
- どれも再起動での計測。電源を抜いた状態からは測っていない。

### カーネルが始まるまでの内訳（元の設定）

| 時間 | していること |
| --- | --- |
| 0〜4.1 秒 | ログがなく不明（ブートローダーとファームウェアの読み込みとみられる） |
| 約 1.3 秒 | `config.txt` の読み込み、HDMI の確認 |
| 約 2.3 秒 | initramfs 12.4 MB の読み込み |
| 約 1.2 秒 | デバイスツリーとオーバーレイ |
| 約 2.1 秒 | カーネル 10.3 MB の読み込み |
| 約 3.3 秒 | 主にカーネルの展開（25.5 MB になる） |

この後にカーネルの初期化が約 2.5 秒（B では約 1.5 秒）、systemd の起動が約 7 秒続く。

## 試した内容

### A: 今の initramfs から不要なものを抜く

中身を展開し、この Pi の起動に使わないものを消して詰め直した。一番大きいのは `hwdb.bin`（展開後 13.7 MB、ハードウェアの名簿）。ほかに暗号化（cryptsetup、device-mapper）、NTFS、FUSE、parted を抜いた。udev を残すと libcrypto と libsystemd-shared も残るため、7.9 MB までしか減らない。

### B: 専用の initramfs

[`init-tiny.sh`](init-tiny.sh) を `/init` にし、busybox、その動作に要るライブラリ 3 つ、展開した `overlay.ko` だけを入れた。することは次の 4 つだけ。

1. `root=PARTUUID=` の区画が現れるのを待つ（最長 10 秒）
2. SD カードを読み取り専用でマウントする
3. メモリ上の書き込み層を重ねる（`overlayroot` と同じ配置）
4. 本物の `/sbin/init` に切り替える

udev を使わず、`fsck` もしない。ext4 と SD カードのドライバーがカーネルに組み込まれていることが前提。

詰め方:

```sh
(cd b && find . | LC_ALL=C sort | cpio -o -H newc -R 0:0 --quiet | zstd -19 -o ../initramfs-b)
```

### 効果がなかった設定

`disable_splash=1`、`boot_delay=0`、`force_eeprom_read=0`、`disable_poe_fan=1`、`ignore_lcd=1`、`disable_touchscreen=1`。EEPROM の設定は変えていない。

## 安全に試す方法

起動しなくなると SD カードを抜くことになるので、次の順で進めた。

1. **PC で試す。** QEMU の `raspi4b` で起動するかを見る。`root=` をわざと間違え、失敗したときに再起動へ向かうことも確かめる。
2. **1 回だけ試す。** 設定を `/boot/firmware/tryboot.txt` に書き、`sudo systemctl reboot --reboot-argument='0 tryboot'` で起動する。次の再起動では元の `config.txt` に戻る。
3. **失敗したら自動で戻す。** 試す側の `cmdline.txt` に `panic=5` を足す。initramfs が失敗して終了すると、カーネルが 5 秒後に再起動し、元の設定で立ち上がる。

`tryboot.txt` は、元の `config.txt` の後ろに次を足したもの。

```ini
[all]
cmdline=bt-cmdline.txt
auto_initramfs=0
initramfs bt-init-b followkernel
```

QEMU では、カーネルの引数に `console=ttyAMA1,115200 initcall_blacklist=bcm2835_wdt_driver_init,bcm2835_power_driver_init` が必要だった。

## 測り方

- カーネル開始まで: `sudo vclog --msg` の `Starting ARM` の時刻
- その後: `journalctl -b -o short-monotonic` で、アプリが最初の画面を出した時刻
- 合計はこの 2 つの和

## 試していないこと

- 自作の小さいカーネル。大きさが半分になれば、読み込みと展開で 2〜3 秒縮むと見積もっている。
- オーバーレイを先に組み込んだデバイスツリー（見込みは 1 秒以内）。
- カーネル開始後の約 16 秒の短縮。残りでは一番長く、縮める余地があるとすればここ。
