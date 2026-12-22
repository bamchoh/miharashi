/* settings.c の単体テスト（WPE なしで動く） */
#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>

#include "settings.h"

static gboolean load(const char *text, MhSettings *out, GError **error)
{
    g_autofree char *path = NULL;
    int fd = g_file_open_tmp("miharashi-XXXXXX.toml", &path, NULL);
    g_assert_cmpint(fd, >=, 0);
    g_assert_true(g_close(fd, NULL));
    g_assert_true(g_file_set_contents(path, text, -1, NULL));
    gboolean ok = mh_settings_load(path, out, error);
    g_unlink(path);
    return ok;
}

static void test_defaults(void)
{
    MhSettings s;
    g_autoptr(GError) error = NULL;
    g_assert_true(load("# 空の設定\n", &s, &error));
    g_assert_no_error(error);
    g_assert_null(s.url);
    g_assert_cmpint(s.keypad, ==, MH_KEYPAD_AUTO);
    g_assert_null(s.allowed_origins);
    g_assert_null(s.admin_listen); /* 書かなければ管理 API は使わない */
    g_assert_cmpfloat(s.zoom, ==, 1.0);
    g_assert_false(s.hide_cursor);
    g_assert_cmpuint(s.retry_interval_sec, ==, 10);
    g_assert_cmpuint(s.idle_timeout_sec, ==, 0);
    g_assert_cmpuint(s.response_timeout_sec, ==, 30);
    g_assert_false(s.text_selection);
    mh_settings_clear(&s);
}

static void test_values(void)
{
    const struct {
        const char *text;
        MhKeypadMode keypad;
    } cases[] = {
        { "url = \"http://hmi.local:8080/\"\nkeypad = \"auto\"\n", MH_KEYPAD_AUTO },
        { "url = \"http://hmi.local:8080/\" # 注釈\nkeypad = \"always\"\n", MH_KEYPAD_ALWAYS },
        { "keypad = 'off'\nurl = 'http://hmi.local:8080/'\n", MH_KEYPAD_OFF },
    };
    for (gsize i = 0; i < G_N_ELEMENTS(cases); i++) {
        MhSettings s;
        g_autoptr(GError) error = NULL;
        g_assert_true(load(cases[i].text, &s, &error));
        g_assert_no_error(error);
        g_assert_cmpstr(s.url, ==, "http://hmi.local:8080/");
        g_assert_cmpint(s.keypad, ==, cases[i].keypad);
        mh_settings_clear(&s);
        g_assert_null(s.url);
    }
}

static void test_restrictions(void)
{
    MhSettings s;
    g_autoptr(GError) error = NULL;
    g_assert_true(load("allowed_origins = [\n  \"http://HMI.local:80/\",\n  \"https://cam.local:8443\",\n]\n"
                       "zoom = 2\nhide_cursor = true\ntext_selection = true\n", &s, &error));
    g_assert_no_error(error);
    g_assert_cmpuint(g_strv_length(s.allowed_origins), ==, 2);
    g_assert_cmpstr(s.allowed_origins[0], ==, "http://hmi.local");
    g_assert_cmpstr(s.allowed_origins[1], ==, "https://cam.local:8443");
    g_assert_cmpfloat(s.zoom, ==, 2.0);
    g_assert_true(s.hide_cursor);
    g_assert_true(s.text_selection);
    mh_settings_clear(&s);
    g_assert_null(s.allowed_origins);
}

static void test_timers(void)
{
    MhSettings s;
    g_autoptr(GError) error = NULL;
    g_assert_true(load("retry_interval_sec = 3\nidle_timeout_sec = 300\nresponse_timeout_sec = 0\n", &s, &error));
    g_assert_no_error(error);
    g_assert_cmpuint(s.retry_interval_sec, ==, 3);
    g_assert_cmpuint(s.idle_timeout_sec, ==, 300);
    g_assert_cmpuint(s.response_timeout_sec, ==, 0);
    mh_settings_clear(&s);
}

static void test_audio_output(void)
{
    MhSettings s;
    g_autoptr(GError) error = NULL;
    g_assert_true(load("zoom = 1.0\n", &s, &error));
    g_assert_cmpint(s.audio_output, ==, MH_AUDIO_HDMI);
    mh_settings_clear(&s);
    g_assert_true(load("audio_output = \"headphones\"\n", &s, &error));
    g_assert_cmpint(s.audio_output, ==, MH_AUDIO_HEADPHONES);
    mh_settings_clear(&s);
    g_assert_true(load("audio_output = \"hdmi\"\n", &s, &error));
    g_assert_cmpint(s.audio_output, ==, MH_AUDIO_HDMI);
    mh_settings_clear(&s);
}

static void test_admin(void)
{
    MhSettings s;
    g_autoptr(GError) error = NULL;
    g_assert_true(load("[admin]\n", &s, &error));
    g_assert_no_error(error);
    g_assert_cmpstr(s.admin_listen, ==, "127.0.0.1:8800");
    g_assert_cmpstr(s.admin_token_file, ==, "/etc/miharashi/admin.token");
    mh_settings_clear(&s);
    g_assert_null(s.admin_listen);
    g_assert_true(load("[admin]\nlisten = \"[::]:9000\"\ntoken_file = \"/run/t\"\n", &s, &error));
    g_assert_cmpstr(s.admin_listen, ==, "[::]:9000");
    g_assert_cmpstr(s.admin_token_file, ==, "/run/t");
    mh_settings_clear(&s);
}

