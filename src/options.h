/* miharashi - コマンドライン引数の解析
 *
 * WPE に依存しないので、WPE が入っていない環境でも単体テストできる。
 */
#pragma once

#include <glib.h>

G_BEGIN_DECLS

typedef enum {
    MH_DISPLAY_AUTO = 0, /* WPE に任せる（環境変数 WPE_PLATFORM か自動検出） */
    MH_DISPLAY_WAYLAND,
    MH_DISPLAY_DRM,
    MH_DISPLAY_HEADLESS,
} MhDisplayKind;

typedef struct {
    char *url;             /* 表示する URL（http / https / file）。省略時は NULL */
    char *config;          /* 設定ファイルのパス。省略時は NULL */
    gboolean windowed;     /* TRUE なら全画面にしない（開発用） */
    MhDisplayKind display; /* 使う WPEPlatform のバックエンド */
} MhOptions;

#define MH_OPTIONS_ERROR (mh_options_error_quark())
GQuark mh_options_error_quark(void);

typedef enum {
    MH_OPTIONS_ERROR_NO_URL,
    MH_OPTIONS_ERROR_TOO_MANY_ARGS,
    MH_OPTIONS_ERROR_BAD_URL,
    MH_OPTIONS_ERROR_BAD_DISPLAY,
} MhOptionsError;

/* argv を解析して out に詰める。--help / --version の場合は
 * *exit_now を TRUE にして TRUE を返す。失敗時は FALSE と error を返す。 */
gboolean mh_options_parse(int argc, char **argv, MhOptions *out,
                          gboolean *exit_now, GError **error);

void mh_options_clear(MhOptions *options);

/* MhDisplayKind に対応する WPE のディスプレイ拡張名。AUTO なら NULL。 */
const char *mh_display_kind_to_extension(MhDisplayKind kind);

/* URL として受け付けるかどうか（http / https / file のみ）。 */
gboolean mh_url_is_acceptable(const char *url, GError **error);

G_END_DECLS
