/* miharashi - 表示を許可するオリジンの判定（WPE に依存しない） */
#pragma once

#include <glib.h>

G_BEGIN_DECLS

/* URL を「scheme://host[:port]」にそろえる。既定のポートは省く。
 * file は「file://」。http / https / file 以外と、解釈できないものは NULL。 */
char *mh_origin_from_url(const char *url);

/* 設定に書けるオリジンか調べ、そろえた形で返す。パスなどが付いていれば NULL。
 * "*" は「すべて許可」としてそのまま返す。 */
char *mh_origin_parse(const char *text);

/* url へ移ってよいか。最初に開く start_url と同じオリジンは常に許可する。
 * allowed は mh_origin_parse() でそろえた一覧（NULL 可）。 */
gboolean mh_origin_is_allowed(const char *url, const char *start_url, const char *const *allowed);

G_END_DECLS
