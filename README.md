# miharashi

WPE WebKit 専用のキオスクブラウザです。組み込み機器（Raspberry Pi 4）の画面に、1 つの Web アプリ（HMI）だけを全画面で表示し続けます。アドレスバーやタブは持たず、HMI を確実に映すことだけを受け持ちます。

設計の詳細は設計ドキュメントを参照してください。現在はマイルストーン **M2（Raspberry Pi 4 での起動）** まで動作を確認し、M3（設定と制限）と M4（自己復旧）を実装しています。

## できること

- コマンドラインで受け取った URL を 1 つ表示する（`http` / `https` / `file` のみ）
- 設定ファイル（TOML）を読み込む
- 表示できないときはエラー画面を出し、つながるまで自動で再試行する
- ページが落ちたり固まったりしたら、自動で開き直す
- 入力欄に触れると、内蔵のテンキーか英数字キーボードを出す
- 許可したサイト以外への移動を止め、右クリックメニューと文字の選択を無効にする
- 起動時に全画面にする（`--windowed` で開発用にウィンドウ表示）
- 表示バックエンドを `--display` で選ぶ（`auto` / `wayland` / `drm` / `headless`）
- 管理 API で、ほかの PC から URL の変更、再読み込み、スクリーンショットの取得をする（既定は無効）
- 操作がなくても、アラーム音などを自動で再生できる
- Raspberry Pi 4 で、電源を入れると自動で HMI を全画面表示する（systemd）
- `SIGINT` / `SIGTERM`、ディスプレイ切断、ページの `window.close()` で終了する

画面の回転は、WPE WebKit 2.54 に機能がないため未対応です。

## 必要なもの

- WPE WebKit **2.54 系**（`patches/` の修正を当て、WPEPlatform API を有効にしてビルドしたもの。pkg-config 名は `wpe-webkit-2.0` と `wpe-platform-2.0`）
- GLib 2.68 以降
- libsoup 3.2 以降
- Meson 0.63 以降、Ninja、C コンパイラ

ディストリビューションのパッケージに `wpe-platform-2.0` が含まれていない場合は、WPE WebKit をソースから `-DENABLE_WPE_PLATFORM=ON` でビルドしてください。

## ビルド

Ubuntu 26.04 では、WPE WebKit のビルドから次のスクリプトで行えます。WPE は `.wpe/` に入り、システムには入りません。

```sh
sudo ./scripts/install-deps.sh   # 依存パッケージ
./scripts/build-wpe.sh           # WPE WebKit（長時間かかる。並列数は JOBS で指定、既定 3）
./scripts/build.sh               # miharashi 本体と単体テスト
./scripts/demo.sh                # デモ HMI を全画面で表示
```

WPE WebKit を導入済みの環境では、Meson を直接使えます。

```sh
meson setup build
meson compile -C build
meson test -C build
```

WPE WebKit が見つからない環境では本体のビルドを飛ばし、単体テストだけをビルドします。本体のビルドを必須にするには `-Dlauncher=enabled` を付けます。

## 実行

PC の Wayland デスクトップ上で試す場合:

```sh
./build/miharashi --display=wayland --windowed http://localhost:8080/
```

全画面で表示する場合は `--windowed` を外します。Raspberry Pi 4 の DRM/KMS に直接出す場合は `--display=drm` を使います。

```
使い方:
  miharashi [オプション] [URL]

  -c, --config=FILE   設定ファイル（TOML）。URL の指定はコマンドラインを優先する
  -w, --windowed      全画面にせずウィンドウで表示する（開発用）
  -d, --display=KIND  表示バックエンド: auto / wayland / drm / headless（既定: auto）
  -V, --version       バージョンを表示して終了する
```

`--display` を省略すると、環境変数 `WPE_PLATFORM` か WPE の自動検出に従います。

## 設定ファイル

`--config` で TOML ファイルを指定します。Pi では `/etc/miharashi/config.toml` を読みます。知らない項目は警告して無視し、値が正しくなければ行番号を出して終了します。

```toml
url = "http://hmi.local:8080/"
allowed_origins = ["http://camera.local"]
zoom = 1.0
hide_cursor = false
text_selection = false
keypad = "auto"
audio_output = "hdmi"
retry_interval_sec = 10
response_timeout_sec = 30
idle_timeout_sec = 0

[admin]                   # 書かなければ管理 API は動かない
listen = "0.0.0.0:8800"
token_file = "/etc/miharashi/admin.token"
```

