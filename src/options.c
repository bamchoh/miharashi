/* miharashi - コマンドライン引数の解析 */
#include "options.h"

#include "config.h"

#include <string.h>

G_DEFINE_QUARK(mh-options-error-quark, mh_options_error)

static const struct {
    const char *name;
    MhDisplayKind kind;
    const char *extension;
} display_table[] = {
    { "auto", MH_DISPLAY_AUTO, NULL },
    { "wayland", MH_DISPLAY_WAYLAND, "wayland" },
    { "drm", MH_DISPLAY_DRM, "drm" },
    { "headless", MH_DISPLAY_HEADLESS, "headless" },
};

const char *mh_display_kind_to_extension(MhDisplayKind kind)
{
    for (gsize i = 0; i < G_N_ELEMENTS(display_table); i++) {
        if (display_table[i].kind == kind)
            return display_table[i].extension;
    }
    return NULL;
}

static gboolean parse_display(const char *value, MhDisplayKind *kind, GError **error)
{
    for (gsize i = 0; i < G_N_ELEMENTS(display_table); i++) {
        if (g_ascii_strcasecmp(value, display_table[i].name) == 0) {
            *kind = display_table[i].kind;
            return TRUE;
        }
    }
    g_set_error(error, MH_OPTIONS_ERROR, MH_OPTIONS_ERROR_BAD_DISPLAY,
                "--display に指定できるのは auto / wayland / drm / headless です（指定値: %s）",
                value);
    return FALSE;
}

gboolean mh_url_is_acceptable(const char *url, GError **error)
{
    g_autoptr(GError) parse_error = NULL;
    g_autoptr(GUri) uri = g_uri_parse(url, G_URI_FLAGS_NONE, &parse_error);
    if (!uri) {
        g_set_error(error, MH_OPTIONS_ERROR, MH_OPTIONS_ERROR_BAD_URL,
                    "URL として解釈できません: %s (%s)", url, parse_error->message);
        return FALSE;
    }

    const char *scheme = g_uri_get_scheme(uri);
    if (g_ascii_strcasecmp(scheme, "http") == 0 || g_ascii_strcasecmp(scheme, "https") == 0) {
        const char *host = g_uri_get_host(uri);
        if (!host || !*host) {
            g_set_error(error, MH_OPTIONS_ERROR, MH_OPTIONS_ERROR_BAD_URL,
                        "URL にホスト名がありません: %s", url);
            return FALSE;
        }
        return TRUE;
    }
    if (g_ascii_strcasecmp(scheme, "file") == 0)
        return TRUE;

    g_set_error(error, MH_OPTIONS_ERROR, MH_OPTIONS_ERROR_BAD_URL,
                "使える URL は http / https / file だけです: %s", url);
    return FALSE;
}

gboolean mh_options_parse(int argc, char **argv, MhOptions *out,
                          gboolean *exit_now, GError **error)
{
    gboolean windowed = FALSE;
    gboolean version = FALSE;
    g_autofree char *display = NULL;
    g_autofree char *config = NULL;
    g_auto(GStrv) rest = NULL;

    const GOptionEntry entries[] = {
        { "config", 'c', 0, G_OPTION_ARG_FILENAME, &config,
          "設定ファイル（TOML）。URL の指定はコマンドラインを優先する", "FILE" },
        { "windowed", 'w', 0, G_OPTION_ARG_NONE, &windowed,
          "全画面にせずウィンドウで表示する（開発用）", NULL },
        { "display", 'd', 0, G_OPTION_ARG_STRING, &display,
          "表示バックエンド: auto / wayland / drm / headless（既定: auto）", "KIND" },
        { "version", 'V', 0, G_OPTION_ARG_NONE, &version,
          "バージョンを表示して終了する", NULL },
        { G_OPTION_REMAINING, 0, 0, G_OPTION_ARG_STRING_ARRAY, &rest, NULL, NULL },
        { NULL }
    };

    *exit_now = FALSE;
    memset(out, 0, sizeof(*out));

    g_autoptr(GOptionContext) context = g_option_context_new("[URL]");
    g_option_context_set_summary(context, "URL を 1 つだけ全画面で表示し続ける WPE WebKit キオスク");
    g_option_context_add_main_entries(context, entries, NULL);

    /* parse_strv は配列を書き換えるので複製を渡す（argv[0] も含めて渡す）。 */
    g_auto(GStrv) args = g_new0(char *, argc + 1);
    for (int i = 0; i < argc; i++)
        args[i] = g_strdup(argv[i]);
    if (!g_option_context_parse_strv(context, &args, error))
        return FALSE;

    if (version) {
        g_print("miharashi %s\n", MIHARASHI_VERSION);
        *exit_now = TRUE;
        return TRUE;
    }

    guint n_rest = rest ? g_strv_length(rest) : 0;
    if (n_rest == 0 && !config) {
        g_set_error_literal(error, MH_OPTIONS_ERROR, MH_OPTIONS_ERROR_NO_URL,
                            "表示する URL か --config を指定してください（例: miharashi http://hmi.local:8080/）");
        return FALSE;
    }
    if (n_rest > 1) {
        g_set_error(error, MH_OPTIONS_ERROR, MH_OPTIONS_ERROR_TOO_MANY_ARGS,
                    "URL は 1 つだけ指定できます（%u 個指定されました）", n_rest);
        return FALSE;
    }

    MhDisplayKind kind = MH_DISPLAY_AUTO;
    if (display && !parse_display(display, &kind, error))
        return FALSE;

    if (n_rest == 1 && !mh_url_is_acceptable(rest[0], error))
        return FALSE;

    out->url = n_rest == 1 ? g_strdup(rest[0]) : NULL;
    out->config = g_steal_pointer(&config);
    out->windowed = windowed;
    out->display = kind;
    return TRUE;
}

void mh_options_clear(MhOptions *options)
{
    g_clear_pointer(&options->url, g_free);
    g_clear_pointer(&options->config, g_free);
}
