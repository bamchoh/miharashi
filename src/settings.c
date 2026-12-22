/* miharashi - 設定ファイル（TOML）の読み込み */
#include "settings.h"

#include <string.h>

#include "options.h"
#include "origin.h"
#include "tomlc17.h"

G_DEFINE_QUARK(mh-settings-error-quark, mh_settings_error)

static const struct {
    const char *name;
    MhKeypadMode mode;
} keypad_table[] = {
    { "auto", MH_KEYPAD_AUTO },
    { "always", MH_KEYPAD_ALWAYS },
    { "off", MH_KEYPAD_OFF },
};

void mh_settings_init(MhSettings *settings)
{
    memset(settings, 0, sizeof(*settings));
    settings->zoom = 1.0;
    settings->retry_interval_sec = 10;
    settings->response_timeout_sec = 30;
    settings->keypad = MH_KEYPAD_AUTO;
}

/* 文字列の値を取り出す。NUL を含む文字列は途中で切れて別の値になるので拒否する。 */
static const char *get_string(const char *path, const char *key, toml_datum_t value, GError **error)
{
    if (value.type != TOML_STRING || strlen(value.u.str.ptr) != (gsize)value.u.str.len) {
        g_set_error(error, MH_SETTINGS_ERROR, MH_SETTINGS_ERROR_VALUE,
                    "%s:%d: %s は文字列で指定してください", path, value.lineno, key);
        return NULL;
    }
    return value.u.str.ptr;
}

static gboolean get_boolean(const char *path, const char *key, toml_datum_t value,
                            gboolean *out, GError **error)
{
    if (value.type != TOML_BOOLEAN) {
        g_set_error(error, MH_SETTINGS_ERROR, MH_SETTINGS_ERROR_VALUE,
                    "%s:%d: %s は true か false で指定してください", path, value.lineno, key);
        return FALSE;
    }
    *out = value.u.boolean;
    return TRUE;
}

static gboolean get_seconds(const char *path, const char *key, toml_datum_t value,
                            guint min, gboolean zero_ok, guint *out, GError **error)
{
    const guint max = 86400;
    if (value.type != TOML_INT64
        || !((value.u.int64 >= min && value.u.int64 <= max) || (zero_ok && value.u.int64 == 0))) {
        g_set_error(error, MH_SETTINGS_ERROR, MH_SETTINGS_ERROR_VALUE,
                    "%s:%d: %s は %u から %u の整数（秒）%sで指定してください",
                    path, value.lineno, key, min, max, zero_ok ? "か、無効にする 0 " : "");
        return FALSE;
    }
    *out = (guint)value.u.int64;
    return TRUE;
}

static gboolean get_origins(const char *path, const char *key, toml_datum_t value,
                            GStrv *out, GError **error)
{
    if (value.type != TOML_ARRAY) {
        g_set_error(error, MH_SETTINGS_ERROR, MH_SETTINGS_ERROR_VALUE,
                    "%s:%d: %s は [\"http://hmi.local:8080\"] のような一覧で指定してください",
                    path, value.lineno, key);
        return FALSE;
    }
    g_autoptr(GPtrArray) list = g_ptr_array_new_with_free_func(g_free);
    for (int i = 0; i < value.u.arr.size; i++) {
        const char *text = get_string(path, key, value.u.arr.elem[i], error);
        if (!text)
            return FALSE;
        char *origin = mh_origin_parse(text);
        if (!origin) {
            g_set_error(error, MH_SETTINGS_ERROR, MH_SETTINGS_ERROR_VALUE,
                        "%s:%d: %s には http://ホスト名:ポート の形で、パスを付けずに書いてください（指定値: %s）",
                        path, value.u.arr.elem[i].lineno, key, text);
            return FALSE;
        }
        g_ptr_array_add(list, origin);
    }
    g_ptr_array_add(list, NULL);
    *out = (GStrv)g_ptr_array_steal(list, NULL);
    return TRUE;
}