static void expect_error(const char *text, int code, const char *mention)
{
    MhSettings s;
    g_autoptr(GError) error = NULL;
    g_assert_false(load(text, &s, &error));
    g_assert_error(error, MH_SETTINGS_ERROR, code);
    if (mention)
        g_assert_nonnull(strstr(error->message, mention));
    g_assert_null(s.url);
    g_assert_cmpint(s.keypad, ==, MH_KEYPAD_AUTO);
}

static void test_bad_values(void)
{
    expect_error("url = \"http://a/\"\nkeypad = \"on\"\n", MH_SETTINGS_ERROR_VALUE, ":2:");
    expect_error("audio_output = \"usb\"\n", MH_SETTINGS_ERROR_VALUE, "audio_output");
    expect_error("audio_output = 1\n", MH_SETTINGS_ERROR_VALUE, "audio_output");
    expect_error("keypad = true\n", MH_SETTINGS_ERROR_VALUE, "keypad");
    expect_error("allowed_origins = \"http://a\"\n", MH_SETTINGS_ERROR_VALUE, "allowed_origins");
    expect_error("allowed_origins = [\"http://a\",\n\"http://b/path\"]\n", MH_SETTINGS_ERROR_VALUE, ":2:");
    expect_error("allowed_origins = [1]\n", MH_SETTINGS_ERROR_VALUE, "allowed_origins");
    expect_error("retry_interval_sec = 0\n", MH_SETTINGS_ERROR_VALUE, "retry_interval_sec");
    expect_error("idle_timeout_sec = -1\n", MH_SETTINGS_ERROR_VALUE, "idle_timeout_sec");
    expect_error("idle_timeout_sec = 1.5\n", MH_SETTINGS_ERROR_VALUE, "idle_timeout_sec");
    expect_error("response_timeout_sec = 99999999999\n", MH_SETTINGS_ERROR_VALUE, "response_timeout_sec");
    expect_error("admin = true\n", MH_SETTINGS_ERROR_VALUE, "admin");
    const char *const listens[] = { "8800", "0.0.0.0", "0.0.0.0:0", "0.0.0.0:70000", "localhost:8800", ":8800", "::1:8800", "[::1:8800", "" };
    for (gsize i = 0; i < G_N_ELEMENTS(listens); i++) {
        g_autofree char *text = g_strdup_printf("[admin]\nlisten = \"%s\"\n", listens[i]);
        expect_error(text, MH_SETTINGS_ERROR_VALUE, ":2:");
    }
    expect_error("[admin]\ntoken_file = \"t\"\n", MH_SETTINGS_ERROR_VALUE, "token_file");
    expect_error("zoom = 0\n", MH_SETTINGS_ERROR_VALUE, "zoom");
    expect_error("zoom = nan\n", MH_SETTINGS_ERROR_VALUE, "zoom");
    expect_error("zoom = \"1\"\n", MH_SETTINGS_ERROR_VALUE, "zoom");
    expect_error("hide_cursor = 1\n", MH_SETTINGS_ERROR_VALUE, "hide_cursor");
    expect_error("url = 8080\n", MH_SETTINGS_ERROR_VALUE, "url");
    expect_error("url = \"javascript:alert(1)\"\n", MH_SETTINGS_ERROR_VALUE, "url");
    expect_error("url = \"http://a/\\u0000b\"\n", MH_SETTINGS_ERROR_VALUE, "url");
}

static void test_bad_toml(void)
{
    expect_error("url = \n", MH_SETTINGS_ERROR_PARSE, NULL);
    expect_error("keypad = \"auto\"\nkeypad = \"off\"\n", MH_SETTINGS_ERROR_PARSE, NULL);
    expect_error("# \xff\xfe\n", MH_SETTINGS_ERROR_PARSE, "UTF-8");
}

static void test_missing_file(void)
{
    MhSettings s;
    g_autoptr(GError) error = NULL;
    g_assert_false(mh_settings_load("/nonexistent/miharashi.toml", &s, &error));
    g_assert_error(error, MH_SETTINGS_ERROR, MH_SETTINGS_ERROR_READ);
    g_assert_nonnull(strstr(error->message, "/nonexistent/miharashi.toml"));
}

static void test_unknown_key(void)
{
    MhSettings s;
    g_autoptr(GError) error = NULL;
    g_test_expect_message(G_LOG_DOMAIN, G_LOG_LEVEL_WARNING, "*keypda*");
    g_assert_true(load("keypda = \"off\"\nurl = \"http://a/\"\n", &s, &error));
    g_test_assert_expected_messages();
    g_assert_no_error(error);
    g_assert_cmpstr(s.url, ==, "http://a/");
    mh_settings_clear(&s);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/settings/defaults", test_defaults);
    g_test_add_func("/settings/values", test_values);
    g_test_add_func("/settings/restrictions", test_restrictions);
    g_test_add_func("/settings/timers", test_timers);
    g_test_add_func("/settings/audio-output", test_audio_output);
    g_test_add_func("/settings/admin", test_admin);
    g_test_add_func("/settings/bad-values", test_bad_values);
    g_test_add_func("/settings/bad-toml", test_bad_toml);
    g_test_add_func("/settings/missing-file", test_missing_file);
    g_test_add_func("/settings/unknown-key", test_unknown_key);
    return g_test_run();
}
