/* 管理 API の結合テスト（ヘッドレスの WebKit に、HTTP で実際に要求を送る） */
#include <glib/gstdio.h>
#include <libsoup/soup.h>

#include "admin.h"
#include "page-fixture.h"
#include "recover.h"

#define TOKEN "0123456789abcdef0123456789abcdef"

typedef struct {
    Fixture f;
    SoupSession *session;
    SoupServer *hmi;
    char *start, *api, *dir, *token_file;
    int hits;
    GBytes *reply;
} Bench;

static void on_hmi(SoupServer *server, SoupServerMessage *msg, const char *path, GHashTable *query, gpointer data)
{
    (void)server, (void)query;
    ((Bench *)data)->hits++;
    g_autofree char *body = g_strdup_printf("<!doctype html><body id='p%s' style='background:#f00'>", path + 1);
    soup_server_message_set_status(msg, 200, NULL);
    soup_server_message_set_response(msg, "text/html", SOUP_MEMORY_COPY, body, strlen(body));
}

static guint free_port(void)
{
    g_autoptr(GSocketListener) listener = g_socket_listener_new();
    guint port = g_socket_listener_add_any_inet_port(listener, NULL, NULL);
    g_socket_listener_close(listener);
    return port;
}

static void on_reply(GObject *session, GAsyncResult *result, gpointer data)
{
    Bench *b = data;
    b->reply = soup_session_send_and_read_finish(SOUP_SESSION(session), result, NULL);
    g_main_loop_quit(b->f.loop);
}

/* 要求を送り、状態コードを返す。本文は b->reply に入る。chunked なら長さを名乗らずに送る。 */
static guint request_full(Bench *b, const char *method, const char *path, const char *token,
                          const char *body, gsize length, gboolean chunked)
{
    g_autofree char *url = g_strconcat(b->api, path, NULL);
    g_autoptr(SoupMessage) msg = soup_message_new(method, url);
    if (token) {
        g_autofree char *header = g_strconcat("Bearer ", token, NULL);
        soup_message_headers_append(soup_message_get_request_headers(msg), "Authorization", header);
    }
    if (body) {
        g_autoptr(GInputStream) stream = g_memory_input_stream_new_from_data(g_memdup2(body, length), length, g_free);
        soup_message_set_request_body(msg, "text/plain", stream, chunked ? -1 : (gssize)length);
    }
    g_clear_pointer(&b->reply, g_bytes_unref);
    soup_session_send_and_read_async(b->session, msg, G_PRIORITY_DEFAULT, NULL, on_reply, b);
    g_main_loop_run(b->f.loop);
    return soup_message_get_status(msg);
}

static guint request(Bench *b, const char *method, const char *path, const char *token, const char *body)
{
    return request_full(b, method, path, token, body, body ? strlen(body) : 0, FALSE);
}

static gboolean reply_has(Bench *b, const char *text)
{
    gsize size;
    const char *data = g_bytes_get_data(b->reply, &size);
    return g_strstr_len(data, size, text) != NULL;
}

static void wait_page(Bench *b, const char *id)
{
    g_autofree char *now = NULL;
    for (int i = 0; i < 40; i++) {
        g_free(now);
        now = js(&b->f, "document.body?document.body.id:''");
        if (strcmp(now, id) == 0)
            return;
        wait_ms(&b->f, 100);
    }
    g_assert_cmpstr(now, ==, id);
}

