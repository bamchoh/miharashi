/* miharashi - 内蔵キーパッド（keypad.js をページに組み込む） */
#pragma once

#include <wpe/webkit.h>

#include "settings.h"

G_BEGIN_DECLS

/* mode に応じてキーパッドを組み込む。OFF なら何もしない。
 * ページを読み込む前に呼ぶ。 */
void mh_keypad_install(WebKitWebView *web_view, MhKeypadMode mode);

G_END_DECLS
