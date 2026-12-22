/* 自己復旧の結合テスト（ヘッドレスの WebKit と、壊れ方を選べる HTTP サーバーを使う） */
#include "page-fixture.h"
#include "recover.h"

typedef enum { SERVE_OK, SERVE_503, SERVE_STALL } Mode;

typedef struct {
    Fixture f;
    GSocketService *service;
    GPtrArray *stalled;
    guint16 port;
    Mode mode;
    int hits; /* 「/」が読まれた回数 */
    char *url;
} Bench;

typedef struct {
    Bench *bench;
    GSocketConnection *connection;
    char text[4096];
} Request;

static void on_request(GObject *stream, GAsyncResult *result, gpointer data)
{
    g_autofree Request *q = data;
    g_autoptr(GSocketConnection) connection = q->connection;
    if (g_input_stream_read_finish(G_INPUT_STREAM(stream), result, NULL) <= 0)
        return; /* 使われないまま閉じた接続 */
    Bench *b = q->bench;
    const char *request = q->text;
    gboolean top = g_str_has_prefix(request, "GET / ");
    if (top)
        b->hits++;
    if (b->mode == SERVE_STALL) {
        g_ptr_array_add(b->stalled, g_object_ref(connection)); /* つながるが返事をしない */
        return;
    }
    g_autofree char *body = g_strdup_printf("<!doctype html><title>t</title><body id=%s><a href=/two>2</a>", top ? "one" : "two");
    g_autofree char *reply = g_strdup_printf(
        "HTTP/1.1 %s\r\nContent-Type: text/html\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n%s",
        b->mode == SERVE_503 ? "503 Service Unavailable" : "200 OK", strlen(body), body);
    g_output_stream_write_all(g_io_stream_get_output_stream(G_IO_STREAM(connection)), reply, strlen(reply), NULL, NULL, NULL);
    g_io_stream_close(G_IO_STREAM(connection), NULL, NULL);
}

/* WebKit は使う前に接続だけ開くことがあるので、要求が届くのを待って止まらないようにする。 */
static gboolean on_connection(GSocketService *service, GSocketConnection *connection, GObject *source, Bench *b)
{
    (void)service, (void)source;
    Request *q = g_new0(Request, 1);
    q->bench = b;
    q->connection = g_object_ref(connection);
    g_input_stream_read_async(g_io_stream_get_input_stream(G_IO_STREAM(connection)), q->text, sizeof(q->text) - 1,
                              G_PRIORITY_DEFAULT, NULL, on_request, q);
    return TRUE;
}

static void server_start(Bench *b)
{
    g_autoptr(GError) error = NULL;
    b->service = g_socket_service_new();
    if (b->port)
        g_socket_listener_add_inet_port(G_SOCKET_LISTENER(b->service), b->port, NULL, &error);
    else
        b->port = g_socket_listener_add_any_inet_port(G_SOCKET_LISTENER(b->service), NULL, &error);
    g_assert_no_error(error);
    g_signal_connect(b->service, "incoming", G_CALLBACK(on_connection), b);
    g_socket_service_start(b->service);
}

static void server_stop(Bench *b)
{
    g_socket_service_stop(b->service);
    g_socket_listener_close(G_SOCKET_LISTENER(b->service));
    g_clear_object(&b->service);
}

static void bench_open(Bench *b, guint retry, guint idle, guint response)
{
    MhSettings s;
    mh_settings_init(&s);
    s.retry_interval_sec = retry;
    s.idle_timeout_sec = idle;
    s.response_timeout_sec = response;
    b->url = g_strdup_printf("http://127.0.0.1:%u", b->port);
    b->f.scale = 1;
    b->f.time = 1000;
    b->f.loop = g_main_loop_new(NULL, FALSE);
    g_autoptr(WebKitNetworkSession) session = webkit_network_session_new_ephemeral();
    b->f.web_view = g_object_new(WEBKIT_TYPE_WEB_VIEW, "display", wpe_display_get_default(),
                                 "network-session", session, NULL);
    b->f.view = webkit_web_view_get_wpe_view(b->f.web_view);
    mh_restrict_install(b->f.web_view, b->url, &s);
    mh_recover_start(b->f.web_view, b->url, &s);
}

static void bench_setup(Bench *b, gconstpointer data)
{
    (void)data;
    b->stalled = g_ptr_array_new_with_free_func(g_object_unref);
    server_start(b);
}

static void bench_teardown(Bench *b, gconstpointer data)
{
    teardown(&b->f, data);
    if (b->service)
        server_stop(b);
    g_ptr_array_unref(b->stalled);
    g_free(b->url);
}

/* 表示中の body の id が expected になるまで待つ */
static void wait_page(Bench *b, const char *expected, guint limit_ms)
{
    g_autofree char *id = NULL;
    for (guint waited = 0; waited <= limit_ms; waited += 100) {
        g_free(id);
        id = js(&b->f, "document.body?document.body.id:''");
        if (strcmp(id, expected) == 0)
            return;
        wait_ms(&b->f, 100);
    }
    g_assert_cmpstr(id, ==, expected);
}