static void bench_setup(Bench *b, gconstpointer data)
{
    int mode = GPOINTER_TO_INT(data);
    b->hmi = soup_server_new(NULL, NULL);
    soup_server_add_handler(b->hmi, NULL, on_hmi, b, NULL);
    guint port = free_port();
    g_assert_true(soup_server_listen_local(b->hmi, port, SOUP_SERVER_LISTEN_IPV4_ONLY, NULL));
    b->start = g_strdup_printf("http://127.0.0.1:%u/", port);
    b->dir = g_dir_make_tmp("miharashi-XXXXXX", NULL);
    b->token_file = g_build_filename(b->dir, "token", NULL);
    g_assert_true(g_file_set_contents(b->token_file, TOKEN "\n", -1, NULL));
    g_assert_cmpint(g_chmod(b->token_file, mode), ==, 0);

    MhSettings s;
    mh_settings_init(&s);
    s.retry_interval_sec = 1;
    s.admin_listen = g_strdup_printf("127.0.0.1:%u", free_port());
    s.admin_token_file = g_strdup(b->token_file);
    s.allowed_origins = g_strsplit("http://localhost:1", " ", 0);
    b->api = g_strdup_printf("http://%s", s.admin_listen);
    b->session = soup_session_new();
    b->f.loop = g_main_loop_new(NULL, FALSE);
    g_autoptr(WebKitNetworkSession) session = webkit_network_session_new_ephemeral();
    b->f.web_view = g_object_new(WEBKIT_TYPE_WEB_VIEW, "display", wpe_display_get_default(),
                                 "network-session", session, NULL);
    b->f.view = webkit_web_view_get_wpe_view(b->f.web_view);
    wpe_toplevel_resize(wpe_view_get_toplevel(b->f.view), 640, 360);
    mh_restrict_install(b->f.web_view, b->start, &s);
    mh_recover_start(b->f.web_view, b->start, &s);
    if (mode & 07)
        g_test_expect_message(G_LOG_DOMAIN, G_LOG_LEVEL_WARNING, "*トークン*");
    g_assert_true(mh_admin_start(b->f.web_view, &s) == !(mode & 07));
    g_test_assert_expected_messages();
    mh_settings_clear(&s);
    wait_page(b, "p");
}

static void bench_teardown(Bench *b, gconstpointer data)
{
    teardown(&b->f, data);
    g_clear_pointer(&b->reply, g_bytes_unref);
    g_object_unref(b->session);
    soup_server_disconnect(b->hmi);
    g_object_unref(b->hmi);
    g_unlink(b->token_file);
    g_rmdir(b->dir);
    g_free(b->start), g_free(b->api), g_free(b->dir), g_free(b->token_file);
}

static void test_auth(Bench *b, gconstpointer d)
{
    static const char *const paths[] = { "/api/status", "/api/screenshot", "/api/reload", "/api/url", "/", "/x" };
    for (gsize i = 0; i < G_N_ELEMENTS(paths); i++) {
        g_assert_cmpuint(request(b, "GET", paths[i], NULL, NULL), ==, 401);
        g_assert_cmpuint(request(b, "POST", paths[i], TOKEN "x", b->start), ==, 401);
    }
    int hits = b->hits;
    wait_ms(&b->f, 300);
    g_assert_cmpint(b->hits, ==, hits); /* 何も起きていない */
    g_assert_cmpuint(request(b, "GET", "/api/status", TOKEN, NULL), ==, 200);
    g_assert_true(reply_has(b, "\"state\":\"ok\""));
    g_assert_true(reply_has(b, b->start));
}

static void test_url(Bench *b, gconstpointer d)
{
    g_autofree char *two = g_strconcat(b->start, "two", NULL);
    g_autofree char *with_newline = g_strconcat(two, "\n", NULL);
    g_assert_cmpuint(request(b, "POST", "/api/url", TOKEN, with_newline), ==, 200);
    wait_page(b, "ptwo");
    g_assert_cmpuint(request(b, "GET", "/api/status", TOKEN, NULL), ==, 200);
    g_autofree char *expected = g_strdup_printf("\"start_url\":\"%s\"", two);
    g_assert_true(reply_has(b, expected));

    g_assert_cmpuint(request(b, "POST", "/api/url", TOKEN, "http://evil.example/"), ==, 403);
    g_assert_cmpuint(request(b, "POST", "/api/url", TOKEN, "file:///etc/passwd"), ==, 403);
    g_assert_cmpuint(request(b, "POST", "/api/url", TOKEN, "javascript:alert(1)"), ==, 400);
    g_assert_cmpuint(request(b, "POST", "/api/url", TOKEN, "about:blank"), ==, 400);
    g_assert_cmpuint(request(b, "POST", "/api/url", TOKEN, ""), ==, 400);
    g_assert_cmpuint(request(b, "POST", "/api/url", TOKEN, NULL), ==, 400);
    g_assert_cmpuint(request_full(b, "POST", "/api/url", TOKEN, "http://a\0b/", 11, FALSE), ==, 400);
    wait_ms(&b->f, 300);
    wait_page(b, "ptwo"); /* 断ったときは変わらない */

    /* 許可したサイトなら、つながらなくても受け付けてエラー画面になる */
    g_assert_cmpuint(request(b, "POST", "/api/url", TOKEN, "http://localhost:1/"), ==, 200);
    wait_page(b, "miharashi-error");
    g_assert_cmpuint(request(b, "GET", "/api/status", TOKEN, NULL), ==, 200);
    g_assert_true(reply_has(b, "\"state\":\"error\""));
}

