/* miharashi - シェル: WebView を 1 つ作り、指定 URL を表示し続ける */
#pragma once

#include <glib.h>

#include "options.h"
#include "settings.h"

G_BEGIN_DECLS

typedef struct _MhShell MhShell;

/* WebView を作って url の読み込みを始める。
 * ディスプレイ切断やビューのクローズで loop を止める。 */
MhShell *mh_shell_new(const char *url, const MhOptions *options, const MhSettings *settings,
                      GMainLoop *loop, GError **error);
void mh_shell_free(MhShell *shell);

G_DEFINE_AUTOPTR_CLEANUP_FUNC(MhShell, mh_shell_free)

G_END_DECLS
