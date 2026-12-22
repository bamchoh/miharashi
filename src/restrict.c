/* miharashi - キオスクとしての制限 */
#include "restrict.h"

#include "origin.h"

typedef struct {
    char *start_url;
    GStrv allowed;
} Policy;

static void policy_free(gpointer data)
{
    Policy *policy = data;
    g_free(policy->start_url);
    g_strfreev(policy->allowed);
    g_free(policy);
}

static gboolean on_decide_policy(WebKitWebView *web_view, WebKitPolicyDecision *decision,
                                 WebKitPolicyDecisionType type, Policy *policy)
{
    if (type == WEBKIT_POLICY_DECISION_TYPE_RESPONSE)
        return FALSE;

    WebKitNavigationAction *action = webkit_navigation_policy_decision_get_navigation_action(
        WEBKIT_NAVIGATION_POLICY_DECISION(decision));
    WebKitURIRequest *request = webkit_navigation_action_get_request(action);
    const char *uri = webkit_uri_request_get_uri(request);

    if (!mh_origin_is_allowed(uri, policy->start_url, (const char *const *)policy->allowed)) {
        g_message("許可していないサイトへの移動を止めました: %s", uri);
        webkit_policy_decision_ignore(decision);
        return TRUE;
    }
    if (type == WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION) {
        /* ウィンドウは 1 つだけなので、target=_blank などは同じ画面で開く。 */
        webkit_policy_decision_ignore(decision);
        webkit_web_view_load_request(web_view, request);
        return TRUE;
    }
    webkit_policy_decision_use(decision);
    return TRUE;
}

static gboolean on_context_menu(void)
{
    return TRUE; /* 出さない。ページの contextmenu イベントはそのまま届く */
}

void mh_restrict_install(WebKitWebView *web_view, const char *start_url, const MhSettings *settings)
{
    Policy *policy = g_new0(Policy, 1);
    policy->start_url = g_strdup(start_url);
    policy->allowed = g_strdupv(settings->allowed_origins);
    g_object_set_data_full(G_OBJECT(web_view), "mh-policy", policy, policy_free);
    g_signal_connect(web_view, "decide-policy", G_CALLBACK(on_decide_policy), policy);
    g_signal_connect(web_view, "context-menu", G_CALLBACK(on_context_menu), NULL);

    webkit_web_view_set_zoom_level(web_view, settings->zoom);

    g_autoptr(GString) css = g_string_new(NULL);
    if (!settings->text_selection) {
        /* 入力欄の中は、値を直すために選択できるままにする。 */
        g_string_append(css, "*:not(input, textarea, [contenteditable], [contenteditable] *)"
                             "{ -webkit-user-select: none !important; user-select: none !important; }\n");
    }
    if (settings->hide_cursor)
        g_string_append(css, "* { cursor: none !important; }\n");
    if (css->len) {
        WebKitUserStyleSheet *sheet = webkit_user_style_sheet_new(
            css->str, WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES, WEBKIT_USER_STYLE_LEVEL_USER, NULL, NULL);
        webkit_user_content_manager_add_style_sheet(
            webkit_web_view_get_user_content_manager(web_view), sheet);
        webkit_user_style_sheet_unref(sheet);
    }
}

gboolean mh_restrict_allows(WebKitWebView *web_view, const char *url)
{
    Policy *policy = g_object_get_data(G_OBJECT(web_view), "mh-policy");
    return mh_origin_is_allowed(url, policy->start_url, (const char *const *)policy->allowed);
}

WebKitWebsitePolicies *mh_restrict_policies_new(void)
{
    return webkit_website_policies_new_with_policies("autoplay", WEBKIT_AUTOPLAY_ALLOW, NULL);
}
