/* miharashi - キオスクとしての制限（遷移先、メニュー、文字の選択、カーソル） */
#pragma once

#include <wpe/webkit.h>

#include "settings.h"

G_BEGIN_DECLS

/* 設定に応じた制限を組み込む。ページを読み込む前に呼ぶ。 */
void mh_restrict_install(WebKitWebView *web_view, const char *start_url, const MhSettings *settings);

/* 設定に照らして、url へ移ってよいか。 */
gboolean mh_restrict_allows(WebKitWebView *web_view, const char *url);

/* WebView を作るときに "website-policies" へ渡す。操作がなくても音を鳴らせるようにする。 */
WebKitWebsitePolicies *mh_restrict_policies_new(void);

G_END_DECLS
