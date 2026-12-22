/* 内蔵キーパッドの結合テスト
 *
 * ヘッドレスの WebKit に本物のタッチ・マウスイベントを送り、ページから見える結果を確かめる。
 * キーパッドは閉じた Shadow DOM にあるので、キーの位置は popover の位置と配置から求める。
 */
#include <glib.h>
#include <wpe/webkit.h>
#include <wpe/wpe-platform.h>

#include "keypad.h"

#define SYNC "<script>window.log=[];" \
    "for(const t of ['input','change','submit','keydown'])addEventListener(t,e=>{" \
    "log.push(t+(e.target.id?':'+e.target.id:''));if(t=='submit')e.preventDefault();});" \
    "const P=()=>document.querySelector('[popover=manual]');</script>"

#define PAGE "<!doctype html><meta charset=utf-8>" \
    /* HMI の強い CSS に影響されないこと */ \
    "<style>div{display:none!important}*{font-size:5px}</style>" \
    "<style>.spot{position:absolute;width:120px;height:30px}</style>" SYNC \
    "<form><input class=spot style='left:40px;top:20px' id=num inputmode=decimal value=60>" \
    "<button style='display:none'></button></form>" \
    "<input class=spot style='left:400px;top:20px' id=int inputmode=numeric value=5>" \
    "<input class=spot style='left:700px;top:20px' id=typed type=number min=0 max=100 step=0.1 value=12>" \
    "<input class=spot style='left:1000px;top:20px' id=text value=abc>" \
    "<input class=spot style='left:40px;top:670px' id=low inputmode=decimal maxlength=3>" \
    "<input class=spot style='left:400px;top:670px' id=ro inputmode=decimal readonly value=1>" \
    "<input class=spot style='left:1150px;top:300px' id=side type=number value=7>" \
    "<dialog id=dlg><input id=inner type=number value=3></dialog>"

