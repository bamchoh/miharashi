/* miharashi - 自己復旧 */
#include "recover.h"

#include "platform.h"

#define PING_INTERVAL_SEC 5
#define BOOT_SEC 60      /* 起動からこの時間は、一度も表示できていなければ短い間隔で再試行する */
#define BOOT_RETRY_SEC 2
#define CRASH_LOOP_SEC 60 /* この時間内に続けて落ちたら、すぐには開き直さない */

typedef struct {
    WebKitWebView *web_view; /* 所有しない。この構造体は web_view と同じ寿命 */
    char *start_url;
    guint retry_sec, idle_sec, response_sec;

    gint64 started;
    gboolean displayed;     /* 一度でもページを表示できた */
    gboolean error_loading; /* エラー画面を読み込み中 */
    gboolean error_shown;   /* エラー画面を表示中 */
    gint64 last_crash;
    gint64 ping_sent;       /* 応答を待っている確認の送信時刻。待っていなければ 0 */

    guint retry_timer, load_timer, idle_timer, ping_timer;
    GCancellable *cancellable;
} Recover;

static void fail(Recover *r, const char *reason);

static void clear_timer(guint *timer)
{
    if (*timer)
        g_source_remove(*timer);
    *timer = 0;
}

static void recover_free(gpointer data)
{
    Recover *r = data;
    clear_timer(&r->retry_timer);
    clear_timer(&r->load_timer);
    clear_timer(&r->idle_timer);
    clear_timer(&r->ping_timer);
    g_cancellable_cancel(r->cancellable);
    g_object_unref(r->cancellable);
    g_free(r->start_url);
    g_free(r);
}

static void load_start(Recover *r)
{
    clear_timer(&r->retry_timer);
    webkit_web_view_load_uri(r->web_view, r->start_url);
}

static gboolean on_retry(gpointer data)
{
    Recover *r = data;
    r->retry_timer = 0;
    load_start(r);
    return G_SOURCE_REMOVE;
}

static void show_error(Recover *r, const char *reason)
{
    if (r->error_shown || r->error_loading)
        return; /* 再試行のたびに描き直して、ちらつくのを防ぐ */
    g_autofree char *html = g_markup_printf_escaped(
        "<!doctype html><html lang=\"ja\"><meta charset=\"utf-8\"><title>miharashi</title><style>"
        "html{height:100%%;background:#14181d;color:#e8ecf1;font:22px system-ui,sans-serif}"
        "body{min-height:100%%;margin:0;display:flex;flex-direction:column;align-items:center;"
        "justify-content:center;gap:20px;text-align:center}"
        "h1{font-size:34px;margin:0}p{margin:0;max-width:90vw;overflow-wrap:anywhere}"
        ".sub{color:#9aa7b5;font-size:17px}"
        "</style><body id=\"miharashi-error\"><h1>画面を表示できません</h1>"
        "<p>自動で接続し直しています。そのままお待ちください。</p>"
        "<p class=\"sub\">%s<br>%s</p></body></html>",
        r->start_url, reason);
    r->error_loading = TRUE;
    webkit_web_view_load_alternate_html(r->web_view, html, r->start_url, NULL);
}

static void fail(Recover *r, const char *reason)
{
    /* 電源を入れた直後は、ネットワークや HMI の準備がまだのことが多い。 */
    gboolean booting = !r->displayed && g_get_monotonic_time() - r->started < BOOT_SEC * G_USEC_PER_SEC;
    guint wait = booting ? MIN(BOOT_RETRY_SEC, r->retry_sec) : r->retry_sec;
    g_message("画面を表示できません: %s（%u 秒後に再試行します）", reason, wait);
    clear_timer(&r->load_timer);
    show_error(r, reason);
    if (!r->retry_timer)
        r->retry_timer = g_timeout_add_seconds(wait, on_retry, r);
}

static gboolean on_load_timeout(gpointer data)
{
    Recover *r = data;
    r->load_timer = 0;
    webkit_web_view_stop_loading(r->web_view);
    fail(r, "サーバーが応答しません");
    return G_SOURCE_REMOVE;
}

static void on_first_frame(void)
{
    g_message("最初の画面を表示しました");
}

