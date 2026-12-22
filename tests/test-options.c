/* options.c の単体テスト（WPE なしで動く） */
#include <glib.h>

#include "options.h"

static gboolean parse(const char *const *args, MhOptions *out, gboolean *exit_now, GError **error)
{
    int argc = (int)g_strv_length((char **)args);
    return mh_options_parse(argc, (char **)args, out, exit_now, error);
}

static void test_url_only(void)
{
    const char *args[] = { "miharashi", "http://hmi.local:8080/", NULL };
    MhOptions o;
    gboolean exit_now;
    g_autoptr(GError) error = NULL;

    g_assert_true(parse(args, &o, &exit_now, &error));
    g_assert_no_error(error);
    g_assert_false(exit_now);
    g_assert_cmpstr(o.url, ==, "http://hmi.local:8080/");
    g_assert_false(o.windowed);
    g_assert_cmpint(o.display, ==, MH_DISPLAY_AUTO);
    mh_options_clear(&o);
    g_assert_null(o.url);
}

static void test_all_options(void)
{
    const char *args[] = { "miharashi", "--windowed", "--display=drm", "https://example.com/hmi", NULL };
    MhOptions o;
    gboolean exit_now;
    g_autoptr(GError) error = NULL;

    g_assert_true(parse(args, &o, &exit_now, &error));
    g_assert_cmpstr(o.url, ==, "https://example.com/hmi");
    g_assert_true(o.windowed);
    g_assert_cmpint(o.display, ==, MH_DISPLAY_DRM);
    mh_options_clear(&o);
}

static void test_short_options(void)
{
    const char *args[] = { "miharashi", "-w", "-d", "Wayland", "file:///opt/hmi/index.html", NULL };
    MhOptions o;
    gboolean exit_now;
    g_autoptr(GError) error = NULL;

    g_assert_true(parse(args, &o, &exit_now, &error));
    g_assert_true(o.windowed);
    g_assert_cmpint(o.display, ==, MH_DISPLAY_WAYLAND);
    g_assert_cmpstr(o.url, ==, "file:///opt/hmi/index.html");
    mh_options_clear(&o);
}

static void test_config(void)
{
    const char *args[] = { "miharashi", "--config=/etc/miharashi/config.toml", NULL };
    const char *both[] = { "miharashi", "-c", "a.toml", "http://a/", NULL };
    MhOptions o;
    gboolean exit_now;
    g_autoptr(GError) error = NULL;

    g_assert_true(parse(args, &o, &exit_now, &error));
    g_assert_no_error(error);
    g_assert_null(o.url);
    g_assert_cmpstr(o.config, ==, "/etc/miharashi/config.toml");
    mh_options_clear(&o);
    g_assert_null(o.config);

    g_assert_true(parse(both, &o, &exit_now, &error));
    g_assert_cmpstr(o.url, ==, "http://a/");
    g_assert_cmpstr(o.config, ==, "a.toml");
    mh_options_clear(&o);
}

static void expect_error(const char *const *args, int code)
{
    MhOptions o;
    gboolean exit_now;
    g_autoptr(GError) error = NULL;

    g_assert_false(parse(args, &o, &exit_now, &error));
    g_assert_error(error, MH_OPTIONS_ERROR, code);
    g_assert_null(o.url);
}

static void test_no_url(void)
{
    const char *args[] = { "miharashi", "--windowed", NULL };
    expect_error(args, MH_OPTIONS_ERROR_NO_URL);
}

static void test_too_many_urls(void)
{
    const char *args[] = { "miharashi", "http://a/", "http://b/", NULL };
    expect_error(args, MH_OPTIONS_ERROR_TOO_MANY_ARGS);
}

static void test_bad_display(void)
{
    const char *args[] = { "miharashi", "--display=x11", "http://a/", NULL };
    expect_error(args, MH_OPTIONS_ERROR_BAD_DISPLAY);
}

static void test_bad_urls(void)
{
    const char *const bad[] = {
        "hmi.local:8080",          /* スキームなし（hmi.local がスキーム扱いになる） */
        "javascript:alert(1)",
        "ftp://example.com/",
        "http:///no-host",
        "not a url",
    };
    for (gsize i = 0; i < G_N_ELEMENTS(bad); i++) {
        g_autoptr(GError) error = NULL;
        g_assert_false(mh_url_is_acceptable(bad[i], &error));
        g_assert_error(error, MH_OPTIONS_ERROR, MH_OPTIONS_ERROR_BAD_URL);
    }
}

static void test_good_urls(void)
{
    const char *const good[] = {
        "http://192.168.0.10:8080/",
        "HTTPS://hmi.local/",
        "file:///opt/hmi/index.html",
    };
    for (gsize i = 0; i < G_N_ELEMENTS(good); i++) {
        g_autoptr(GError) error = NULL;
        g_assert_true(mh_url_is_acceptable(good[i], &error));
        g_assert_no_error(error);
    }
}

static void test_display_extension(void)
{
    g_assert_null(mh_display_kind_to_extension(MH_DISPLAY_AUTO));
    g_assert_cmpstr(mh_display_kind_to_extension(MH_DISPLAY_WAYLAND), ==, "wayland");
    g_assert_cmpstr(mh_display_kind_to_extension(MH_DISPLAY_DRM), ==, "drm");
    g_assert_cmpstr(mh_display_kind_to_extension(MH_DISPLAY_HEADLESS), ==, "headless");
}

static void test_version(void)
{
    if (g_test_subprocess()) {
        const char *args[] = { "miharashi", "--version", NULL };
        MhOptions o;
        gboolean exit_now = FALSE;
        g_assert_true(parse(args, &o, &exit_now, NULL));
        g_assert_true(exit_now);
        g_assert_null(o.url);
        return;
    }
    g_test_trap_subprocess(NULL, 0, G_TEST_SUBPROCESS_DEFAULT);
    g_test_trap_assert_passed();
    g_test_trap_assert_stdout("miharashi *\n");
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/options/url-only", test_url_only);
    g_test_add_func("/options/all-options", test_all_options);
    g_test_add_func("/options/short-options", test_short_options);
    g_test_add_func("/options/config", test_config);
    g_test_add_func("/options/no-url", test_no_url);
    g_test_add_func("/options/too-many-urls", test_too_many_urls);
    g_test_add_func("/options/bad-display", test_bad_display);
    g_test_add_func("/options/bad-urls", test_bad_urls);
    g_test_add_func("/options/good-urls", test_good_urls);
    g_test_add_func("/options/display-extension", test_display_extension);
    g_test_add_func("/options/version", test_version);
    return g_test_run();
}
