/* miharashi - シェル: WebView を 1 つ作り、指定 URL を表示し続ける */
#include "shell.h"

#include <wpe/webkit.h>

#include "keypad.h"
#include "platform.h"
#include "restrict.h"

struct _MhShell {
    WebKitWebView *web_view;
    GMainLoop *loop;
};

static void quit_loop(gpointer user_data)
{
    MhShell *shell = user_data;
    if (g_main_loop_is_running(shell->loop))
        g_main_loop_quit(shell->loop);
}

static void on_web_view_close(WebKitWebView *web_view, MhShell *shell)
{
    (void)web_view;
    /* ページが window.close() を呼んだ場合。キオスクなので終了して
     * systemd に再起動させる（M2 以降）。 */
    g_message("ページから close が要求されました");
    quit_loop(shell);
}

static gboolean on_load_failed(WebKitWebView *web_view, WebKitLoadEvent event,
                               const char *uri, GError *error, MhShell *shell)
{
    (void)web_view;
    (void)event;
    (void)shell;
    /* 許可していないサイトへの移動を止めたとき。表示中のページはそのまま残る。 */
    if (g_error_matches(error, WEBKIT_POLICY_ERROR, WEBKIT_POLICY_ERROR_FRAME_LOAD_INTERRUPTED_BY_POLICY_CHANGE))
        return TRUE;
    /* M1 では記録するだけ。エラー画面と再試行は M4 で入れる。 */
    g_warning("読み込みに失敗しました: %s (%s)", uri, error->message);
    return FALSE; /* WebKit 既定のエラーページを出す */
}

MhShell *mh_shell_new(const char *url, const MhOptions *options, const MhSettings *settings,
                      GMainLoop *loop, GError **error)
{
    mh_platform_select_display(options->display);

    MhShell *shell = g_new0(MhShell, 1);
    shell->loop = g_main_loop_ref(loop);
    /* "display" を渡さないので、WebKit は wpe_display_get_default() を使う。 */
    shell->web_view = WEBKIT_WEB_VIEW(g_object_new(WEBKIT_TYPE_WEB_VIEW, NULL));

    if (!mh_platform_setup_view(shell->web_view, !options->windowed,
                                G_CALLBACK(quit_loop), shell, error)) {
        mh_shell_free(shell);
        return NULL;
    }

    g_signal_connect(shell->web_view, "close", G_CALLBACK(on_web_view_close), shell);
    g_signal_connect(shell->web_view, "load-failed", G_CALLBACK(on_load_failed), shell);

    mh_restrict_install(shell->web_view, url, settings);
    mh_keypad_install(shell->web_view, settings->keypad);

    g_message("表示します: %s", url);
    webkit_web_view_load_uri(shell->web_view, url);
    return shell;
}

void mh_shell_free(MhShell *shell)
{
    if (!shell)
        return;
    g_clear_object(&shell->web_view);
    g_clear_pointer(&shell->loop, g_main_loop_unref);
    g_free(shell);
}