GSocketAddress *mh_settings_parse_listen(const char *text)
{
    const char *colon = strrchr(text, ':');
    guint64 port = 0;
    if (!colon || !g_ascii_string_to_unsigned(colon + 1, 10, 1, 65535, &port, NULL))
        return NULL;
    g_autofree char *host = g_strndup(text, colon - text);
    gsize length = strlen(host);
    if (strchr(host, ':')) {
        if (host[0] != '[' || host[length - 1] != ']')
            return NULL;
        host[length - 1] = '\0';
        return g_inet_socket_address_new_from_string(host + 1, (guint)port);
    }
    return g_inet_socket_address_new_from_string(host, (guint)port);
}

/* [admin]。書いてあれば管理 API を使う。 */
static gboolean apply_admin(const char *path, toml_datum_t table, MhSettings *out, GError **error)
{
    if (table.type != TOML_TABLE) {
        g_set_error(error, MH_SETTINGS_ERROR, MH_SETTINGS_ERROR_VALUE,
                    "%s:%d: admin は [admin] の形で書いてください", path, table.lineno);
        return FALSE;
    }
    out->admin_listen = g_strdup("127.0.0.1:8800");
    out->admin_token_file = g_strdup("/etc/miharashi/admin.token");
    for (int i = 0; i < table.u.tab.size; i++) {
        const char *key = table.u.tab.key[i];
        toml_datum_t value = table.u.tab.value[i];
        gboolean listen = strcmp(key, "listen") == 0;
        if (!listen && strcmp(key, "token_file") != 0) {
            g_warning("%s: 知らない設定項目を無視します: admin.%s", path, key);
            continue;
        }
        const char *text = get_string(path, key, value, error);
        if (!text)
            return FALSE;
        if (listen) {
            g_autoptr(GSocketAddress) address = mh_settings_parse_listen(text);
            if (!address) {
                g_set_error(error, MH_SETTINGS_ERROR, MH_SETTINGS_ERROR_VALUE,
                            "%s:%d: listen は 0.0.0.0:8800 のように IP アドレスとポートで指定してください（指定値: %s）",
                            path, value.lineno, text);
                return FALSE;
            }
        } else if (!g_path_is_absolute(text)) {
            g_set_error(error, MH_SETTINGS_ERROR, MH_SETTINGS_ERROR_VALUE,
                        "%s:%d: token_file は / から始まるパスで指定してください", path, value.lineno);
            return FALSE;
        }
        char **field = listen ? &out->admin_listen : &out->admin_token_file;
        g_free(*field);
        *field = g_strdup(text);
    }
    return TRUE;
}

