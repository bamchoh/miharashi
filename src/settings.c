/* miharashi - 設定ファイル（TOML）の読み込み */
#include "settings.h"

#include <string.h>

#include "options.h"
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
}
