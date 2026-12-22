/* miharashi - WPEPlatform API の薄いラッパー
 *
 * WPE のバージョンを上げるときの API 変更に備えて、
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

/* 利用者がマウス、キーボード、タッチを使うたびに callback を呼ぶ（web_view の破棄まで）。 */
void mh_platform_watch_input(WebKitWebView *web_view, void (*callback)(gpointer), gpointer user_data);

/* 次のフレームが画面に出たら、一度だけ callback を呼ぶ（その前に web_view が破棄されたら呼ばない）。 */
void mh_platform_on_next_frame(WebKitWebView *web_view, void (*callback)(void));

G_END_DECLS
