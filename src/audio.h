/* miharashi - 音声の出力先（WPE に依存しない） */
#pragma once

#include <glib.h>

#include "settings.h"

G_BEGIN_DECLS

/* 出力先に対応する ALSA のカード名を返す。見つからなければ NULL。
 * HDMI が 2 つあるときは、モニターがつながっている方を選ぶ。
 * sound_dir は /proc/asound、drm_dir は /sys/class/drm（テストで差し替える）。 */
char *mh_audio_find_card(MhAudioOutput output, const char *sound_dir, const char *drm_dir);

/* 設定の出力先を、これから起動する WebKit のプロセスに伝える。WebView を作る前に呼ぶ。 */
void mh_audio_setup(MhAudioOutput output);

G_END_DECLS