static void on_load_changed(WebKitWebView *web_view, WebKitLoadEvent event, Recover *r)
{
    (void)web_view;
    switch (event) {
    case WEBKIT_LOAD_STARTED:
        clear_timer(&r->load_timer);
        if (!r->error_loading && r->response_sec)
            r->load_timer = g_timeout_add_seconds(r->response_sec, on_load_timeout, r);
        break;
    case WEBKIT_LOAD_COMMITTED:
        clear_timer(&r->load_timer);
        if (r->error_loading) {
            r->error_loading = FALSE;
            r->error_shown = TRUE;
            break;
        }
        clear_timer(&r->retry_timer);
        if (r->error_shown)
            g_message("表示を再開しました");
        r->error_shown = FALSE;
        break;
    case WEBKIT_LOAD_FINISHED:
        /* 失敗した読み込みやエラー画面でも FINISHED は来る。 */
        if (r->displayed || r->error_shown || r->error_loading || r->retry_timer)
            break;
        r->displayed = TRUE;
        mh_platform_on_next_frame(r->web_view, on_first_frame);
        break;
    default:
        break;
    }
}

static gboolean on_load_failed(WebKitWebView *web_view, WebKitLoadEvent event,
                               const char *uri, GError *error, Recover *r)
{
    (void)web_view;
    /* 別の読み込みに置き換わったとき、許可していないサイトへの移動を止めたとき、
     * 5xx を受けて自分で止めたとき。 */
    if (g_error_matches(error, WEBKIT_NETWORK_ERROR, WEBKIT_NETWORK_ERROR_CANCELLED)
        || g_error_matches(error, WEBKIT_POLICY_ERROR, WEBKIT_POLICY_ERROR_FRAME_LOAD_INTERRUPTED_BY_POLICY_CHANGE)) {
        if (!r->error_loading)
            clear_timer(&r->load_timer);
        return TRUE;
    }
    g_message("読み込みに失敗しました: %s", uri);
    /* 途中まで表示できた後に切れた場合は、残った中身を消してエラー画面にする。 */
    if (event != WEBKIT_LOAD_STARTED && event != WEBKIT_LOAD_REDIRECTED)
        r->error_shown = FALSE;
    fail(r, error->message);
    return TRUE;
}

/* 中継サーバーだけが動いていて HMI が起動していないときなどの 5xx も、つながらないのと同じに扱う。 */
static gboolean on_decide_policy(WebKitWebView *web_view, WebKitPolicyDecision *decision,
                                 WebKitPolicyDecisionType type, Recover *r)
{
    (void)web_view;
    if (type != WEBKIT_POLICY_DECISION_TYPE_RESPONSE)
        return FALSE;
    WebKitResponsePolicyDecision *response = WEBKIT_RESPONSE_POLICY_DECISION(decision);
    if (!webkit_response_policy_decision_is_main_frame_main_resource(response))
        return FALSE;
    guint status = webkit_uri_response_get_status_code(webkit_response_policy_decision_get_response(response));
    if (status < 500)
        return FALSE;
    webkit_policy_decision_ignore(decision);
    g_autofree char *reason = g_strdup_printf("サーバーがエラーを返しました（HTTP %u）", status);
    fail(r, reason);
    return TRUE;
}

static void on_terminated(WebKitWebView *web_view, WebKitWebProcessTerminationReason reason, Recover *r)
{
    (void)web_view;
    gint64 now = g_get_monotonic_time();
    gboolean repeated = r->last_crash && now - r->last_crash < CRASH_LOOP_SEC * G_USEC_PER_SEC;
    r->last_crash = now;
    r->ping_sent = 0;
    r->error_loading = r->error_shown = FALSE;
    clear_timer(&r->load_timer);
    g_warning("ページのプロセスが終了しました（%s）",
              reason == WEBKIT_WEB_PROCESS_EXCEEDED_MEMORY_LIMIT ? "メモリの上限超過"
              : reason == WEBKIT_WEB_PROCESS_TERMINATED_BY_API ? "応答がないため停止" : "異常終了");
    if (repeated)
        fail(r, "ページが繰り返し停止しました");
    else
        load_start(r);
}

