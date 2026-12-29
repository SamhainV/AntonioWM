#include "bounded_file.h"
#include "popup.h"
#include <glib.h>
#include <sys/socket.h>
/* One bounded request at a time per cache slot. The worker inherits a
 * read-only copy of the sorted catalog, never the active X connection. */
enum { SIDE = 80, SLOTS = 168 };
typedef struct {
    int index;
    uint32_t argb[SIDE * SIDE];
} Tile;
typedef struct {
    int index, count, ids[32];
    char base[512];
} Request;
static struct {
    Tile *tile;
    bool loading, valid;
} cache[SLOTS];
static int channel = -1, pending;
static unsigned next;
static char *state_path(void)
{
    if (!wm.config.config_path[0])
        return NULL;
    return g_strconcat(wm.config.config_path, ".favorites", NULL);
}
char *popup_read_favorites(void)
{
    char *path = state_path();
    size_t size;
    char *data = path ? bounded_file_read(path, 16384, &size) : NULL;
    g_free(path);
    return data;
}
static void save_ids(const Request *r)
{
    char *path = state_path();
    if (!path)
        return;
    char *dir = g_path_get_dirname(path);
    if (!g_mkdir_with_parents(dir, 0700)) {
        /* A changed configured list supersedes older interactive selections. */
        GString *s = g_string_new(r->base);
        g_string_append_c(s, '\n');
        size_t start = s->len;
        for (int j = 0; j < r->count; j++) {
            const ApplicationEntry *a = desktop_entries_get(r->ids[j]);
            if (a && strpbrk(a->identifier, ",\n\r") == NULL) {
                if (s->len > start)
                    g_string_append_c(s, ',');
                g_string_append(s, a->identifier);
            }
        }
        g_file_set_contents_full(path, s->str, s->len, G_FILE_SET_CONTENTS_CONSISTENT, 0600,
                                 NULL);
        g_string_free(s, TRUE);
    }
    g_free(dir);
    g_free(path);
}
#ifdef AWM_SYSTEM_SVG
#include <gdk-pixbuf/gdk-pixbuf.h>
static void vector_tile(Tile *tile, const char *path)
{
    const char prefix[] = "/usr/share/icons/hicolor/scalable/apps/";
    if (!g_str_has_prefix(path, prefix) || strchr(path + sizeof(prefix) - 1, '/') ||
        !g_str_has_suffix(path, ".svg"))
        return;
    size_t n;
    char *svg = bounded_file_read(path, 512 * 1024, &n);
    if (!svg)
        return;
    GdkPixbufLoader *loader = gdk_pixbuf_loader_new_with_type("svg", NULL);
    if (loader) {
        gdk_pixbuf_loader_set_size(loader, SIDE, SIDE);
        bool ok = gdk_pixbuf_loader_write(loader, (const guchar *)svg, n, NULL);
        if (gdk_pixbuf_loader_close(loader, NULL) && ok) {
            GdkPixbuf *img = gdk_pixbuf_loader_get_pixbuf(loader);
            if (img && gdk_pixbuf_get_width(img) == SIDE &&
                gdk_pixbuf_get_height(img) == SIDE) {
                int channels = gdk_pixbuf_get_n_channels(img);
                for (int y = 0; y < SIDE; y++)
                    for (int x = 0; x < SIDE; x++) {
                        const guchar *p = gdk_pixbuf_read_pixels(img) +
                                          y * gdk_pixbuf_get_rowstride(img) + x * channels;
                        unsigned alpha = channels == 4 ? p[3] : 255;
                        tile->argb[y * SIDE + x] =
                            (alpha << 24) | ((p[0] * alpha / 255) << 16) |
                            ((p[1] * alpha / 255) << 8) | (p[2] * alpha / 255);
                    }
            }
        }
        g_object_unref(loader);
    }
    free(svg);
}
#endif
static void worker(int fd)
{
    Request r;
    while (recv(fd, &r, sizeof r, 0) == sizeof r) {
        if (r.index < 0) {
            save_ids(&r);
            continue;
        }
        Tile t = {.index = r.index};
        IconImage img = {0};
        const ApplicationEntry *a = desktop_entries_get(r.index);
        if (a && *a->icon_path && icon_load_png(a->icon_path, &img)) {
            for (unsigned y = 0; y < SIDE; y++)
                for (unsigned x = 0; x < SIDE; x++) {
                    unsigned char *p = img.rgba + 4 * ((y * img.height / SIDE) * img.width +
                                                       x * img.width / SIDE);
                    unsigned alpha = p[3];
                    t.argb[y * SIDE + x] = (alpha << 24) | ((p[0] * alpha / 255) << 16) |
                                           ((p[1] * alpha / 255) << 8) | (p[2] * alpha / 255);
                }
            icon_free(&img);
        }
#ifdef AWM_SYSTEM_SVG
        else if (a)
            vector_tile(&t, a->icon_path);
#endif
        if (send(fd, &t, sizeof t, MSG_NOSIGNAL) != sizeof t)
            break;
    }
    _exit(0);
}
void popup_worker_start(void)
{
    int pair[2];
    if (channel >= 0 || socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, pair))
        return;
    pid_t pid = fork();
    if (!pid) {
        close(pair[0]);
        close(ConnectionNumber(wm.display));
        worker(pair[1]);
    }
    close(pair[1]);
    if (pid < 0)
        close(pair[0]);
    else
        channel = pair[0];
}
void popup_worker_stop(void)
{
    if (channel >= 0)
        close(channel);
    channel = -1;
    pending = 0;
    for (int i = 0; i < SLOTS; i++)
        free(cache[i].tile);
    memset(cache, 0, sizeof cache);
}
void popup_save(const int *ids, int count)
{
    Request r = {.index = -1, .count = count};
    g_strlcpy(r.base, ui.favorites, sizeof r.base);
    memcpy(r.ids, ids, count * sizeof(int));
    if (send(channel, &r, sizeof r, MSG_DONTWAIT | MSG_NOSIGNAL) != sizeof r)
        perror("AntonioWM favorites");
}
const uint32_t *popup_pixels(int index)
{
    if (channel < 0 || !*desktop_entries_get(index)->icon_path)
        return NULL;
    for (int i = 0; i < SLOTS; i++)
        if (cache[i].tile && cache[i].tile->index == index)
            return cache[i].loading || !cache[i].valid ? NULL : cache[i].tile->argb;
    unsigned i = next % SLOTS;
    if (cache[i].loading)
        return NULL;
    Request r = {.index = index};
    if (send(channel, &r, sizeof r, MSG_DONTWAIT | MSG_NOSIGNAL) != sizeof r)
        return NULL;
    if (!cache[i].tile)
        cache[i].tile = g_new(Tile, 1);
    cache[i].tile->index = index;
    cache[i].loading = true;
    pending++;
    next++;
    return NULL;
}
bool popup_receive(bool *changed)
{
    Tile t;
    for (int k = 0; k < 8 && pending; k++) {
        ssize_t n = recv(channel, &t, sizeof t, MSG_DONTWAIT);
        if (n < 0)
            break;
        if (n != sizeof t) {
            popup_worker_stop();
            break;
        }
        for (int i = 0; i < SLOTS; i++)
            if (cache[i].loading && cache[i].tile->index == t.index) {
                *cache[i].tile = t;
                cache[i].loading = false;
                cache[i].valid = false;
                for (int j = 0; j < SIDE * SIDE; j++)
                    if (t.argb[j]) {
                        cache[i].valid = true;
                        break;
                    }
                pending--;
                *changed = true;
                break;
            }
    }
    return pending > 0;
}
