/* miharashi - 管理 API のトークン */
#include "token.h"

#include <errno.h>
#include <fcntl.h>
#include <gio/gio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char *read_checked(int fd, const char *path, GError **error)
{
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_REGULAR_FILE, "通常のファイルではありません: %s", path);
        return NULL;
    }
    if (st.st_mode & (S_IRWXO | S_IWGRP)) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED,
                    "ほかの利用者が読み書きできます。chmod 640 %s を実行してください", path);
        return NULL;
    }
    char buffer[1024];
    ssize_t length = read(fd, buffer, sizeof(buffer) - 1);
    if (length < 0 || length == sizeof(buffer) - 1) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "読めないか、長すぎます: %s", path);
        return NULL;
    }
    buffer[length] = '\0';
    g_strstrip(buffer);
    gsize used = strlen(buffer);
    for (gsize i = 0; i < used; i++) {
        if (!g_ascii_isgraph(buffer[i]))
            used = 0;
    }
    if (used < MH_TOKEN_MIN_LENGTH) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                    "空白を含まない %d 文字以上の英数字と記号にしてください: %s", MH_TOKEN_MIN_LENGTH, path);
        return NULL;
    }
    return g_strdup(buffer);
}

char *mh_token_read(const char *path, GError **error)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0) {
        int saved = errno;
        g_set_error(error, G_IO_ERROR, g_io_error_from_errno(saved), "開けません: %s (%s)", path, g_strerror(saved));
        return NULL;
    }
    char *token = read_checked(fd, path, error);
    close(fd);
    return token;
}

gboolean mh_token_matches(const char *header, const char *token)
{
    if (!header || g_ascii_strncasecmp(header, "Bearer ", 7) != 0)
        return FALSE;
    /* 長さも内容も、ハッシュ同士を最後まで比べることで隠す。 */
    g_autofree char *a = g_compute_checksum_for_string(G_CHECKSUM_SHA256, header + 7, -1);
    g_autofree char *b = g_compute_checksum_for_string(G_CHECKSUM_SHA256, token, -1);
    guint different = 0;
    for (gsize i = 0; i < 64; i++)
        different |= (guchar)a[i] ^ (guchar)b[i];
    return different == 0;
}
