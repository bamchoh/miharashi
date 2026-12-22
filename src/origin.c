/* miharashi - 表示を許可するオリジンの判定 */
#include "origin.h"

#include <string.h>

char *mh_origin_from_url(const char *url)
{
    g_autoptr(GUri) uri = g_uri_parse(url, G_URI_FLAGS_SCHEME_NORMALIZE | G_URI_FLAGS_PARSE_RELAXED, NULL);
    if (!uri)
        return NULL;
    const char *scheme = g_uri_get_scheme(uri);
    if (strcmp(scheme, "file") == 0)
        return g_strdup("file://");
    if (strcmp(scheme, "http") != 0 && strcmp(scheme, "https") != 0)
        return NULL;

    const char *host = g_uri_get_host(uri);
    if (!host || !*host)
        return NULL;
    g_autofree char *lower = g_ascii_strdown(host, -1);
    const char *open = strchr(lower, ':') ? "[" : "", *close = *open ? "]" : "";
    int port = g_uri_get_port(uri);
    if (port == -1 || port == (strcmp(scheme, "http") == 0 ? 80 : 443))
        return g_strdup_printf("%s://%s%s%s", scheme, open, lower, close);
    return g_strdup_printf("%s://%s%s%s:%d", scheme, open, lower, close, port);
}

char *mh_origin_parse(const char *text)
{
    if (strcmp(text, "*") == 0)
        return g_strdup(text);
    g_autoptr(GUri) uri = g_uri_parse(text, G_URI_FLAGS_HAS_PASSWORD, NULL);
    if (!uri || g_uri_get_user(uri) || g_uri_get_query(uri) || g_uri_get_fragment(uri))
        return NULL;
    const char *path = g_uri_get_path(uri);
    if (*path && strcmp(path, "/") != 0)
        return NULL;
    return mh_origin_from_url(text);
}

gboolean mh_origin_is_allowed(const char *url, const char *start_url, const char *const *allowed)
{
    /* ページ自身が作る中身で、外のサイトは開かない。 */
    if (g_ascii_strncasecmp(url, "about:", 6) == 0 || g_ascii_strncasecmp(url, "data:", 5) == 0)
        return TRUE;
    if (g_ascii_strncasecmp(url, "blob:", 5) == 0)
        url += 5;

    g_autofree char *origin = mh_origin_from_url(url);
    if (!origin)
        return FALSE; /* mailto: や独自のスキームなど */
    g_autofree char *start = mh_origin_from_url(start_url);
    if (g_strcmp0(origin, start) == 0)
        return TRUE;
    for (; allowed && *allowed; allowed++) {
        if (strcmp(*allowed, origin) == 0)
            return TRUE;
        /* "*" でも、Web ページから Pi の中のファイルは開かせない。 */
        if (strcmp(*allowed, "*") == 0 && strcmp(origin, "file://") != 0)
            return TRUE;
    }
    return FALSE;
}
