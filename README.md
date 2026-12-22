# miharashi

WPE WebKit 専用のキオスクブラウザです。組み込み機器（Raspberry Pi 4）の画面に、1 つの Web アプリ（HMI）だけを全画面で表示し続けます。アドレスバーやタブは持たず、HMI を確実に映すことだけを受け持ちます。

設計の詳細は設計ドキュメントを参照してください。現在はマイルストーン **M1（最小ランチャー）** の段階です。

## M1 でできること

- コマンドラインで受け取った URL を 1 つ表示する（`http` / `https` / `file` のみ）
- 起動時に全画面にする（`--windowed` で開発用にウィンドウ表示）
- 表示バックエンドを `--display` で選ぶ（`auto` / `wayland` / `drm` / `headless`）
- `SIGINT` / `SIGTERM`、ディスプレイ切断、ページの `window.close()` で終了する

設定ファイル、オリジン制限、エラー画面と再試行、自動復旧は M3 以降で入れます。

## 必要なもの

- WPE WebKit **2.54 系**（WPEPlatform API を有効にしてビルドしたもの。pkg-config 名は `wpe-webkit-2.0` と `wpe-platform-2.0`）
- GLib 2.68 以降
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

全画面で表示する場合は `--windowed` を外します。Raspberry Pi 4 の DRM/KMS に直接出す場合は `--display=drm` を使います（M2 で確認予定）。

```
使い方:
  miharashi [オプション] URL

  -w, --windowed      全画面にせずウィンドウで表示する（開発用）
  -d, --display=KIND  表示バックエンド: auto / wayland / drm / headless（既定: auto）
  -V, --version       バージョンを表示して終了する
```

`--display` を省略すると、環境変数 `WPE_PLATFORM` か WPE の自動検出に従います。

## ソースの構成

| ファイル | 役割 |
| --- | --- |
| `src/main.c` | 起動、シグナル処理、メインループ |
| `src/options.c` | コマンドライン引数の解析と URL の検証（WPE に依存しない） |
| `src/shell.c` | WebView を作って URL を読み込むシェル |
| `src/platform.c` | WPEPlatform API の薄いラッパー。`wpe_*` の呼び出しはここに閉じ込める |
| `scripts/` | WPE WebKit と本体のビルド、デモの起動 |
| `demo/` | 模擬データを出すデモ HMI サーバー（認証なし。テスト専用） |
| `tests/` | 単体テスト（GLib の GTest） |
