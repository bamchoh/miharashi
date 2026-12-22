/* token.c の単体テスト（WPE なしで動く） */
#include <glib.h>
#include <glib/gstdio.h>

#include "token.h"

#define GOOD "0123456789abcdef0123456789abcdef"

static char *try_read(const char *text, int mode)
{
    g_autofree char *path = NULL;
    g_autoptr(GError) error = NULL;
    int fd = g_file_open_tmp("miharashi-XXXXXX", &path, NULL);
    g_assert_true(g_close(fd, NULL));
    g_assert_true(g_file_set_contents(path, text, -1, NULL));
    g_assert_cmpint(g_chmod(path, mode), ==, 0);
    char *token = mh_token_read(path, &error);
    g_assert_true((token == NULL) == (error != NULL));
    g_unlink(path);
    return token;
}

static void test_read(void)
{
    const struct { const char *text; int mode; const char *token; } cases[] = {
        { GOOD "\n", 0600, GOOD },
        { GOOD, 0640, GOOD },
        { GOOD, 0644, NULL },
        { GOOD, 0660, NULL },
        { GOOD, 0602, NULL },
        { "short\n", 0600, NULL },
        { "", 0600, NULL },
        { "0123456789abcdef 0123456789abcdef", 0600, NULL },
    };
    for (gsize i = 0; i < G_N_ELEMENTS(cases); i++) {
        g_autofree char *token = try_read(cases[i].text, cases[i].mode);
        g_assert_cmpstr(token, ==, cases[i].token);
    }
    g_autoptr(GError) error = NULL;
    g_assert_null(mh_token_read("/nonexistent/token", &error));
    g_assert_nonnull(error);
    g_assert_null(mh_token_read("/dev/zero", NULL));
}

static void test_matches(void)
{
    g_assert_true(mh_token_matches("Bearer " GOOD, GOOD));
    g_assert_true(mh_token_matches("bearer " GOOD, GOOD));
    g_assert_false(mh_token_matches("Bearer " GOOD "x", GOOD));
    g_assert_false(mh_token_matches("Bearer 0123456789abcdef", GOOD));
    g_assert_false(mh_token_matches("Bearer ", GOOD));
    g_assert_false(mh_token_matches("Bearer", GOOD));
    g_assert_false(mh_token_matches("Basic " GOOD, GOOD));
    g_assert_false(mh_token_matches(GOOD, GOOD));
    g_assert_false(mh_token_matches("", GOOD));
    g_assert_false(mh_token_matches(NULL, GOOD));
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/token/read", test_read);
    g_test_add_func("/token/matches", test_matches);
    return g_test_run();
}