| 項目 | 既定 | 内容 |
| --- | --- | --- |
| `url` | （必須） | 表示する URL |
| `allowed_origins` | `[]` | `url` と同じサイトのほかに移動を許可するサイト。`http://ホスト名:ポート` の形で書く。`["*"]` で `http` / `https` をすべて許可 |
| `zoom` | `1.0` | 表示倍率（0.25〜5.0） |
| `hide_cursor` | `false` | マウスカーソルを隠す |
| `text_selection` | `false` | 入力欄以外の文字を選択できるようにする |
| `keypad` | `"auto"` | `auto`: タッチで触れたとき / `always`: マウスやキーボードで移ったときも / `off`: 出さない |
| `audio_output` | `"hdmi"` | 音声の出力先。`hdmi` / `headphones`（3.5mm の端子）。HDMI が 2 つあるときは、起動時にモニターがつながっている方 |
| `retry_interval_sec` | `10` | 表示できないときに再試行する間隔（秒） |
| `response_timeout_sec` | `30` | サーバーやページがこの秒数応答しなければ復旧する。5 以上、`0` で無効 |
| `idle_timeout_sec` | `0` | 操作がないままこの秒数が過ぎると `url` に戻る。5 以上、`0` で無効 |
| `admin.listen` | `127.0.0.1:8800` | 管理 API が待ち受ける IP アドレスとポート。ほかの PC から使うなら `0.0.0.0:8800` |
| `admin.token_file` | `/etc/miharashi/admin.token` | 管理 API のトークンを書いたファイル |

`allowed_origins` は iframe の中のページにも適用します。画像やスクリプト、通信（fetch など）は制限しません。止めた移動はログに残るので、必要なサイトは `journalctl _COMM=miharashi` で確認できます。新しいウィンドウを開くリンクは、同じ画面で開きます。

### 自己復旧

| 起きたこと | 動作 |
| --- | --- |
| サーバーにつながらない、応答しない、HTTP 5xx を返した | エラー画面を出し、`retry_interval_sec` ごとに `url` を読み込む |
| ページのプロセスが落ちた | すぐに `url` を開き直す。60 秒以内に続けて落ちたら、エラー画面を出して間隔をあける |
| ページの JavaScript が固まった | `response_timeout_sec` 待ってからプロセスを止め、開き直す |
| miharashi 自身が落ちた、固まった | systemd が再起動する（固まったときは 30 秒後） |

- 起動から 60 秒の間、まだ一度も表示できていないときは、2 秒ごとに再試行します。電源を入れた直後に、ネットワークや HMI の準備ができしだい表示するためです。
- 復旧すると `url` の画面に戻り、入力中の内容は消えます。
- 表示した後の通信（fetch や WebSocket など）が切れたことは検知しません。HMI 側で再接続してください。
- `idle_timeout_sec` は URL が変わっているときだけ働きます。URL を変えずに画面を切り替える HMI では、HMI 側で戻してください。

### 管理 API

設定に `[admin]` を書くと有効になります。先に Pi でトークンを作ります。

```sh
openssl rand -hex 32 | sudo install -o root -g miharashi -m 640 /dev/stdin /etc/miharashi/admin.token
sudo cat /etc/miharashi/admin.token   # 呼び出す側に設定する値
sudo systemctl restart miharashi
```

すべての要求に `Authorization: Bearer <トークン>` を付けます。

| 要求 | 動作 |
| --- | --- |
| `GET /api/status` | 状態（`ok` / `error`）、表示中の URL、バージョンを JSON で返す |
| `GET /api/screenshot` | 表示中のページを PNG で返す |
| `POST /api/reload` | ページを読み込み直す |
| `POST /api/url` | 本文に書いた URL に切り替える |

```sh
curl -H "Authorization: Bearer $TOKEN" http://<Pi のアドレス>:8800/api/screenshot -o screen.png
curl -H "Authorization: Bearer $TOKEN" --data 'http://hmi.local:8080/line2' http://<Pi のアドレス>:8800/api/url
```

- 切り替えられるのは、`url` と同じサイトと `allowed_origins` のサイトだけです。miharashi を再起動すると、設定ファイルの `url` に戻ります。
- トークンのファイルがない、32 文字より短い、ほかの利用者が読める場合は、警告をログに出し、API なしで表示を続けます。
- **通信は暗号化されません。** 同じネットワークで通信を盗み見られると、トークンも画面の内容も漏れます。信頼できる LAN だけで使い、インターネットに公開しないでください。

