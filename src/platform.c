/* miharashi - WPEPlatform API の薄いラッパー */
#include "platform.h"

#include <gio/gio.h>
#include <wpe/wpe-platform.h>

void mh_platform_select_display(MhDisplayKind kind)
{
    const char *extension = mh_display_kind_to_extension(kind);
    if (!extension)
        return;

    /* wpe_display_get_default() は WPE_PLATFORM で指定された拡張を最優先で使う。
     * コマンドラインの指定を環境変数より優先する。 */
    g_setenv("WPE_PLATFORM", extension, TRUE);
}

typedef struct {
    GCallback callback;
    gpointer user_data;
} ClosedHandler;

static void notify_closed(ClosedHandler *handler)
{
    ((void (*)(gpointer))handler->callback)(handler->user_data);
}

static void on_display_disconnected(WPEDisplay *display, GError *error, ClosedHandler *handler)
{
    (void)display;
    g_warning("ディスプレイが切断されました: %s", error ? error->message : "(理由不明)");
    notify_closed(handler);
}

static void on_view_closed(WPEView *view, ClosedHandler *handler)
{
    (void)view;
    g_message("ビューが閉じられました");
    notify_closed(handler);
}

gboolean mh_platform_setup_view(WebKitWebView *web_view,
                                gboolean fullscreen,
                                GCallback on_closed,
                                gpointer user_data,
                                GError **error)
{
    WPEView *view = webkit_web_view_get_wpe_view(web_view);
    if (!view) {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED,
                            "WPEView を取得できません。WPE WebKit が WPEPlatform 有効でビルドされているか確認してください");
        return FALSE;
    }

    ClosedHandler *handler = g_new0(ClosedHandler, 1);
    handler->callback = on_closed;
    handler->user_data = user_data;
    /* handler は WebView と同じ寿命にする。 */
    g_object_set_data_full(G_OBJECT(web_view), "mh-closed-handler", handler, g_free);

    g_signal_connect(wpe_view_get_display(view), "disconnected",
                     G_CALLBACK(on_display_disconnected), handler);
    g_signal_connect(view, "closed", G_CALLBACK(on_view_closed), handler);

    WPEToplevel *toplevel = wpe_view_get_toplevel(view);
    if (!toplevel) {
        /* トップレベルを持たないバックエンド（ヘッドレスなど）では何もしない。 */
        return TRUE;
    }

    wpe_toplevel_set_title(toplevel, "miharashi");
    if (fullscreen && !wpe_toplevel_fullscreen(toplevel))
        g_message("このバックエンドは全画面化に対応していません（DRM では常に全画面です）");

    return TRUE;
}

typedef struct {
    WPEView *view;
    void (*callback)(gpointer);
    gpointer user_data;
    guint signal;
    gulong hook;
} InputWatch;

static gboolean on_input_event(GSignalInvocationHint *hint, guint n_values, const GValue *values, gpointer data)
{
    (void)hint, (void)n_values;
    InputWatch *watch = data;
    if (g_value_get_object(&values[0]) == (gpointer)watch->view)
        watch->callback(watch->user_data);
    return TRUE;
}

static void input_watch_free(gpointer data)
{
    InputWatch *watch = data;
    g_signal_remove_emission_hook(watch->signal, watch->hook);
    g_free(watch);
}

void mh_platform_watch_input(WebKitWebView *web_view, void (*callback)(gpointer), gpointer user_data)
{
    InputWatch *watch = g_new0(InputWatch, 1);
    watch->view = webkit_web_view_get_wpe_view(web_view);
    watch->callback = callback;
    watch->user_data = user_data;
    /* WebKit が先に受け取って「処理済み」にすると普通のハンドラは呼ばれないので、
     * その前に動くフックを使う。 */
    watch->signal = g_signal_lookup("event", WPE_TYPE_VIEW);
    watch->hook = g_signal_add_emission_hook(watch->signal, 0, on_input_event, watch, NULL);
    g_object_set_data_full(G_OBJECT(web_view), "mh-input-watch", watch, input_watch_free);
}

static void on_buffer_rendered(WPEView *view, WPEBuffer *buffer, gpointer callback)
{
    (void)buffer;
    g_signal_handlers_disconnect_by_func(view, on_buffer_rendered, callback);
    ((void (*)(void))callback)();
}

void mh_platform_on_next_frame(WebKitWebView *web_view, void (*callback)(void))
{
    g_signal_connect(webkit_web_view_get_wpe_view(web_view), "buffer-rendered",
                     G_CALLBACK(on_buffer_rendered), callback);
}