#define ERROR_PAGE "miharashi-error"

static void test_server_starts_late(Bench *b, gconstpointer d)
{
    server_stop(b);
    bench_open(b, 1, 0, 30);
    wait_page(b, ERROR_PAGE, 5000);
    js(&b->f, "window.kept=1");
    wait_ms(&b->f, 2500); /* 失敗を繰り返しても、エラー画面は描き直さない */
    assert_js(&b->f, "String(window.kept)", "1");
    server_start(b);
    wait_page(b, "one", 4000);
    int hits = b->hits;
    wait_ms(&b->f, 2500); /* つながった後は読み込み直さない */
    g_assert_cmpint(b->hits, ==, hits);
}

/* 起動直後は、設定より短い間隔で再試行する。一度表示した後は設定どおりにする。 */
static void test_boot_retry(Bench *b, gconstpointer d)
{
    server_stop(b);
    bench_open(b, 30, 0, 30);
    wait_page(b, ERROR_PAGE, 5000);
    server_start(b);
    wait_page(b, "one", 5000);
    server_stop(b);
    js(&b->f, "location.href='/two'");
    wait_page(b, ERROR_PAGE, 5000);
    server_start(b);
    wait_ms(&b->f, 5000);
    wait_page(b, ERROR_PAGE, 0);
}

static void test_server_error(Bench *b, gconstpointer d)
{
    b->mode = SERVE_503;
    bench_open(b, 1, 0, 30);
    wait_page(b, ERROR_PAGE, 5000);
    b->mode = SERVE_OK;
    wait_page(b, "one", 4000);
}

static void test_lost_on_navigation(Bench *b, gconstpointer d)
{
    bench_open(b, 1, 0, 30);
    wait_page(b, "one", 5000);
    server_stop(b);
    js(&b->f, "location.href='/two'");
    wait_page(b, ERROR_PAGE, 4000);
    server_start(b);
    wait_page(b, "one", 4000); /* 最初の画面に戻る */
}

static void test_no_response(Bench *b, gconstpointer d)
{
    b->mode = SERVE_STALL;
    bench_open(b, 1, 0, 2);
    wait_page(b, ERROR_PAGE, 6000);
    b->mode = SERVE_OK;
    wait_page(b, "one", 6000);
}

static void test_crash(Bench *b, gconstpointer d)
{
    bench_open(b, 1, 0, 30);
    wait_page(b, "one", 5000);
    g_test_expect_message(G_LOG_DOMAIN, G_LOG_LEVEL_WARNING, "*プロセスが終了*");
    webkit_web_view_terminate_web_process(b->f.web_view);
    g_test_assert_expected_messages();
    wait_page(b, "one", 5000);
    g_assert_cmpint(b->hits, ==, 2);
    /* 続けて落ちたときは、エラー画面を出して間隔をあける */
    g_test_expect_message(G_LOG_DOMAIN, G_LOG_LEVEL_WARNING, "*プロセスが終了*");
    webkit_web_view_terminate_web_process(b->f.web_view);
    g_test_assert_expected_messages();
    wait_page(b, ERROR_PAGE, 3000);
    wait_page(b, "one", 5000);
}

static void test_hang(Bench *b, gconstpointer d)
{
    bench_open(b, 1, 0, 2);
    wait_page(b, "one", 5000);
    wait_ms(&b->f, 5000); /* 正常なページは止めない */
    g_assert_cmpint(b->hits, ==, 1);
    g_test_expect_message(G_LOG_DOMAIN, G_LOG_LEVEL_WARNING, "*応答がない*");
    webkit_web_view_evaluate_javascript(b->f.web_view, "for(;;);", -1, NULL, NULL, NULL, NULL, NULL);
    wait_ms(&b->f, 9000);
    g_test_assert_expected_messages();
    wait_page(b, "one", 3000);
    g_assert_cmpint(b->hits, ==, 2);
}

static void test_idle(Bench *b, gconstpointer d)
{
    bench_open(b, 1, 2, 30);
    wait_page(b, "one", 5000);
    js(&b->f, "location.href='/two'");
    wait_page(b, "two", 3000);
    for (int i = 0; i < 4; i++) { /* 操作している間は戻らない */
        tap(&b->f, 600, 400);
        wait_ms(&b->f, 700);
    }
    assert_js(&b->f, "document.body.id", "two");
    wait_page(b, "one", 4000);
    int hits = b->hits;
    tap(&b->f, 600, 400); /* 最初の画面にいるときは、操作の後も読み込み直さない */
    wait_ms(&b->f, 3000);
    g_assert_cmpint(b->hits, ==, hits);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
#define ADD(name, func) g_test_add("/recover/" name, Bench, NULL, bench_setup, func, bench_teardown)
    ADD("server-starts-late", test_server_starts_late);
    ADD("boot-retry", test_boot_retry);
    ADD("server-error", test_server_error);
    ADD("lost-on-navigation", test_lost_on_navigation);
    ADD("no-response", test_no_response);
    ADD("crash", test_crash);
    ADD("hang", test_hang);
    ADD("idle", test_idle);
    return g_test_run();
}
