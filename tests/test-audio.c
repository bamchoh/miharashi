/* audio.c の単体テスト（WPE なしで動く） */
#include <glib.h>
#include <glib/gstdio.h>

#include "audio.h"

static void put(const char *root, const char *path, const char *text)
{
    g_autofree char *full = g_build_filename(root, path, NULL);
    g_autofree char *dir = g_path_get_dirname(full);
    g_assert_cmpint(g_mkdir_with_parents(dir, 0700), ==, 0);
    g_assert_true(g_file_set_contents(full, text, -1, NULL));
}

static void remove_tree(const char *path)
{
    g_autoptr(GDir) dir = g_dir_open(path, 0, NULL);
    const char *name;
    while (dir && (name = g_dir_read_name(dir))) {
        g_autofree char *child = g_build_filename(path, name, NULL);
        remove_tree(child);
    }
    g_remove(path);
}

static void check(const char *cards, const char *hdmi1, const char *hdmi2, const char *hdmi, const char *headphones)
{
    g_autofree char *root = g_dir_make_tmp("miharashi-XXXXXX", NULL);
    g_auto(GStrv) names = g_strsplit(cards, " ", 0);
    for (char **n = names; *n && **n; n++) {
        g_autofree char *path = g_build_filename("sound", *n, "id", NULL);
        put(root, path, "");
    }
    put(root, "drm/card1-HDMI-A-1/status", hdmi1);
    put(root, "drm/card1-HDMI-A-2/status", hdmi2);
    g_autofree char *sound = g_build_filename(root, "sound", NULL);
    g_autofree char *drm = g_build_filename(root, "drm", NULL);
    g_autofree char *a = mh_audio_find_card(MH_AUDIO_HDMI, sound, drm);
    g_autofree char *b = mh_audio_find_card(MH_AUDIO_HEADPHONES, sound, drm);
    g_assert_cmpstr(a, ==, hdmi);
    g_assert_cmpstr(b, ==, headphones);
    remove_tree(root);
}

static void test_find_card(void)
{
    const char *on = "connected\n", *off = "disconnected\n";
    check("Headphones vc4hdmi0 vc4hdmi1", on, off, "vc4hdmi0", "Headphones");
    check("Headphones vc4hdmi0 vc4hdmi1", off, on, "vc4hdmi1", "Headphones");
    check("Headphones vc4hdmi0 vc4hdmi1", on, on, "vc4hdmi0", "Headphones");
    check("Headphones vc4hdmi0 vc4hdmi1", off, off, "vc4hdmi0", "Headphones"); /* 後からつなぐ場合 */
    check("vc4hdmi1", on, off, "vc4hdmi1", NULL);
    check("PCH", on, off, NULL, NULL); /* PC */
    check("", off, off, NULL, NULL);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/audio/find-card", test_find_card);
    return g_test_run();
}
