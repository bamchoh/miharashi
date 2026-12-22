/* miharashi - 管理 API（HTTP） */
#pragma once

#include <wpe/webkit.h>

#include "settings.h"

G_BEGIN_DECLS

/* 設定に [admin] があれば API を始める。mh_recover_start() の後に呼ぶ。
 * トークンに問題があれば警告を出し、API なしで画面の表示を続ける。
 * web_view が破棄されると止まる。始めたら TRUE。 */
gboolean mh_admin_start(WebKitWebView *web_view, const MhSettings *settings);

G_END_DECLS
