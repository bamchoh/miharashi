/* miharashi - 管理 API のトークン（WPE に依存しない） */
#pragma once

#include <glib.h>

G_BEGIN_DECLS

#define MH_TOKEN_MIN_LENGTH 32

/* path からトークンを読む（前後の空白は除く）。ほかの利用者が読める、所有者以外が書き込める、
 * 短すぎるなど、安全でなければ NULL と error を返す。 */
char *mh_token_read(const char *path, GError **error);

/* HTTP の Authorization ヘッダーが「Bearer <token>」か。header は NULL でもよい。
 * どこまで合っていたかが応答時間に現れないように比べる。 */
gboolean mh_token_matches(const char *header, const char *token);

G_END_DECLS
