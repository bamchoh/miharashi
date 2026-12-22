/* 結合テストの共通部分: ヘッドレスの WebKit を動かし、本物の入力イベントを送る */
#pragma once

#include <glib.h>
#include <string.h>
#include <wpe/webkit.h>
#include <wpe/wpe-platform.h>

#include "keypad.h"
#include "restrict.h"

typedef struct {
    GMainLoop *loop;
    WebKitWebView *web_view;
    WPEView *view;
    char *result;
    guint32 time;
    double scale; /* 表示倍率。ページの座標から画面の座標への換算に使う */
} Fixture;

static gboolean quit(gpointer loop)
{
    g_main_loop_quit(loop);
    return G_SOURCE_REMOVE;
}

static void wait_ms(Fixture *f, guint ms)
{
    g_timeout_add(ms, quit, f->loop);
    g_main_loop_run(f->loop);
}

static void on_js(GObject *object, GAsyncResult *result, gpointer data)
{
    Fixture *f = data;
    g_autoptr(GError) error = NULL;
    g_autoptr(JSCValue) value = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(object), result, &error);
    g_assert_no_error(error);
    f->result = jsc_value_to_string(value);
    g_main_loop_quit(f->loop);
}

static char *js(Fixture *f, const char *script)
{
    webkit_web_view_evaluate_javascript(f->web_view, script, -1, NULL, NULL, NULL, on_js, f);
    g_main_loop_run(f->loop);
    return g_steal_pointer(&f->result);
}

#define assert_js(f, script, expected) G_STMT_START { \
        g_autofree char *js_result = js(f, script); \
        g_assert_cmpstr(js_result, ==, expected); \
    } G_STMT_END

static void on_load(WebKitWebView *web_view, WebKitLoadEvent event, Fixture *f)
{
    (void)web_view;
    if (event == WEBKIT_LOAD_FINISHED)
        g_main_loop_quit(f->loop);
}

/* policy は Content-Security-Policy（なければ NULL） */
G_GNUC_UNUSED static void page_open(Fixture *f, const char *html, const MhSettings *settings, const char *policy)
{
    f->loop = g_main_loop_new(NULL, FALSE);
    f->scale = settings->zoom;
    g_autoptr(WebKitNetworkSession) session = webkit_network_session_new_ephemeral();
    g_autoptr(WebKitWebsitePolicies) policies = mh_restrict_policies_new();
    f->web_view = g_object_new(WEBKIT_TYPE_WEB_VIEW, "display", wpe_display_get_default(),
                               "network-session", session, "website-policies", policies,
                               "default-content-security-policy", policy, NULL);
    f->view = webkit_web_view_get_wpe_view(f->web_view);
    wpe_toplevel_resize(wpe_view_get_toplevel(f->view), 1280, 720);
    wpe_view_focus_in(f->view);
    mh_restrict_install(f->web_view, "http://localhost/", settings);
    mh_keypad_install(f->web_view, settings->keypad);
    gulong id = g_signal_connect(f->web_view, "load-changed", G_CALLBACK(on_load), f);
    webkit_web_view_load_html(f->web_view, html, "http://localhost/");
    g_main_loop_run(f->loop);
    g_signal_handler_disconnect(f->web_view, id);
    wait_ms(f, 200);
    f->time = 1000;
}

G_GNUC_UNUSED static void teardown(Fixture *f, gconstpointer mode)
{
    (void)mode;
    g_clear_object(&f->web_view);
    g_main_loop_unref(f->loop);
}

G_GNUC_UNUSED static void send(Fixture *f, WPEEvent *event)
{
    wpe_view_event(f->view, event);
    wpe_event_unref(event);
}

G_GNUC_UNUSED static void tap(Fixture *f, double x, double y)
{
    send(f, wpe_event_touch_new(WPE_EVENT_TOUCH_DOWN, f->view, WPE_INPUT_SOURCE_TOUCHSCREEN, f->time += 400, 0, 1, x, y));
    wait_ms(f, 40);
    send(f, wpe_event_touch_new(WPE_EVENT_TOUCH_UP, f->view, WPE_INPUT_SOURCE_TOUCHSCREEN, f->time += 40, 0, 1, x, y));
    wait_ms(f, 160);
}

G_GNUC_UNUSED static void click(Fixture *f, double x, double y)
{
    send(f, wpe_event_pointer_button_new(WPE_EVENT_POINTER_DOWN, f->view, WPE_INPUT_SOURCE_MOUSE, f->time += 400, 0, 1, x, y, 1));
    wait_ms(f, 40);
    send(f, wpe_event_pointer_button_new(WPE_EVENT_POINTER_UP, f->view, WPE_INPUT_SOURCE_MOUSE, f->time += 40, 0, 1, x, y, 0));
    wait_ms(f, 160);
}

/* id の欄の中央を触る */
G_GNUC_UNUSED static void at(Fixture *f, const char *id, void (*action)(Fixture *, double, double))
{
    g_autofree char *script = g_strdup_printf(
        "(()=>{const r=document.getElementById('%s').getBoundingClientRect();return (r.left+r.width/2)+' '+(r.top+r.height/2)})()", id);
    g_autofree char *where = js(f, script);
    char *end;
    double x = g_ascii_strtod(where, &end);
    action(f, x * f->scale, g_ascii_strtod(end, NULL) * f->scale);
}
