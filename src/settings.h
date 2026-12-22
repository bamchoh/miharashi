/* miharashi - 設定ファイル（TOML）の読み込み
 *
 * WPE に依存しないので、WPE が入っていない環境でも単体テストできる。
 */
#pragma once

#include <gio/gio.h>
#include <glib.h>

G_BEGIN_DECLS

typedef enum {
    MH_KEYPAD_AUTO = 0, /* タッチで入力欄に触れたときだけ出す */
    MH_KEYPAD_ALWAYS,   /* マウスやキーボードで入力欄に移ったときも出す */
    MH_KEYPAD_OFF,      /* 出さない */
} MhKeypadMode;

/* 音声の出力先 */
typedef enum {
    MH_AUDIO_HDMI = 0,
    MH_AUDIO_HEADPHONES, /* 3.5mm の端子 */
} MhAudioOutput;

typedef struct {
    char *url; /* 表示する URL。設定になければ NULL */
    GStrv allowed_origins; /* 移動を許可するオリジン。なければ NULL（url と同じオリジンだけ） */
    double zoom;            /* 表示倍率 */
    gboolean hide_cursor;
    gboolean text_selection; /* 入力欄以外の文字を選択できるか */
    MhKeypadMode keypad;
    MhAudioOutput audio_output;
    guint retry_interval_sec;   /* 表示できないときに再試行する間隔 */
    guint idle_timeout_sec;     /* 操作がないとき最初の画面に戻るまで。0 なら戻らない */
    guint response_timeout_sec; /* サーバーやページの応答を待つ時間。0 なら監視しない */
    char *admin_listen;     /* 管理 API の「アドレス:ポート」。NULL なら使わない */
    char *admin_token_file;
} MhSettings;

#define MH_SETTINGS_ERROR (mh_settings_error_quark())
GQuark mh_settings_error_quark(void);

typedef enum {
    MH_SETTINGS_ERROR_READ,  /* ファイルを読めない */
    MH_SETTINGS_ERROR_PARSE, /* TOML として正しくない */
    MH_SETTINGS_ERROR_VALUE, /* 値の型や内容が正しくない */
} MhSettingsError;

/* 既定値で初期化する。 */
void mh_settings_init(MhSettings *settings);

/* path の設定を読む。書かれていない項目は既定値になる。
 * 知らない項目は警告して無視する。失敗時は settings を既定値にして FALSE を返す。 */
gboolean mh_settings_load(const char *path, MhSettings *settings, GError **error);

/* 「アドレス:ポート」を解釈する。IPv6 は [::]:8800 の形。正しくなければ NULL。 */
GSocketAddress *mh_settings_parse_listen(const char *text);

void mh_settings_clear(MhSettings *settings);

G_END_DECLS