static void on_ping_done(GObject *object, GAsyncResult *result, gpointer data)
{
    g_autoptr(GError) error = NULL;
    g_autoptr(JSCValue) value =
        webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(object), result, &error);
    if (g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
        return; /* 破棄された後。data は使えない */
    ((Recover *)data)->ping_sent = 0; /* 失敗でも、返事が来れば動いている */
}

static gboolean on_ping(gpointer data)
{
    Recover *r = data;
    gint64 now = g_get_monotonic_time();
    if (!r->ping_sent) {
        r->ping_sent = now;
        webkit_web_view_evaluate_javascript(r->web_view, "1", -1, "miharashi", NULL,
                                            r->cancellable, on_ping_done, r);
    } else if (now - r->ping_sent >= r->response_sec * G_USEC_PER_SEC) {
        r->ping_sent = 0;
        webkit_web_view_terminate_web_process(r->web_view); /* on_terminated() で開き直す */
    }
    return G_SOURCE_CONTINUE;
}

static gboolean on_idle(gpointer data)
{
    Recover *r = data;
    r->idle_timer = 0;
    if (!r->error_shown && g_strcmp0(webkit_web_view_get_uri(r->web_view), r->start_url) != 0) {
        g_message("操作がないため、最初の画面に戻ります");
        load_start(r);
    }
    return G_SOURCE_REMOVE;
}

/* 操作されたときだけ数え始めるので、戻った後に何度も読み込み直すことはない。 */
static void on_input(gpointer data)
{
    Recover *r = data;
    clear_timer(&r->idle_timer);
    r->idle_timer = g_timeout_add_seconds(r->idle_sec, on_idle, r);
}

/* 「http://a」と「http://a/」を同じとみなせるように、WebKit と同じ形にそろえる。 */
static char *normalize(const char *url)
{
    g_autoptr(GUri) uri = g_uri_parse(url, G_URI_FLAGS_ENCODED | G_URI_FLAGS_SCHEME_NORMALIZE, NULL);
    return uri ? g_uri_to_string(uri) : g_strdup(url);
}

static Recover *recover_of(WebKitWebView *web_view)
{
    return g_object_get_data(G_OBJECT(web_view), "mh-recover");
}

void mh_recover_open(WebKitWebView *web_view, const char *url)
{
    Recover *r = recover_of(web_view);
    g_free(r->start_url);
    r->start_url = normalize(url);
    load_start(r);
}

void mh_recover_reload(WebKitWebView *web_view)
{
    Recover *r = recover_of(web_view);
    if (mh_recover_is_failing(web_view))
        load_start(r);
    else
        webkit_web_view_reload_bypass_cache(web_view);
}

const char *mh_recover_get_url(WebKitWebView *web_view)
{
    return recover_of(web_view)->start_url;
}

gboolean mh_recover_is_failing(WebKitWebView *web_view)
{
    Recover *r = recover_of(web_view);
    return r->error_shown || r->error_loading;
}

void mh_recover_start(WebKitWebView *web_view, const char *start_url, const MhSettings *settings)
{
    Recover *r = g_new0(Recover, 1);
    r->web_view = web_view;
    r->started = g_get_monotonic_time();
    r->start_url = normalize(start_url);
    r->retry_sec = settings->retry_interval_sec;
    r->idle_sec = settings->idle_timeout_sec;
    r->response_sec = settings->response_timeout_sec;
    r->cancellable = g_cancellable_new();
    g_object_set_data_full(G_OBJECT(web_view), "mh-recover", r, recover_free);

    g_signal_connect(web_view, "load-changed", G_CALLBACK(on_load_changed), r);
    g_signal_connect(web_view, "load-failed", G_CALLBACK(on_load_failed), r);
    g_signal_connect(web_view, "decide-policy", G_CALLBACK(on_decide_policy), r);
    g_signal_connect(web_view, "web-process-terminated", G_CALLBACK(on_terminated), r);
    if (r->idle_sec)
        mh_platform_watch_input(web_view, on_input, r);
    if (r->response_sec)
        r->ping_timer = g_timeout_add_seconds(MIN(PING_INTERVAL_SEC, r->response_sec), on_ping, r);

    load_start(r);
}
