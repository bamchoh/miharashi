/* watchdog.c の単体テスト（WPE なしで動く） */
#include <gio/gio.h>
#include <gio/gunixsocketaddress.h>
#include <glib/gstdio.h>
#include <unistd.h>

#include "watchdog.h"

static void set_env(const char *usec, const char *pid, const char *path)
{
    const char *const names[] = { "WATCHDOG_USEC", "WATCHDOG_PID", "NOTIFY_SOCKET" };
    const char *const values[] = { usec, pid, path };
    for (int i = 0; i < 3; i++) {
        if (values[i])
            g_setenv(names[i], values[i], TRUE);
        else
            g_unsetenv(names[i]);
    }
}

static void test_disabled(void)
{
    set_env(NULL, NULL, NULL);
    g_assert_cmpuint(mh_watchdog_start(), ==, 0);
    set_env("30000000", NULL, NULL);
    g_assert_cmpuint(mh_watchdog_start(), ==, 0);
    set_env("abc", NULL, "/tmp/x");
    g_assert_cmpuint(mh_watchdog_start(), ==, 0);
    set_env("30000000", "1", "/tmp/x"); /* ほかのプロセスあて */
    g_assert_cmpuint(mh_watchdog_start(), ==, 0);
}

static void receive(GSocket *socket)
{
    char buffer[64] = { 0 };
    g_autoptr(GError) error = NULL;
    g_assert_cmpint(g_socket_receive(socket, buffer, sizeof(buffer) - 1, NULL, &error), >, 0);
    g_assert_no_error(error);
    g_assert_cmpstr(buffer, ==, "WATCHDOG=1");
}

static void test_notifies(void)
{
    g_autofree char *dir = g_dir_make_tmp("miharashi-XXXXXX", NULL);
    g_autofree char *path = g_build_filename(dir, "notify", NULL);
    g_autofree char *pid = g_strdup_printf("%d", getpid());
    g_autoptr(GSocketAddress) address = g_unix_socket_address_new(path);
    g_autoptr(GSocket) server = g_socket_new(G_SOCKET_FAMILY_UNIX, G_SOCKET_TYPE_DATAGRAM, 0, NULL);
    g_assert_true(g_socket_bind(server, address, FALSE, NULL));
    g_socket_set_timeout(server, 3);

    set_env("3000000", pid, path);
    g_assert_cmpuint(mh_watchdog_start(), ==, 1);
    receive(server); /* すぐに 1 回 */
    /* その後も続けて届く。秒単位のタイマーはずれるので、時間を決めずに待つ */
    for (int i = 0; i < 2; i++) {
        gint64 limit = g_get_monotonic_time() + 10 * G_USEC_PER_SEC;
        while (!g_socket_condition_check(server, G_IO_IN) && g_get_monotonic_time() < limit) {
            g_main_context_iteration(NULL, FALSE);
            g_usleep(20000);
        }
        receive(server);
    }
    g_unlink(path);
    g_rmdir(dir);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/watchdog/disabled", test_disabled);
    g_test_add_func("/watchdog/notifies", test_notifies);
    return g_test_run();
}
