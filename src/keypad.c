/* miharashi - 内蔵キーパッド */
#include "keypad.h"

#include "keypad-js.h" /* tools/embed.py が keypad.js から作る */

void mh_keypad_install(WebKitWebView *web_view, MhKeypadMode mode)
{
    if (mode == MH_KEYPAD_OFF)
        return;

    g_autofree char *source = g_strdup_printf(
        "const MH_MODE = \"%s\";\n%s",
        mode == MH_KEYPAD_ALWAYS ? "always" : "auto", (const char *)keypad_js);
    /* 別のスクリプト空間で動かし、HMI の JavaScript と変数を共有しない。 */
    WebKitUserScript *script = webkit_user_script_new_for_world(
        source, WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES,
        WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, "miharashi", NULL, NULL);
    webkit_user_content_manager_add_script(
        webkit_web_view_get_user_content_manager(web_view), script);
    webkit_user_script_unref(script);
}