typedef struct {
    GMainLoop *loop;
    WebKitWebView *web_view;
    WPEView *view;
    char *result;
    guint32 time;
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

#define STRICT_CSP 0x100 /* HMI が style-src 'none' を指定している場合 */

static void setup(Fixture *f, gconstpointer data)
{
    int flags = GPOINTER_TO_INT(data);
    f->loop = g_main_loop_new(NULL, FALSE);
    g_autoptr(WebKitNetworkSession) session = webkit_network_session_new_ephemeral();
    f->web_view = g_object_new(WEBKIT_TYPE_WEB_VIEW, "display", wpe_display_get_default(),
                               "network-session", session,
                               "default-content-security-policy",
                               flags & STRICT_CSP ? "style-src 'none'" : NULL, NULL);
    f->view = webkit_web_view_get_wpe_view(f->web_view);
    wpe_toplevel_resize(wpe_view_get_toplevel(f->view), 1280, 720);
    wpe_view_focus_in(f->view);
    mh_keypad_install(f->web_view, flags & 0xff);
    gulong id = g_signal_connect(f->web_view, "load-changed", G_CALLBACK(on_load), f);
    webkit_web_view_load_html(f->web_view, PAGE, "http://localhost/");
    g_main_loop_run(f->loop);
    g_signal_handler_disconnect(f->web_view, id);
    wait_ms(f, 200);
    f->time = 1000;
}

static void teardown(Fixture *f, gconstpointer mode)
{
    (void)mode;
    g_clear_object(&f->web_view);
    g_main_loop_unref(f->loop);
}

static void send(Fixture *f, WPEEvent *event)
{
    wpe_view_event(f->view, event);
    wpe_event_unref(event);
}

static void tap(Fixture *f, double x, double y)
{
    send(f, wpe_event_touch_new(WPE_EVENT_TOUCH_DOWN, f->view, WPE_INPUT_SOURCE_TOUCHSCREEN, f->time += 400, 0, 1, x, y));
    wait_ms(f, 40);
    send(f, wpe_event_touch_new(WPE_EVENT_TOUCH_UP, f->view, WPE_INPUT_SOURCE_TOUCHSCREEN, f->time += 40, 0, 1, x, y));
    wait_ms(f, 160);
}

static void click(Fixture *f, double x, double y)
{
    send(f, wpe_event_pointer_button_new(WPE_EVENT_POINTER_DOWN, f->view, WPE_INPUT_SOURCE_MOUSE, f->time += 400, 0, 1, x, y, 1));
    wait_ms(f, 40);
    send(f, wpe_event_pointer_button_new(WPE_EVENT_POINTER_UP, f->view, WPE_INPUT_SOURCE_MOUSE, f->time += 40, 0, 1, x, y, 0));
    wait_ms(f, 160);
}

/* id の欄の中央を触る */
static void at(Fixture *f, const char *id, void (*action)(Fixture *, double, double))
{
    g_autofree char *script = g_strdup_printf(
        "(()=>{const r=document.getElementById('%s').getBoundingClientRect();return (r.left+r.width/2)+' '+(r.top+r.height/2)})()", id);
    g_autofree char *where = js(f, script);
    char *end;
    double x = g_ascii_strtod(where, &end);
    action(f, x, g_ascii_strtod(end, NULL));
}

/* keys の 1 文字ずつがキー。< は後退、C はクリア、- は符号、X は閉じる、E は確定 */
static void press(Fixture *f, const char *keys, void (*action)(Fixture *, double, double))
{
    static const char layout[] = "789<456C123-0.XE";
    for (; *keys; keys++) {
        const char *found = strchr(layout, *keys);
        g_assert_nonnull(found);
        int i = (int)(found - layout);
        g_autofree char *where = js(f, "(()=>{const r=P().getBoundingClientRect();return r.left+' '+r.top})()");
        char *end;
        double x = g_ascii_strtod(where, &end), y = g_ascii_strtod(end, NULL);
        action(f, x + 13 + (i % 4) * 84 + 38, y + 13 + (i / 4) * 72 + 32);
    }
}

#define SHOWN "String(!!P()&&P().matches(':popover-open')&&P().getBoundingClientRect().width>300)"
#define VALUE(id) "document.getElementById('" id "').value"

static void test_touch_replaces_and_submits(Fixture *f, gconstpointer d)
{
    assert_js(f, SHOWN, "false");
    at(f, "num", tap);
    assert_js(f, SHOWN, "true");
    press(f, "72.5", tap); /* 触れた直後の入力は元の値を置き換える */
    assert_js(f, VALUE("num"), "72.5");
    assert_js(f, "document.activeElement.id", "num");
    press(f, ".", tap); /* 小数点は 1 つだけ */
    press(f, "<", tap);
    assert_js(f, VALUE("num"), "72.");
    press(f, "-", tap);
    assert_js(f, VALUE("num"), "-72.");
    press(f, "-", tap);
    assert_js(f, VALUE("num"), "72.");
    press(f, "C", tap);
    assert_js(f, VALUE("num"), "");
    assert_js(f, "log=[],''", "");
    press(f, "80E", tap);
    assert_js(f, "log.join()", "input:num,input:num,keydown:num,change:num,submit");
    assert_js(f, VALUE("num"), "80");
    assert_js(f, SHOWN, "false");
}

static void test_auto_ignores_mouse(Fixture *f, gconstpointer d)
{
    at(f, "num", click);
    assert_js(f, "document.activeElement.id", "num");
    assert_js(f, SHOWN, "false");
}

static void test_always_with_mouse(Fixture *f, gconstpointer d)
{
    at(f, "num", click);
    assert_js(f, SHOWN, "true");
    press(f, "19", click);
    assert_js(f, VALUE("num"), "19");
    press(f, "X", click);
    assert_js(f, SHOWN, "false");
    assert_js(f, "log.join()", "input:num,input:num,change:num");
    at(f, "num", click); /* 閉じた後に触れ直すと、もう一度出る */
    assert_js(f, SHOWN, "true");
}

static void test_off(Fixture *f, gconstpointer d)
{
    at(f, "num", tap);
    assert_js(f, "document.activeElement.id", "num");
    assert_js(f, "String(P())", "null");
}

static void test_number_type(Fixture *f, gconstpointer d)
{
    at(f, "typed", tap);
    press(f, "-", tap); /* min=0 なので符号キーは無効 */
    assert_js(f, VALUE("typed"), "12");
    press(f, "3.4", tap);
    assert_js(f, VALUE("typed"), "3.4");
    press(f, "<<<", tap);
    assert_js(f, VALUE("typed"), "");

    at(f, "side", tap);
    press(f, "-", tap);
    assert_js(f, VALUE("side"), "-7");
    press(f, "C--5", tap); /* 「-」だけの途中状態で重ねて押しても壊れない */
    assert_js(f, VALUE("side"), "-5");
}

static void test_integer_and_limits(Fixture *f, gconstpointer d)
{
    at(f, "int", tap);
    press(f, "4.2", tap); /* inputmode=numeric では小数点キーが無効 */
    assert_js(f, VALUE("int"), "42");
    at(f, "low", tap);
    press(f, "12345", tap);
    assert_js(f, VALUE("low"), "123"); /* maxlength=3 */
}

static void test_other_fields(Fixture *f, gconstpointer d)
{
    at(f, "num", tap);
    assert_js(f, SHOWN, "true");
    at(f, "text", tap); /* 文字の欄に移ったら閉じる（英数字は今後対応） */
    assert_js(f, SHOWN, "false");
    at(f, "ro", tap);
    assert_js(f, SHOWN, "false");
    at(f, "num", tap);
    assert_js(f, SHOWN, "true");
    tap(f, 640, 600); /* 何もない所 */
    assert_js(f, SHOWN, "false");
    at(f, "num", tap);
    js(f, "document.getElementById('num').remove()");
    wait_ms(f, 400);
    assert_js(f, SHOWN, "false");
}

static void test_never_covers_field(Fixture *f, gconstpointer d)
{
    static const char *const ids[] = { "num", "int", "typed", "low", "side" };
    for (gsize i = 0; i < G_N_ELEMENTS(ids); i++) {
        at(f, ids[i], tap);
        assert_js(f, "(()=>{const a=P().getBoundingClientRect(),b=document.activeElement.getBoundingClientRect();"
                     "const inside=a.left>=0&&a.top>=0&&a.right<=innerWidth&&a.bottom<=innerHeight;"
                     "const apart=a.right<=b.left||b.right<=a.left||a.bottom<=b.top||b.bottom<=a.top;"
                     "return a.width>300&&inside&&apart})()", "true");
    }
}

static void test_modal_dialog(Fixture *f, gconstpointer d)
{
    js(f, "document.getElementById('dlg').showModal()");
    wait_ms(f, 100);
    js(f, "document.activeElement.blur()");
    at(f, "inner", tap);
    assert_js(f, SHOWN, "true");
    press(f, "45", tap);
    assert_js(f, VALUE("inner"), "45");
    assert_js(f, "String(document.getElementById('dlg').open)", "true");
}

static void test_strict_csp(Fixture *f, gconstpointer d)
{
    assert_js(f, "getComputedStyle(document.getElementById('num')).position", "static"); /* CSP が効いている */
    at(f, "num", tap);
    assert_js(f, SHOWN, "true");
    press(f, "31", tap);
    assert_js(f, VALUE("num"), "31");
}

static void test_isolated(Fixture *f, gconstpointer d)
{
    at(f, "num", tap);
    assert_js(f, "typeof MH_MODE+' '+P().shadowRoot", "undefined null");
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
#define ADD(name, mode, func) g_test_add("/keypad/" name, Fixture, GINT_TO_POINTER(mode), setup, func, teardown)
    ADD("touch-replaces-and-submits", MH_KEYPAD_AUTO, test_touch_replaces_and_submits);
    ADD("auto-ignores-mouse", MH_KEYPAD_AUTO, test_auto_ignores_mouse);
    ADD("always-with-mouse", MH_KEYPAD_ALWAYS, test_always_with_mouse);
    ADD("off", MH_KEYPAD_OFF, test_off);
    ADD("number-type", MH_KEYPAD_AUTO, test_number_type);
    ADD("integer-and-limits", MH_KEYPAD_AUTO, test_integer_and_limits);
    ADD("other-fields", MH_KEYPAD_AUTO, test_other_fields);
    ADD("never-covers-field", MH_KEYPAD_AUTO, test_never_covers_field);
    ADD("modal-dialog", MH_KEYPAD_AUTO, test_modal_dialog);
    ADD("strict-csp", MH_KEYPAD_AUTO | STRICT_CSP, test_strict_csp);
    ADD("isolated", MH_KEYPAD_AUTO, test_isolated);
    return g_test_run();
}