static gboolean apply(const char *path, const char *key, toml_datum_t value,
                      MhSettings *out, GError **error)
{
    if (strcmp(key, "url") == 0) {
        const char *url = get_string(path, key, value, error);
        if (!url)
            return FALSE;
        g_autoptr(GError) url_error = NULL;
        if (!mh_url_is_acceptable(url, &url_error)) {
            g_set_error(error, MH_SETTINGS_ERROR, MH_SETTINGS_ERROR_VALUE,
                        "%s:%d: url が正しくありません: %s", path, value.lineno, url_error->message);
            return FALSE;
        }
        out->url = g_strdup(url);
        return TRUE;
    }

    if (strcmp(key, "admin") == 0)
        return apply_admin(path, value, out, error);
    if (strcmp(key, "allowed_origins") == 0)
        return get_origins(path, key, value, &out->allowed_origins, error);
    if (strcmp(key, "hide_cursor") == 0)
        return get_boolean(path, key, value, &out->hide_cursor, error);
    if (strcmp(key, "text_selection") == 0)
        return get_boolean(path, key, value, &out->text_selection, error);

    if (strcmp(key, "retry_interval_sec") == 0)
        return get_seconds(path, key, value, 1, FALSE, &out->retry_interval_sec, error);
    if (strcmp(key, "idle_timeout_sec") == 0)
        return get_seconds(path, key, value, 5, TRUE, &out->idle_timeout_sec, error);
    if (strcmp(key, "response_timeout_sec") == 0)
        return get_seconds(path, key, value, 5, TRUE, &out->response_timeout_sec, error);

    if (strcmp(key, "zoom") == 0) {
        double zoom = value.type == TOML_FP64 ? value.u.fp64
                    : value.type == TOML_INT64 ? (double)value.u.int64 : 0;
        if (!(zoom >= 0.25 && zoom <= 5.0)) {
            g_set_error(error, MH_SETTINGS_ERROR, MH_SETTINGS_ERROR_VALUE,
                        "%s:%d: zoom は 0.25 から 5.0 の数値で指定してください", path, value.lineno);
            return FALSE;
        }
        out->zoom = zoom;
        return TRUE;
    }

    if (strcmp(key, "audio_output") == 0) {
        const char *name = get_string(path, key, value, error);
        if (!name)
            return FALSE;
        gboolean headphones = strcmp(name, "headphones") == 0;
        if (!headphones && strcmp(name, "hdmi") != 0) {
            g_set_error(error, MH_SETTINGS_ERROR, MH_SETTINGS_ERROR_VALUE,
                        "%s:%d: audio_output に指定できるのは hdmi / headphones です（指定値: %s）",
                        path, value.lineno, name);
            return FALSE;
        }
        out->audio_output = headphones ? MH_AUDIO_HEADPHONES : MH_AUDIO_HDMI;
        return TRUE;
    }
    if (strcmp(key, "keypad") == 0) {
        const char *name = get_string(path, key, value, error);
        if (!name)
            return FALSE;
        for (gsize i = 0; i < G_N_ELEMENTS(keypad_table); i++) {
            if (strcmp(name, keypad_table[i].name) == 0) {
                out->keypad = keypad_table[i].mode;
                return TRUE;
            }
        }
        g_set_error(error, MH_SETTINGS_ERROR, MH_SETTINGS_ERROR_VALUE,
                    "%s:%d: keypad に指定できるのは auto / always / off です（指定値: %s）",
                    path, value.lineno, name);
        return FALSE;
    }

    /* 書き間違いに気づけるように知らせるが、画面は出し続ける。 */
    g_warning("%s: 知らない設定項目を無視します: %s", path, key);
    return TRUE;
}

gboolean mh_settings_load(const char *path, MhSettings *settings, GError **error)
{
    mh_settings_init(settings);

    g_autofree char *text = NULL;
    gsize length = 0;
    g_autoptr(GError) read_error = NULL;
    if (!g_file_get_contents(path, &text, &length, &read_error)) {
        g_set_error(error, MH_SETTINGS_ERROR, MH_SETTINGS_ERROR_READ,
                    "設定ファイルを読めません: %s", read_error->message);
        return FALSE;
    }
    if (length > G_MAXINT || !g_utf8_validate_len(text, length, NULL)) {
        g_set_error(error, MH_SETTINGS_ERROR, MH_SETTINGS_ERROR_PARSE,
                    "設定ファイルが UTF-8 の文字列ではありません: %s", path);
        return FALSE;
    }

    toml_result_t result = toml_parse(text, (int)length);
    if (!result.ok) {
        g_set_error(error, MH_SETTINGS_ERROR, MH_SETTINGS_ERROR_PARSE,
                    "設定ファイルの書式が正しくありません: %s: %s", path, result.errmsg);
        toml_free(result);
        return FALSE;
    }

    gboolean ok = TRUE;
    for (int i = 0; ok && i < result.toptab.u.tab.size; i++)
        ok = apply(path, result.toptab.u.tab.key[i], result.toptab.u.tab.value[i], settings, error);
    toml_free(result);

    if (!ok) {
        mh_settings_clear(settings);
        mh_settings_init(settings);
    }
    return ok;
}

void mh_settings_clear(MhSettings *settings)
{
    g_clear_pointer(&settings->url, g_free);
    g_clear_pointer(&settings->allowed_origins, g_strfreev);
    g_clear_pointer(&settings->admin_listen, g_free);
    g_clear_pointer(&settings->admin_token_file, g_free);
}
