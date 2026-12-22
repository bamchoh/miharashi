/* miharashi - 管理 API */
#include "admin.h"

#include <libsoup/soup.h>
#include <string.h>

#include "config.h"
#include "options.h"
#include "recover.h"
#include "restrict.h"
#include "token.h"

#define MAX_BODY 4096
#define LISTEN_RETRY_SEC 10

typedef struct {
    WebKitWebView *web_view; /* 所有しない。この構造体は web_view と同じ寿命 */
    SoupServer *server;
    GSocketAddress *address;
    char *token;
    guint listen_timer;
    gboolean capturing;
} Admin;

static void admin_free(gpointer data)
{
    Admin *a = data;
    if (a->listen_timer)
        g_source_remove(a->listen_timer);
    soup_server_disconnect(a->server);
    g_object_unref(a->server);
    g_object_unref(a->address);
    g_free(a->token);
    g_free(a);
}

static void json_append(GString *out, const char *text)
{
    g_string_append_c(out, '"');
    for (; *text; text++) {
        guchar c = (guchar)*text;
        if (c == '"' || c == '\\')
            g_string_append_printf(out, "\\%c", c);
        else if (c < 0x20)
            g_string_append_printf(out, "\\u%04x", c);
        else
            g_string_append_c(out, (char)c);
    }
    g_string_append_c(out, '"');
}

static void respond(SoupServerMessage *msg, guint status, GString *json)
{
    g_string_append_c(json, '\n');
    soup_message_headers_replace(soup_server_message_get_response_headers(msg), "Cache-Control", "no-store");
    soup_server_message_set_status(msg, status, NULL);
    soup_server_message_set_response(msg, "application/json", SOUP_MEMORY_COPY, json->str, json->len);
    g_string_free(json, TRUE);
}

static void respond_error(SoupServerMessage *msg, guint status, const char *reason)
{
    GString *json = g_string_new("{\"error\":");
    json_append(json, reason);
    g_string_append_c(json, '}');
    respond(msg, status, json);
}

static void respond_status(Admin *a, SoupServerMessage *msg)
{
    const char *url = webkit_web_view_get_uri(a->web_view);
    GString *json = g_string_new("{\"version\":");
    json_append(json, MIHARASHI_VERSION);
    g_string_append(json, ",\"state\":");
    json_append(json, mh_recover_is_failing(a->web_view) ? "error" : "ok");
    g_string_append(json, ",\"url\":");
    json_append(json, url ? url : "");
    g_string_append(json, ",\"start_url\":");
    json_append(json, mh_recover_get_url(a->web_view));
    g_string_append_c(json, '}');
    respond(msg, 200, json);
}

static void on_chunk(SoupServerMessage *msg, GBytes *chunk, GByteArray *body)
{
    (void)msg;
    /* 上限を 1 バイト超えた所までで止め、超えたことだけわかるようにする。 */
    gsize size = MIN(g_bytes_get_size(chunk), MAX_BODY + 1 - body->len);
    g_byte_array_append(body, g_bytes_get_data(chunk, NULL), (guint)size);
}

/* 認証と大きさの確認。本文を受け取る前に呼ばれ、ここで状態を決めると本文は読まれない。 */
static void on_early(SoupServer *server, SoupServerMessage *msg, const char *path, GHashTable *query, gpointer data)
{
    (void)server, (void)path, (void)query;
    Admin *a = data;
    SoupMessageHeaders *headers = soup_server_message_get_request_headers(msg);
    if (!mh_token_matches(soup_message_headers_get_one(headers, "Authorization"), a->token)) {
        g_message("管理 API: 認証に失敗しました（%s）", soup_server_message_get_remote_host(msg));
        soup_message_headers_replace(soup_server_message_get_response_headers(msg), "WWW-Authenticate", "Bearer");
        respond_error(msg, 401, "トークンが正しくありません");
        return;
    }
    if (soup_message_headers_get_content_length(headers) > MAX_BODY) {
        respond_error(msg, 413, "本文が長すぎます");
        return;
    }
    /* 長さを名乗らない本文でもメモリを使い切らないように、自分で上限まで受け取る。 */
    GByteArray *body = g_byte_array_new();
    g_object_set_data_full(G_OBJECT(msg), "mh-body", body, (GDestroyNotify)g_byte_array_unref);
    soup_message_body_set_accumulate(soup_server_message_get_request_body(msg), FALSE);
    g_signal_connect(msg, "got-chunk", G_CALLBACK(on_chunk), body);
}