static void test_too_large(Bench *b, gconstpointer d)
{
    gsize size = 3 * 1024 * 1024;
    g_autofree char *big = g_strnfill(size, 'a');
    g_assert_cmpuint(request_full(b, "POST", "/api/url", TOKEN, big, 5000, FALSE), ==, 413);
    g_assert_cmpuint(request_full(b, "POST", "/api/url", TOKEN, big, 5000, TRUE), ==, 413);
    g_assert_cmpuint(request_full(b, "POST", "/api/url", TOKEN, big, size, TRUE), ==, 413);
    g_assert_cmpuint(request(b, "GET", "/api/status", TOKEN, NULL), ==, 200); /* 動き続けている */
}

static void test_reload(Bench *b, gconstpointer d)
{
    int hits = b->hits;
    js(&b->f, "document.body.id='changed'");
    g_assert_cmpuint(request(b, "POST", "/api/reload", TOKEN, NULL), ==, 200);
    wait_page(b, "p");
    g_assert_cmpint(b->hits, >, hits);
    g_assert_cmpuint(request(b, "GET", "/api/reload", TOKEN, NULL), ==, 405);
    g_assert_cmpuint(request(b, "POST", "/api/status", TOKEN, NULL), ==, 405);
    g_assert_cmpuint(request(b, "GET", "/api/nothing", TOKEN, NULL), ==, 404);
}

static void test_screenshot(Bench *b, gconstpointer d)
{
    wait_ms(&b->f, 300);
    for (int i = 0; i < 2; i++) { /* 続けて何度でも撮れる */
        g_assert_cmpuint(request(b, "GET", "/api/screenshot", TOKEN, NULL), ==, 200);
        gsize size;
        const guint8 *png = g_bytes_get_data(b->reply, &size);
        g_assert_cmpuint(size, >, 33);
        g_assert_cmpmem(png, 8, "\x89PNG\r\n\x1a\n", 8);
        g_assert_cmpuint(png[18] << 8 | png[19], ==, 640);
        g_assert_cmpuint(png[22] << 8 | png[23], ==, 360);
    }
}

static void test_bad_token_file(Bench *b, gconstpointer d)
{
    /* ほかの利用者が読めるトークンでは API を始めない。画面は出ている（setup で確認済み） */
    g_assert_cmpuint(request(b, "GET", "/api/status", TOKEN, NULL), ==, 0);
}

static void test_quit_while_capturing(Bench *b, gconstpointer d)
{
    g_autofree char *url = g_strconcat(b->api, "/api/screenshot", NULL);
    g_autoptr(SoupMessage) msg = soup_message_new("GET", url);
    soup_message_headers_append(soup_message_get_request_headers(msg), "Authorization", "Bearer " TOKEN);
    g_autoptr(GCancellable) cancel = g_cancellable_new();
    soup_session_send_and_read_async(b->session, msg, 0, cancel, on_reply, b);
    wait_ms(&b->f, 5);
    g_cancellable_cancel(cancel); /* 相手が待たずに切断しても、次の撮影ができる */
    wait_ms(&b->f, 1000);
    g_assert_cmpuint(request(b, "GET", "/api/screenshot", TOKEN, NULL), ==, 200);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
#define ADD(name, mode, func) g_test_add("/admin/" name, Bench, GINT_TO_POINTER(mode), bench_setup, func, bench_teardown)
    ADD("auth", 0600, test_auth);
    ADD("url", 0600, test_url);
    ADD("too-large", 0640, test_too_large);
    ADD("reload", 0600, test_reload);
    ADD("screenshot", 0600, test_screenshot);
    ADD("disconnect-while-capturing", 0600, test_quit_while_capturing);
    ADD("bad-token-file", 0644, test_bad_token_file);
    return g_test_run();
}
