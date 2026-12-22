/* キオスクとしての制限の結合テスト（ヘッドレスの WebKit を使う） */
#include "page-fixture.h"

/* 移動先には、つながらないポートを使う。移動が許可されると、中身はエラー画面に変わる。 */
#define ELSEWHERE "http://127.0.0.1:9/"
#define PAGE "<!doctype html><meta charset=utf-8><style>a,p,input{display:block;width:200px;height:40px}</style>" \
    "<script>window.menus=0;addEventListener('contextmenu',()=>menus++)</script>" \
    "<a id=link href='" ELSEWHERE "'>別のサイト</a><a id=blank target=_blank href='" ELSEWHERE "'>別の窓</a>" \
    "<a id=mail href='mailto:a@example.com'>メール</a>" \
    "<p id=p style='user-select:text;cursor:pointer'>文字</p><input id=in value=1>"

static void open_with(Fixture *f, const MhSettings *settings)
{
    page_open(f, PAGE, settings, NULL);
}

static void test_blocks(void)
{
    static const char *const ids[] = { "link", "blank", "mail" };
    Fixture f = { 0 };
    MhSettings s;
    mh_settings_init(&s);
    open_with(&f, &s);
    for (gsize i = 0; i < G_N_ELEMENTS(ids); i++) {
        g_test_expect_message(G_LOG_DOMAIN, G_LOG_LEVEL_MESSAGE, "*許可していないサイト*");
        at(&f, ids[i], click);
        wait_ms(&f, 300);
        g_test_assert_expected_messages();
        assert_js(&f, "String(!!document.getElementById('p'))", "true");
    }
    g_test_expect_message(G_LOG_DOMAIN, G_LOG_LEVEL_MESSAGE, "*許可していないサイト*");
    js(&f, "location.href='" ELSEWHERE "'"); /* スクリプトによる移動 */
    wait_ms(&f, 300);
    g_test_assert_expected_messages();
    js(&f, "location.hash='#x'"); /* 同じページの中は動ける */
    assert_js(&f, "location.href", "http://localhost/#x");
    teardown(&f, NULL);
}

static void test_allows(gconstpointer id)
{
    Fixture f = { 0 };
    MhSettings s;
    mh_settings_init(&s);
    s.allowed_origins = g_strsplit("http://127.0.0.1:9", " ", 0);
    open_with(&f, &s);
    at(&f, id, click); /* target=_blank も同じ画面で開く */
    wait_ms(&f, 500);
    assert_js(&f, "String(!!document.getElementById('p'))", "false");
    mh_settings_clear(&s);
    teardown(&f, NULL);
}

static gboolean count_menu(WebKitWebView *web_view, gpointer menu, gpointer hit, int *count)
{
    (void)web_view, (void)menu, (void)hit;
    (*count)++;
    return FALSE;
}

static void test_defaults(void)
{
    Fixture f = { 0 };
    MhSettings s;
    mh_settings_init(&s);
    open_with(&f, &s);
    assert_js(&f, "getComputedStyle(document.getElementById('p')).webkitUserSelect", "none");
    assert_js(&f, "getComputedStyle(document.getElementById('in')).webkitUserSelect", "text");
    assert_js(&f, "getComputedStyle(document.getElementById('p')).cursor", "pointer");
    assert_js(&f, "String(innerWidth)", "1280");

    int menus = 0; /* こちらより先に止められるので、呼ばれないはず */
    g_signal_connect(f.web_view, "context-menu", G_CALLBACK(count_menu), &menus);
    send(&f, wpe_event_pointer_button_new(WPE_EVENT_POINTER_DOWN, f.view, WPE_INPUT_SOURCE_MOUSE, 2000, 0, 3, 50, 150, 1));
    send(&f, wpe_event_pointer_button_new(WPE_EVENT_POINTER_UP, f.view, WPE_INPUT_SOURCE_MOUSE, 2040, 0, 3, 50, 150, 0));
    wait_ms(&f, 300);
    assert_js(&f, "String(menus)", "1"); /* ページには届く */
    g_assert_cmpint(menus, ==, 0);
    teardown(&f, NULL);
}

static void test_changed(void)
{
    Fixture f = { 0 };
    MhSettings s;
    mh_settings_init(&s);
    s.text_selection = TRUE;
    s.hide_cursor = TRUE;
    s.zoom = 2;
    open_with(&f, &s);
    assert_js(&f, "getComputedStyle(document.getElementById('p')).webkitUserSelect", "text");
    assert_js(&f, "getComputedStyle(document.getElementById('p')).cursor", "none");
    assert_js(&f, "String(innerWidth)", "640");
    at(&f, "in", tap); /* 拡大していても、触れた欄にキーパッドが出る */
    assert_js(&f, "document.activeElement.id+document.querySelectorAll('[popover=manual]').length", "in1");
    teardown(&f, NULL);
}

/* 操作がなくても、ページが音を鳴らせる（流すのは無音のデータ） */
static void test_autoplay(void)
{
    Fixture f = { 0 };
    MhSettings s;
    mh_settings_init(&s);
    page_open(&f, "<!doctype html><script>window.r='';"
        "const n=8000,b=new DataView(new ArrayBuffer(44+n)),w=(o,t)=>[...t].forEach((c,i)=>b.setUint8(o+i,c.charCodeAt(0)));"
        "w(0,'RIFF');b.setUint32(4,36+n,true);w(8,'WAVEfmt ');b.setUint32(16,16,true);b.setUint16(20,1,true);"
        "b.setUint16(22,1,true);b.setUint32(24,8000,true);b.setUint32(28,8000,true);b.setUint16(32,1,true);"
        "b.setUint16(34,8,true);w(36,'data');b.setUint32(40,n,true);for(let i=44;i<44+n;i++)b.setUint8(i,128);"
        "new Audio(URL.createObjectURL(new Blob([b],{type:'audio/wav'}))).play()"
        ".then(()=>r='played',e=>r=e.name)</script>", &s, NULL);
    g_autofree char *r = js(&f, "r");
    for (int i = 0; i < 50 && !*r; i++) {
        wait_ms(&f, 100);
        g_free(r);
        r = js(&f, "r");
    }
    g_assert_cmpstr(r, ==, "played");
    teardown(&f, NULL);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/restrict/blocks", test_blocks);
    g_test_add_data_func("/restrict/allows-link", "link", test_allows);
    g_test_add_data_func("/restrict/allows-new-window", "blank", test_allows);
    g_test_add_func("/restrict/defaults", test_defaults);
    g_test_add_func("/restrict/changed", test_changed);
    g_test_add_func("/restrict/autoplay", test_autoplay);
    return g_test_run();
}