static void change_url(Admin *a, SoupServerMessage *msg)
{
    GByteArray *body = g_object_get_data(G_OBJECT(msg), "mh-body");
    if (body->len > MAX_BODY) {
        respond_error(msg, 413, "本文が長すぎます");
        return;
    }
    /* 本文が空だと data は NULL になる。 */
    if (body->len == 0 || !g_utf8_validate_len((const char *)body->data, body->len, NULL)) {
        respond_error(msg, 400, "本文には URL だけを書いてください");
        return;
    }
    g_autofree char *url = g_strndup((const char *)body->data, body->len);
    g_strstrip(url);
    g_autoptr(GError) error = NULL;
    if (!mh_url_is_acceptable(url, &error)) {
        respond_error(msg, 400, error->message);
        return;
    }
    if (!mh_restrict_allows(a->web_view, url)) {
        respond_error(msg, 403, "許可していないサイトです（設定の allowed_origins を確認してください）");
        return;
    }
    g_message("管理 API: URL を変更します: %s（%s）", url, soup_server_message_get_remote_host(msg));
    mh_recover_open(a->web_view, url);
    respond(msg, 200, g_string_new("{\"ok\":true}"));
}

typedef struct {
    SoupServerMessage *msg;
    GWeakRef web_view; /* 撮影中に終了することがある */
    gboolean finished; /* 相手が先に切断した */
    GInputStream *png;
} Capture;

static void on_capture_finished(SoupServerMessage *msg, Capture *c)
{
    (void)msg;
    c->finished = TRUE;
}

static void capture_done(Capture *c, GBytes *png, GError *error)
{
    g_autoptr(WebKitWebView) web_view = g_weak_ref_get(&c->web_view);
    if (web_view) {
        Admin *a = g_object_get_data(G_OBJECT(web_view), "mh-admin");
        if (a)
            a->capturing = FALSE;
    }
    g_signal_handlers_disconnect_by_data(c->msg, c);
    if (!c->finished) {
        if (png) {
            soup_message_headers_replace(soup_server_message_get_response_headers(c->msg), "Cache-Control", "no-store");
            soup_server_message_set_status(c->msg, 200, NULL);
            soup_server_message_set_response(c->msg, "image/png", SOUP_MEMORY_COPY,
                                             g_bytes_get_data(png, NULL), g_bytes_get_size(png));
        } else {
            g_warning("管理 API: 画面を撮れません: %s", error->message);
            respond_error(c->msg, 500, "画面を撮れません");
        }
        soup_server_message_unpause(c->msg);
    }
    g_weak_ref_clear(&c->web_view);
    g_clear_object(&c->png);
    g_object_unref(c->msg);
    g_free(c);
}

static void on_png_read(GObject *stream, GAsyncResult *result, gpointer data)
{
    g_autoptr(GError) error = NULL;
    gssize size = g_output_stream_splice_finish(G_OUTPUT_STREAM(stream), result, &error);
    g_autoptr(GBytes) png = size >= 0 ? g_memory_output_stream_steal_as_bytes(G_MEMORY_OUTPUT_STREAM(stream)) : NULL;
    capture_done(data, png, error);
}

static void on_png(GObject *image, GAsyncResult *result, gpointer data)
{
    Capture *c = data;
    g_autoptr(GError) error = NULL;
    c->png = g_loadable_icon_load_finish(G_LOADABLE_ICON(image), result, NULL, &error);
    if (!c->png) {
        capture_done(c, NULL, error);
        return;
    }
    g_autoptr(GOutputStream) memory = g_memory_output_stream_new_resizable();
    g_output_stream_splice_async(memory, c->png, G_OUTPUT_STREAM_SPLICE_CLOSE_TARGET, G_PRIORITY_DEFAULT,
                                 NULL, on_png_read, c);
}

static void on_snapshot(GObject *web_view, GAsyncResult *result, gpointer data)
{
    g_autoptr(GError) error = NULL;
    g_autoptr(WebKitImage) image = webkit_web_view_get_snapshot_finish(WEBKIT_WEB_VIEW(web_view), result, &error);
    if (!image) {
        capture_done(data, NULL, error);
        return;
    }
    /* PNG への変換は時間がかかるので、WebKit が別スレッドで行う。 */
    g_loadable_icon_load_async(G_LOADABLE_ICON(image), 0, NULL, on_png, data);
}

