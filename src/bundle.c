#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "bundle.h"
#include "bundle_internal.h"
#include "bundle_bytes.h"
#include "platform.h"

#define BUNDLE_FILE_MAX (512 * 1024)

#define STATE_MAGIC "ZIRS"
#define STATE_VERSION 1

static Bundle *active_bundle;

Bundle *bundle_active(void) {
    return active_bundle;
}

void bundle_fatal(const char *fmt, ...) {
    va_list ap;

    fprintf(stderr, "ziran: ");
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

static int read_bundle_file(const char *path, unsigned char *buf, size_t cap, size_t *len) {
    FILE *f = fopen(path, "rb");
    size_t n;

    if (!f) return -1;
    n = fread(buf, 1, cap, f);
    if (ferror(f) || n == cap) {
        fclose(f);
        return -1;
    }
    fclose(f);
    *len = n;
    return 0;
}

static int bundle_changed(const struct stat *a, const struct stat *b) {
    return a->st_mtime != b->st_mtime ||
           a->st_mtim.tv_nsec != b->st_mtim.tv_nsec ||
           a->st_size != b->st_size;
}

static void state_load(Bundle *b, const char *path) {
    static unsigned char buf[BUNDLE_MAX_STATE * 4 + 8];
    char full[4096];
    FILE *f;
    size_t n, p;
    int ns;

    snprintf(full, sizeof full, "%s.state", path);
    f = fopen(full, "rb");
    if (!f) return;
    n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    if (n < 7 || memcmp(buf, STATE_MAGIC, 4) != 0 || buf[4] != STATE_VERSION)
        return;
    p = 5;
    if (!rd16(buf, n, &p, &ns) || ns != b->nstate) return;
    for (int i = 0; i < ns; i++) {
        unsigned long v;
        if (!rd32(buf, n, &p, &v)) return;
        b->state[i] = (int)v;
    }
}

static void state_save(Bundle *b, const char *path) {
    char full[4096], tmp[4130];
    unsigned char head[7] = { 'Z', 'I', 'R', 'S', STATE_VERSION, 0, 0 };
    FILE *f;

    snprintf(full, sizeof full, "%s.state", path);
    snprintf(tmp, sizeof tmp, "%s.tmp", full);
    f = fopen(tmp, "wb");
    if (!f) return;
    head[5] = (unsigned char)(b->nstate & 0xFF);
    head[6] = (unsigned char)((b->nstate >> 8) & 0xFF);
    if (fwrite(head, 1, sizeof head, f) != sizeof head) {
        fclose(f);
        remove(tmp);
        return;
    }
    for (int i = 0; i < b->nstate; i++) {
        int v = b->state[i];
        unsigned char q[4] = { (unsigned char)(v & 0xFF),
                               (unsigned char)((v >> 8) & 0xFF),
                               (unsigned char)((v >> 16) & 0xFF),
                               (unsigned char)((v >> 24) & 0xFF) };
        if (fwrite(q, 1, 4, f) != 4) {
            fclose(f);
            remove(tmp);
            return;
        }
    }
    fclose(f);
    rename(tmp, full);
}

static int handle_click(Bundle *b, int x, int y) {
    for (int i = 0; i < b->scene.nbutton; i++) {
        AppButton *btn = &b->scene.button[i];
        if (x >= btn->x && x < btn->x + btn->w &&
            y >= btn->y && y < btn->y + btn->h) {
            bundle_run_handler((Bundle *)btn->owner, btn->event, btn->arg);
            return 1;
        }
    }
    return 0;
}

static int run_loaded(Bundle *cur, Bundle *next, const char *path,
                      unsigned char *data, size_t len, int watch) {
    struct stat last;
    int x = 0;
    int y = 0;

    active_bundle = cur;
    if (!cur->has_window) {
        bundle_run_handler(cur, EVENT_ENTRY, 0);
        return 0;
    }
    if (path) state_load(cur, path);
    if (!platform_open(&cur->scene)) {
        fprintf(stderr, "cannot open window\n");
        return 1;
    }
    bundle_layout_all(cur);
    if (platform_apply(&cur->scene) < 0) bundle_fatal("cannot apply scene");
    platform_redraw(&cur->scene);

    memset(&last, 0, sizeof last);
    if (watch) stat(path, &last);

    for (;;) {
        int ev = platform_poll(100, &x, &y);
        if (ev & PlatformQuit) break;
        if (ev & PlatformExpose) platform_redraw(&cur->scene);
        if (ev & PlatformClick) {
            if (handle_click(cur, x, y)) {
                bundle_layout_all(cur);
                if (platform_apply(&cur->scene) < 0)
                    bundle_fatal("cannot apply scene");
                platform_redraw(&cur->scene);
                if (path && cur->state_dirty) {
                    state_save(cur, path);
                    cur->state_dirty = 0;
                }
            }
        }

        if (watch) {
            struct stat st;
            if (stat(path, &st) == 0 && bundle_changed(&last, &st)) {
                last = st;
                if (read_bundle_file(path, data, BUNDLE_FILE_MAX, &len) == 0 &&
                    bundle_read_memory(next, data, len) == 0) {
                    int keep = cur->nstate < next->nstate ? cur->nstate : next->nstate;
                    for (int i = 0; i < keep; i++) next->state[i] = cur->state[i];
                    bundle_layout_all(next);
                    if (platform_apply(&next->scene) < 0)
                        bundle_fatal("cannot apply scene");
                    {
                        Bundle *t = cur;
                        cur = next;
                        next = t;
                    }
                    active_bundle = cur;
                    platform_redraw(&cur->scene);
                    fprintf(stderr, "%s: reloaded\n", path);
                    if (path && cur->state_dirty) {
                        state_save(cur, path);
                        cur->state_dirty = 0;
                    }
                } else {
                    fprintf(stderr, "%s: invalid bundle\n", path);
                }
            }
        }
    }
    platform_close();
    return 0;
}

int bundle_app_run(ModuleGraph *graph, const unsigned char *bytes, size_t len,
                   const DataOps *ops, const char *data_root) {
    Bundle *root = bundle_instance(graph, bytes, len, ops, data_root);
    int x = 0;
    int y = 0;

    active_bundle = root;
    if (!root->has_window) {
        bundle_run_handler(root, EVENT_ENTRY, 0);
        bundle_save(root);
        bundle_instance_free(root);
        return 0;
    }
    if (!platform_open(&root->scene)) {
        fprintf(stderr, "cannot open window\n");
        return 1;
    }
    bundle_layout_all(root);
    if (platform_apply(&root->scene) < 0) bundle_fatal("cannot apply scene");
    platform_redraw(&root->scene);
    for (;;) {
        int ev = platform_poll(100, &x, &y);
        if (ev & PlatformQuit) break;
        if (ev & PlatformExpose) platform_redraw(&root->scene);
        if (ev & PlatformClick) {
            if (handle_click(root, x, y)) {
                bundle_layout_all(root);
                if (platform_apply(&root->scene) < 0)
                    bundle_fatal("cannot apply scene");
                platform_redraw(&root->scene);
                if (!bundle_save(root)) bundle_fatal("cannot save app data");
            }
        }
    }
    bundle_save(root);
    platform_close();
    bundle_instance_free(root);
    return 0;
}

int bundle_run(const char *path) {
    static Bundle pool[2];
    static unsigned char data[BUNDLE_FILE_MAX];
    size_t len;

    if (read_bundle_file(path, data, sizeof data, &len) < 0) {
        perror(path);
        return 1;
    }
    if (bundle_read_memory(&pool[0], data, len) < 0) {
        fprintf(stderr, "%s: invalid bundle\n", path);
        return 1;
    }
    return run_loaded(&pool[0], &pool[1], path, data, len, 1);
}

int bundle_run_memory(const unsigned char *bytes, size_t len) {
    static Bundle pool[2];

    if (bundle_read_memory(&pool[0], bytes, len) < 0) {
        fprintf(stderr, "invalid bundle\n");
        return 1;
    }
    return run_loaded(&pool[0], &pool[1], NULL, NULL, 0, 0);
}
