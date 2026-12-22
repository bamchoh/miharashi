/* miharashi - systemd への生存通知（miharashi 自身が固まったときに再起動させる） */
#pragma once

#include <glib.h>

G_BEGIN_DECLS

/* systemd の WatchdogSec= が有効なら、メインループが動いている間だけ通知を送り続ける。
 * 有効でなければ何もしない。通知の間隔（秒）を返す（無効なら 0）。 */
guint mh_watchdog_start(void);

G_END_DECLS
