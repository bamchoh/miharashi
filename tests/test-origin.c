/* origin.c の単体テスト（WPE なしで動く） */
#include <glib.h>

#include "origin.h"

static void test_from_url(void)
{
    const struct { const char *url, *origin; } cases[] = {
        { "http://hmi.local:8080/a?b#c", "http://hmi.local:8080" },
        { "HTTP://HMI.Local:80/", "http://hmi.local" },
        { "https://hmi.local:443", "https://hmi.local" },
        { "https://hmi.local:80/", "https://hmi.local:80" },
        { "http://user@hmi.local/", "http://hmi.local" },
        { "http://[::1]:8080/", "http://[::1]:8080" },
        { "file:///opt/hmi/index.html", "file://" },
        { "ftp://hmi.local/", NULL },
        { "mailto:a@b", NULL },
        { "nonsense", NULL },
    };
    for (gsize i = 0; i < G_N_ELEMENTS(cases); i++) {
        g_autofree char *origin = mh_origin_from_url(cases[i].url);
        g_assert_cmpstr(origin, ==, cases[i].origin);
    }
}

static void test_parse(void)
{
    const char *const good[] = { "http://a", "http://a/", "https://a:8443", "file://", "*" };
    const char *const bad[] = { "a", "http://a/path", "http://a/?q", "http://u@a", "ftp://a", "http://", "http://*.a/x", "" };
    for (gsize i = 0; i < G_N_ELEMENTS(good); i++) {
        g_autofree char *origin = mh_origin_parse(good[i]);
        g_assert_nonnull(origin);
    }
    for (gsize i = 0; i < G_N_ELEMENTS(bad); i++) {
        g_autofree char *origin = mh_origin_parse(bad[i]);
        g_assert_null(origin);
    }
}

static void test_allowed(void)
{
    const char *start = "http://hmi.local:8080/top";
    const char *const list[] = { "https://cam.local", NULL };
    const char *const any[] = { "*", NULL };

    g_assert_true(mh_origin_is_allowed("http://hmi.local:8080/other", start, NULL));
    g_assert_false(mh_origin_is_allowed("http://hmi.local/", start, NULL));
    g_assert_false(mh_origin_is_allowed("https://hmi.local:8080/", start, NULL));
    g_assert_false(mh_origin_is_allowed("http://hmi.local:8080.evil.example/", start, NULL));
    g_assert_false(mh_origin_is_allowed("http://hmi.local:8080@evil.example/", start, NULL));
    g_assert_true(mh_origin_is_allowed("https://CAM.local/live", start, list));
    g_assert_false(mh_origin_is_allowed("http://cam.local/live", start, list));
    g_assert_true(mh_origin_is_allowed("about:blank", start, NULL));
    g_assert_true(mh_origin_is_allowed("blob:http://hmi.local:8080/1-2", start, NULL));
    g_assert_false(mh_origin_is_allowed("blob:http://evil.example/1-2", start, NULL));
    g_assert_false(mh_origin_is_allowed("mailto:a@b", start, any));
    g_assert_true(mh_origin_is_allowed("http://anything.example/", start, any));
    g_assert_false(mh_origin_is_allowed("file:///etc/passwd", start, any));
    g_assert_true(mh_origin_is_allowed("file:///opt/hmi/b.html", "file:///opt/hmi/a.html", NULL));
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/origin/from-url", test_from_url);
    g_test_add_func("/origin/parse", test_parse);
    g_test_add_func("/origin/allowed", test_allowed);
    return g_test_run();
}
