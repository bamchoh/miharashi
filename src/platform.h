/* miharashi - WPEPlatform API の薄いラッパー
 *
 * WPEPlatform は WPE 2.54 で安定版になるまで API が変わる可能性がある。
 * wpe_* の呼び出しはこのファイルに閉じ込め、ほかのモジュールからは
 * ここの関数だけを使う。
 */
#pragma once

#include <glib.h>
#include <wpe/webkit.h>

#include "options.h"

G_BEGIN_DECLS

/* WebView を作る前に呼ぶ。表示バックエンドを選ぶ（AUTO なら何もしない）。 */
void mh_platform_select_display(MhDisplayKind kind);

/* WebView の表示先（WPEView / WPEToplevel）を整える。
 * fullscreen が TRUE なら全画面にする。
 * on_closed は、ディスプレイが切断されたかビューが閉じられたときに呼ばれる。
 * 表示先が取れなければ FALSE と error を返す。 */
gboolean mh_platform_setup_view(WebKitWebView *web_view,
                                gboolean fullscreen,
                                GCallback on_closed,
                                gpointer user_data,
                                GError **error);

G_END_DECLS
