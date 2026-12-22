/* miharashi - 自己復旧（エラー画面と再試行、ページの異常検知、無操作で最初の画面へ戻る） */
#pragma once

#include <wpe/webkit.h>

#include "settings.h"

G_BEGIN_DECLS

/* start_url を読み込み、表示し続ける。以後の監視は web_view が破棄されるまで続く。
 * ほかの組み込み（制限、キーパッド）を済ませてから、最後に呼ぶ。 */
void mh_recover_start(WebKitWebView *web_view, const char *start_url, const MhSettings *settings);

/* 以後の「最初の画面」を url に変えて開く。miharashi を再起動すると元に戻る。 */
void mh_recover_open(WebKitWebView *web_view, const char *url);

/* 表示中のページを読み込み直す。エラー画面なら、すぐに再試行する。 */
void mh_recover_reload(WebKitWebView *web_view);

const char *mh_recover_get_url(WebKitWebView *web_view);
gboolean mh_recover_is_failing(WebKitWebView *web_view);

G_END_DECLS
