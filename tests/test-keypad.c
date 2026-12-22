/* 内蔵キーパッドの結合テスト
 *
 * ヘッドレスの WebKit に本物のタッチ・マウスイベントを送り、ページから見える結果を確かめる。
 * キーパッドは閉じた Shadow DOM にあるので、キーの位置は popover の位置と配置から求める。
 */
#include "page-fixture.h"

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
    "<input class=spot style='left:640px;top:340px' id=mail type=email>" \
    "<textarea class=spot style='left:640px;top:600px' id=area></textarea>" \
    "<p class=spot style='left:40px;top:340px' id=edit contenteditable></p>" \
    "<dialog id=dlg><input id=inner type=number value=3></dialog>"

#define STRICT_CSP 0x100 /* HMI が style-src 'none' を指定している場合 */

static void setup(Fixture *f, gconstpointer data)
{
    int flags = GPOINTER_TO_INT(data);
    MhSettings settings;
    mh_settings_init(&settings);
    settings.keypad = flags & 0xff;
    page_open(f, PAGE, &settings, flags & STRICT_CSP ? "style-src 'none'" : NULL);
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

/* 英数字キーボードの、row 段目（0 から）の左から col（20 分割）の位置を押す */
static void key_at(Fixture *f, int row, double col)
{
    g_autofree char *where = js(f, "(()=>{const r=P().getBoundingClientRect();return r.left+' '+r.top+' '+r.width})()");
    char *end;
    double x = g_ascii_strtod(where, &end), y = g_ascii_strtod(end, &end), w = g_ascii_strtod(end, NULL);
    tap(f, x + 13 + (w - 26) * col / 20, y + 13 + row * 64 + 28);
}

#define KEY_SHIFT 3, 1.5
#define KEY_BACK 3, 18.5
#define KEY_SYMBOLS 4, 1.5
#define KEY_EXTRA 4, 4
#define KEY_SPACE 4, 8
#define KEY_CLOSE 4, 14.5
#define KEY_ENTER 4, 18

/* 英小文字か数字を 1 つずつ押す */
static void type_keys(Fixture *f, const char *keys)
{
    static const char *const rows[] = { "1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm" };
    static const double left[] = { 0, 0, 1, 3 };
    for (; *keys; keys++) {
        for (int i = 0; i < 4; i++) {
            const char *found = strchr(rows[i], *keys);
            if (found)
                key_at(f, i, left[i] + 2 * (found - rows[i]) + 1);
        }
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

static void test_text(Fixture *f, gconstpointer d)
{
    at(f, "text", tap);
    assert_js(f, SHOWN, "true");
    js(f, "document.activeElement.setSelectionRange(3,3)");
    type_keys(f, "q7"); /* 文字の欄は置き換えずに続きから入る */
    assert_js(f, VALUE("text"), "abcq7");
    key_at(f, KEY_SHIFT); /* 1 回: 次の 1 文字だけ大文字 */
    type_keys(f, "am");
    key_at(f, KEY_SPACE);
    key_at(f, KEY_SHIFT);
    key_at(f, KEY_SHIFT); /* 2 回: 大文字に固定 */
    type_keys(f, "lz");
    key_at(f, KEY_SHIFT);
    type_keys(f, "p");
    assert_js(f, VALUE("text"), "abcq7Am LZp");
    key_at(f, KEY_BACK);
    key_at(f, KEY_SYMBOLS);
    key_at(f, 1, 1);  /* @ */
    key_at(f, 2, 16); /* \ */
    key_at(f, KEY_SHIFT);
    key_at(f, 3, 8);  /* < */
    assert_js(f, VALUE("text"), "abcq7Am LZ@\\<");
    key_at(f, KEY_SYMBOLS);
    type_keys(f, "k");
    assert_js(f, "log=[],''", "");
    key_at(f, KEY_ENTER);
    assert_js(f, VALUE("text"), "abcq7Am LZ@\\<k");
    assert_js(f, "log.join()", "keydown:text,change:text");
    assert_js(f, SHOWN, "false");
}

static void test_text_kinds(Fixture *f, gconstpointer d)
{
    at(f, "mail", tap);
    type_keys(f, "a");
    key_at(f, KEY_EXTRA);
    type_keys(f, "b");
    assert_js(f, VALUE("mail"), "a@b");
    key_at(f, KEY_CLOSE); /* キーボードが次の欄に重なっているので閉じる */

    at(f, "area", tap);
    type_keys(f, "x");
    key_at(f, KEY_ENTER); /* 複数行の欄では改行し、開いたまま */
    type_keys(f, "y");
    assert_js(f, "JSON.stringify(" VALUE("area") ")", "\"x\\ny\"");
    assert_js(f, SHOWN, "true");
    key_at(f, KEY_CLOSE);
    assert_js(f, SHOWN, "false");

    at(f, "edit", tap);
    type_keys(f, "ok");
    assert_js(f, "document.getElementById('edit').textContent", "ok");
    at(f, "num", tap); /* 数値の欄に移るとテンキーに変わる */
    press(f, "8", tap);
    assert_js(f, VALUE("num"), "8");
}

static void test_hold_backspace(Fixture *f, gconstpointer d)
{
    js(f, "document.getElementById('text').value='0123456789'");
    at(f, "text", tap);
    js(f, "document.activeElement.setSelectionRange(10,10)");
    g_autofree char *where = js(f, "(()=>{const r=P().getBoundingClientRect();return (r.right-50)+' '+(r.top+13+3*64+28)})()");
    char *end;
    double x = g_ascii_strtod(where, &end), y = g_ascii_strtod(end, NULL);
    send(f, wpe_event_touch_new(WPE_EVENT_TOUCH_DOWN, f->view, WPE_INPUT_SOURCE_TOUCHSCREEN, f->time += 400, 0, 1, x, y));
    wait_ms(f, 900);
    send(f, wpe_event_touch_new(WPE_EVENT_TOUCH_UP, f->view, WPE_INPUT_SOURCE_TOUCHSCREEN, f->time += 900, 0, 1, x, y));
    wait_ms(f, 100);
    g_autofree char *left = js(f, VALUE("text"));
    g_assert_cmpuint(strlen(left), <, 8); /* 押し続けて 3 文字以上消えた */
    g_assert_cmpuint(strlen(left), >, 0);
    wait_ms(f, 300);
    assert_js(f, VALUE("text"), left); /* 離したら止まる */
}

static void test_never_covers_field(Fixture *f, gconstpointer d)
{
    static const char *const ids[] = { "num", "int", "typed", "low", "side", "text", "mail", "area", "edit" };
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
    ADD("text", MH_KEYPAD_AUTO, test_text);
    ADD("text-kinds", MH_KEYPAD_AUTO, test_text_kinds);
    ADD("hold-backspace", MH_KEYPAD_AUTO, test_hold_backspace);
    ADD("never-covers-field", MH_KEYPAD_AUTO, test_never_covers_field);
    ADD("modal-dialog", MH_KEYPAD_AUTO, test_modal_dialog);
    ADD("strict-csp", MH_KEYPAD_AUTO | STRICT_CSP, test_strict_csp);
    ADD("isolated", MH_KEYPAD_AUTO, test_isolated);
    return g_test_run();
}