### 内蔵キーパッド

`type="number"`、`type="tel"`、または `inputmode` が `decimal` / `numeric` / `tel` の入力欄ではテンキー、そのほかの文字の欄では英数字キーボードを出します。日本語入力（かな漢字変換）には対応していません。

- `inputmode="numeric"` では小数点、`min` が 0 以上なら符号のキーを無効にします。
- `inputmode="none"` の欄には出しません。HMI が独自のキーパッドを持つ場合に使います。
- 「確定」は Enter キーと同じです。`keydown` を HMI に知らせ、止められなければフォームを送信します。複数行の欄では「改行」になります。

## Raspberry Pi 4 への導入

対象は Raspberry Pi OS Lite 64bit（trixie）です。PC でクロスビルドし、WPE WebKit ごと 1 つの deb にまとめます。PC には clang、lld、llvm、CMake、Ninja が必要です。

```sh
./scripts/pi/make-sysroot.sh   # Pi 用のライブラリを .wpe/pi/sysroot に用意（root 不要）
./scripts/pi/build-wpe.sh      # WPE WebKit（1 時間以上かかる。並列数は JOBS で指定、既定 3）
./scripts/pi/build-deb.sh      # .wpe/pi/deb/miharashi_<version>_arm64.deb
```

deb を Pi の `/tmp` にコピーし、Pi で次を実行します。

```sh
sudo apt install /tmp/miharashi_0.1.0_arm64.deb
sudoedit /etc/miharashi/config.toml      # 表示する URL など
sudo systemctl enable --now miharashi
```

- 専用ユーザー `miharashi` で動き、root 権限は使いません。
- tty1 の画面を使うため、Pi 本体でのログインはできなくなります。操作は SSH で行います。
- デモ HMI を Pi の中で動かす場合は、`demo/server.py` と `demo/index.html` を `/opt/miharashi/demo/` に、`packaging/miharashi-demo.service` を `/etc/systemd/system/` に置き、`sudo systemctl enable --now miharashi-demo` を実行します。

### 起動を速くする

SD カードの Pi 4 で、電源投入から HMI の表示まで約 31 秒です（ファームウェア約 15 秒、OS 約 9 秒、miharashi 約 7 秒）。目標は 35 秒以内です。次の設定を含みます。

- cloud-init を止める（初回設定が済んだ後）: `sudo touch /etc/cloud/cloud-init.disabled`
- カメラと DSI ディスプレイを使わない場合: `/boot/firmware/config.txt` の `camera_auto_detect` と `display_auto_detect` を `0` にする

initramfs やブートローダーの設定でさらに縮める実験の記録は [docs/boot-time](docs/boot-time/README.md) にあります（約 3 秒短縮。更新の手間が増えるため未採用）。

### SD カードを読み取り専用にする

電源をいきなり切っても SD カードの中身が壊れにくくなります。変更はすべてメモリに置かれ、再起動で元に戻ります。設定と動作確認がすべて済んでから有効にします。

```sh
sudo apt install overlayroot        # 初回だけ
sudo miharashi-readonly try         # 1 回だけ読み取り専用で再起動して試す
sudo miharashi-readonly enable      # 問題なければ、次の起動から読み取り専用にする
```

- `try` の後は、もう一度再起動するか電源を入れ直せば、書き込める状態に戻ります。
- ソフトの更新や設定の変更は、`sudo miharashi-readonly disable` で解除して再起動してから行い、済んだら `enable` に戻して再起動します。読み取り専用のまま行った変更は再起動で消えます。
- 今の状態は `sudo miharashi-readonly status` で分かります。
- 起動しなくなったときは、SD カードを PC に挿し、ブート領域の `cmdline.txt` から `overlayroot=tmpfs` を消すと元に戻ります。
- HMI がブラウザ側に保存したデータ（Cookie、localStorage など）も再起動で消えます。残すデータは HMI サーバー側に保存してください。
- ログも再起動で消えます。
- Pi 4 には電池で動く時計がありません。起動直後の時刻は古く、ネットワークで時刻を合わせるまで直りません。
- スワップは SD カードを使わず、圧縮したメモリだけを使います（deb を入れた時点で切り替わります）。