static void capture(Admin *a, SoupServerMessage *msg)
{
    if (a->capturing) {
        respond_error(msg, 503, "ほかの撮影が終わるまで待ってください");
        return;
    }
    a->capturing = TRUE;
    Capture *c = g_new0(Capture, 1);
    c->msg = g_object_ref(msg);
    g_weak_ref_init(&c->web_view, a->web_view);
    g_signal_connect(msg, "finished", G_CALLBACK(on_capture_finished), c);
    soup_server_message_pause(msg);
    webkit_web_view_get_snapshot(a->web_view, WEBKIT_SNAPSHOT_REGION_VISIBLE, WEBKIT_SNAPSHOT_OPTIONS_NONE,
                                 NULL, on_snapshot, c);
}

static void on_request(SoupServer *server, SoupServerMessage *msg, const char *path, GHashTable *query, gpointer data)
{
    (void)server, (void)query;
    Admin *a = data;
    if (!g_object_get_data(G_OBJECT(msg), "mh-body")) { /* 念のため: 認証を通っていない */
        respond_error(msg, 401, "トークンが正しくありません");
        return;
    }
    static const struct { const char *path, *method; } routes[] = {
        { "/api/status", "GET" }, { "/api/screenshot", "GET" }, { "/api/reload", "POST" }, { "/api/url", "POST" },
    };
    int route = -1;
    for (int i = 0; i < (int)G_N_ELEMENTS(routes); i++) {
        if (strcmp(path, routes[i].path) == 0)
            route = i;
    }
    if (route < 0) {
        respond_error(msg, 404, "その機能はありません");
        return;
    }
    if (strcmp(soup_server_message_get_method(msg), routes[route].method) != 0) {
        soup_message_headers_replace(soup_server_message_get_response_headers(msg), "Allow", routes[route].method);
        respond_error(msg, 405, "メソッドが違います");
        return;
    }
    switch (route) {
    case 0:
        respond_status(a, msg);
        break;
    case 1:
        capture(a, msg);
        break;
    case 2:
        g_message("管理 API: 読み込み直します（%s）", soup_server_message_get_remote_host(msg));
        mh_recover_reload(a->web_view);
        respond(msg, 200, g_string_new("{\"ok\":true}"));
        break;
    default:
        change_url(a, msg);
    }
}

static gboolean try_listen(gpointer data)
{
    Admin *a = data;
    g_autoptr(GError) error = NULL;
    g_autofree char *address = g_socket_connectable_to_string(G_SOCKET_CONNECTABLE(a->address));
    if (soup_server_listen(a->server, a->address, 0, &error)) {
        g_message("管理 API を始めました: %s", address);
        a->listen_timer = 0;
        return G_SOURCE_REMOVE;
    }
    /* 起動直後で、まだ IP アドレスが割り当てられていないことがある。 */
    g_message("管理 API を始められません: %s（%d 秒後に再試行します）", error->message, LISTEN_RETRY_SEC);
    if (!a->listen_timer)
        a->listen_timer = g_timeout_add_seconds(LISTEN_RETRY_SEC, try_listen, a);
    return G_SOURCE_CONTINUE;
}

gboolean mh_admin_start(WebKitWebView *web_view, const MhSettings *settings)
{
    if (!settings->admin_listen)
        return FALSE;
    g_autoptr(GError) error = NULL;
    char *token = mh_token_read(settings->admin_token_file, &error);
    if (!token) {
        g_warning("管理 API を使いません。トークンのファイルに問題があります: %s", error->message);
        return FALSE;
    }
    Admin *a = g_new0(Admin, 1);
    a->web_view = web_view;
    a->token = token;
    a->address = mh_settings_parse_listen(settings->admin_listen);
    a->server = soup_server_new("server-header", "miharashi", NULL);
    soup_server_add_early_handler(a->server, NULL, on_early, a, NULL);
    soup_server_add_handler(a->server, NULL, on_request, a, NULL);
    g_object_set_data_full(G_OBJECT(web_view), "mh-admin", a, admin_free);
    try_listen(a);
    return TRUE;
}
