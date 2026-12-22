/* miharashi - シェル: WebView を 1 つ作り、指定 URL を表示し続ける */
#include "shell.h"

#include <wpe/webkit.h>

#include "admin.h"
#include "keypad.h"
#include "platform.h"
#include "recover.h"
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
     * systemd に再起動させる。 */
    g_message("ページから close が要求されました");
    quit_loop(shell);
}

MhShell *mh_shell_new(const char *url, const MhOptions *options, const MhSettings *settings,
                      GMainLoop *loop, GError **error)
{
    mh_platform_select_display(options->display);

    MhShell *shell = g_new0(MhShell, 1);
    shell->loop = g_main_loop_ref(loop);
    /* "display" を渡さないので、WebKit は wpe_display_get_default() を使う。 */
    g_autoptr(WebKitWebsitePolicies) policies = mh_restrict_policies_new();
    shell->web_view = WEBKIT_WEB_VIEW(g_object_new(WEBKIT_TYPE_WEB_VIEW, "website-policies", policies, NULL));

    if (!mh_platform_setup_view(shell->web_view, !options->windowed,
                                G_CALLBACK(quit_loop), shell, error)) {
        mh_shell_free(shell);
        return NULL;
    }

    g_signal_connect(shell->web_view, "close", G_CALLBACK(on_web_view_close), shell);

    mh_restrict_install(shell->web_view, url, settings);
    mh_keypad_install(shell->web_view, settings->keypad);

    g_message("表示します: %s", url);
    mh_recover_start(shell->web_view, url, settings);
    mh_admin_start(shell->web_view, settings);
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