### 量産用の SD カードイメージを作る

公式の Raspberry Pi OS Lite に miharashi と設定を載せた、SD カード用のイメージを PC で作ります。root 権限は不要です。

```sh
./scripts/pi/build-deb.sh
./scripts/pi/build-image.sh --config my-config.toml --ssh-key ~/.ssh/id_ed25519.pub
# → .wpe/image/miharashi-<version>.img.xz
```

できたイメージは、Raspberry Pi Imager の「カスタムイメージ」で SD カードに書き込みます。

> **Imager の OS の設定（ユーザー名、Wi-Fi など）は使わないでください。** 使うか聞かれたら「いいえ」を選びます。以前の設定が保存されていることもあります。使うと miharashi の初回設定が上書きされ、何分待ってもログイン画面のまま進みません。`login:` の前の名前が `miharashi` で始まっていなければ、この状態です。設定を使わずに書き直してください。

初回起動では、Pi が自分で導入と設定を行います。

1. モニターと電源をつなぎます。ネットワークは不要です。5 分ほどかかります。途中でログイン画面が出ますが、終わるまで電源を切らないでください。
2. 自動で再起動し、HMI が表示されたら完了です。以後、SD カードは読み取り専用です。

- 途中で電源が切れたときや失敗したときは、電源を入れ直すと最初からやり直します。経過は、ブート領域の `miharashi/firstboot.log` に残ります。SD カードを PC に挿しても読めます。
- ホスト名は `miharashi-<基板の番号の末尾 6 桁>` です。SSH のホスト鍵と、管理 API のトークン（設定に `[admin]` があるとき）は、1 台ごとに別々に作ります。トークンは Pi で `sudo cat /etc/miharashi/admin.token` を実行して確認します。
- 保守用のログインは `ssh admin@<Pi のアドレス>` です。登録した鍵だけを受け付け、パスワードでは入れません。この鍵で全台を操作できるので、秘密鍵は厳重に保管してください。
- モニターをつながずに初回設定をすると、描画と音声の準備を保存できず、毎回の起動や最初の音が遅くなります。
- ネットワークは有線の DHCP が既定です。固定アドレスや Wi-Fi を使うときは、書き込んだ SD カードのブート領域にある `network-config` を、初回起動の前に編集します。
- `--demo` を付けると、デモ用の HMI も入ります。ほかのオプションは `--help` で確認できます。
- DSI ディスプレイを使わない場合は、上の「起動を速くする」の設定で少し速くなります（イメージではカメラだけを止めています）。

## ソースの構成

| ファイル | 役割 |
| --- | --- |
| `src/main.c` | 起動、シグナル処理、メインループ |
| `src/options.c` | コマンドライン引数の解析と URL の検証（WPE に依存しない） |
| `src/settings.c` | 設定ファイルの読み込みと検証（WPE に依存しない） |
| `src/keypad.c` `src/keypad.js` | 内蔵キーパッド（テンキーと英数字キーボード） |
| `src/audio.c` | 音声の出力先の選択（WPE に依存しない） |
| `src/restrict.c` `src/origin.c` | 移動先・メニュー・選択などの制限と、許可するサイトの判定 |
| `src/recover.c` `src/watchdog.c` | 自己復旧と、systemd への生存通知 |
| `src/admin.c` `src/token.c` | 管理 API と、トークンの読み込み・照合 |
| `src/shell.c` | WebView を作って URL を読み込むシェル |
| `src/platform.c` | WPEPlatform API の薄いラッパー。`wpe_*` の呼び出しはここに閉じ込める |
| `scripts/` | WPE WebKit と本体のビルド、デモの起動 |
| `patches/` | WPE WebKit に当てる修正。ビルド時に自動で当てる |
| `scripts/pi/` | Pi 4 向けのクロスビルドと deb の作成 |
| `packaging/` | systemd ユニット、設定の初期値、deb のスクリプト |
| `demo/` | デモ HMI（飲料の充填ラインの模擬）。画面の自動切り替え、アニメーション、アラームの自動発生つき（認証なし。テスト専用） |
| `docs/` | 実験の記録 |
| `tests/` | 単体テストと、ヘッドレスの WebKit を使うキーパッド・制限・復旧・管理 API のテスト（GLib の GTest） |
| `third_party/` | 取り込んだライブラリ（TOML パーサ tomlc17） |
