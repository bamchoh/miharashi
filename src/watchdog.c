/* miharashi - systemd への生存通知 */
#include "watchdog.h"

#include <gio/gio.h>
#include <gio/gunixsocketaddress.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    GSocket *socket;
    GSocketAddress *address;
} Notifier;

static gboolean notify(gpointer data)
{
    Notifier *n = data;
    static const char message[] = "WATCHDOG=1";
    g_autoptr(GError) error = NULL;
    if (g_socket_send_to(n->socket, n->address, message, strlen(message), NULL, &error) < 0)
        g_warning("systemd に通知できません: %s", error->message);
    return G_SOURCE_CONTINUE;
}

guint mh_watchdog_start(void)
{
    const char *usec_text = g_getenv("WATCHDOG_USEC");
    const char *pid_text = g_getenv("WATCHDOG_PID");
    const char *path = g_getenv("NOTIFY_SOCKET");
    guint64 usec = 0, pid = 0;
    if (!usec_text || !path || !g_ascii_string_to_unsigned(usec_text, 10, 1, G_MAXINT64, &usec, NULL))
        return 0;
    if (pid_text && (!g_ascii_string_to_unsigned(pid_text, 10, 1, G_MAXINT, &pid, NULL) || pid != (guint64)getpid()))
        return 0; /* 親プロセスあての設定 */
    if ((path[0] != '/' && path[0] != '@') || !path[1])
        return 0;

    g_autoptr(GError) error = NULL;
    g_autoptr(GSocket) socket = g_socket_new(G_SOCKET_FAMILY_UNIX, G_SOCKET_TYPE_DATAGRAM,
                                             G_SOCKET_PROTOCOL_DEFAULT, &error);
    if (!socket) {
        g_warning("systemd に通知できません: %s", error->message);
        return 0;
    }
    g_socket_set_blocking(socket, FALSE);
    Notifier *n = g_new0(Notifier, 1); /* プロセスの終了まで使う */
    n->socket = g_steal_pointer(&socket);
    n->address = path[0] == '@'
        ? g_unix_socket_address_new_with_type(path + 1, -1, G_UNIX_SOCKET_ADDRESS_ABSTRACT)
        : g_unix_socket_address_new(path);

    guint interval = MAX(1, usec / G_USEC_PER_SEC / 3); /* 期限の 3 分の 1 ごと */
    notify(n);
    g_timeout_add_seconds(interval, notify, n);
    return interval;
}
