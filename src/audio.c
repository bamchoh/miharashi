/* miharashi - 音声の出力先 */
#include "audio.h"

static gboolean has_card(const char *sound_dir, const char *card)
{
    g_autofree char *path = g_build_filename(sound_dir, card, NULL);
    return g_file_test(path, G_FILE_TEST_IS_DIR);
}

/* カーネルのコネクタ名（例: card1-HDMI-A-1）の番号は 1 から、音声のカード名は 0 から始まる。 */
static gboolean is_connected(const char *drm_dir, int port)
{
    g_autoptr(GDir) dir = g_dir_open(drm_dir, 0, NULL);
    g_autofree char *suffix = g_strdup_printf("-HDMI-A-%d", port + 1);
    const char *name;
    while (dir && (name = g_dir_read_name(dir))) {
        if (!g_str_has_suffix(name, suffix))
            continue;
        g_autofree char *path = g_build_filename(drm_dir, name, "status", NULL);
        g_autofree char *status = NULL;
        if (g_file_get_contents(path, &status, NULL, NULL) && g_str_has_prefix(status, "connected"))
            return TRUE;
    }
    return FALSE;
}

char *mh_audio_find_card(MhAudioOutput output, const char *sound_dir, const char *drm_dir)
{
    if (output == MH_AUDIO_HEADPHONES)
        return has_card(sound_dir, "Headphones") ? g_strdup("Headphones") : NULL;
    char *fallback = NULL;
    for (int port = 0; port < 2; port++) {
        g_autofree char *card = g_strdup_printf("vc4hdmi%d", port);
        if (!has_card(sound_dir, card))
            continue;
        if (is_connected(drm_dir, port)) {
            g_free(fallback);
            return g_steal_pointer(&card);
        }
        if (!fallback)
            fallback = g_steal_pointer(&card);
    }
    return fallback;
}

void mh_audio_setup(MhAudioOutput output)
{
    g_autofree char *card = mh_audio_find_card(output, "/proc/asound", "/sys/class/drm");
    if (!card) {
        g_message("音声の出力先が見つからないため、システムの既定の出力を使います");
        return;
    }
    /* 管理者が環境変数で指定していれば、それを優先する。 */
    if (g_setenv("ALSA_CARD", card, FALSE))
        g_message("音声の出力先: %s", g_getenv("ALSA_CARD"));
}
