/* miharashi - WPE WebKit 専用キオスクブラウザ（M1: 最小ランチャー） */
#include <glib-unix.h>
#include <glib.h>
#include <locale.h>
#include <signal.h>

#include "options.h"
#include "shell.h"

static gboolean on_quit_signal(gpointer user_data)
{
    GMainLoop *loop = user_data;
    g_message("終了シグナルを受け取りました");
    g_main_loop_quit(loop);
    return G_SOURCE_REMOVE;
}

int main(int argc, char **argv)
{
    setlocale(LC_ALL, "");

    MhOptions options;
    gboolean exit_now = FALSE;
    g_autoptr(GError) error = NULL;
    if (!mh_options_parse(argc, argv, &options, &exit_now, &error)) {
        g_printerr("miharashi: %s\n", error->message);
        g_printerr("使い方は miharashi --help を参照してください\n");
        return 2;
    }
    if (exit_now)
        return 0;

    g_autoptr(GMainLoop) loop = g_main_loop_new(NULL, FALSE);
    g_unix_signal_add(SIGINT, on_quit_signal, loop);
    g_unix_signal_add(SIGTERM, on_quit_signal, loop);

    g_autoptr(MhShell) shell = mh_shell_new(&options, loop, &error);
    if (!shell) {
        g_printerr("miharashi: %s\n", error->message);
        mh_options_clear(&options);
        return 1;
    }

    g_main_loop_run(loop);

    mh_options_clear(&options);
    return 0;
}
