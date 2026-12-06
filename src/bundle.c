#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "bundle.h"
#include "bundle_internal.h"
#include "platform.h"

#define BUNDLE_FILE_MAX (128 * 1024)

#define STATE_MAGIC "TAOS"
#define STATE_VERSION 1

void bundle_fatal(const char *fmt, ...) {
    va_list ap;

    fprintf(stderr, "tao: ");
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

static int rd8(const unsigned char *d, size_t n, size_t *p, int *v) {
    if (*p >= n) return 0;
    *v = d[(*p)++];
    return 1;
}

static int rd16(const unsigned char *d, size_t n, size_t *p, int *v) {
    if (*p + 2 > n) return 0;
    *v = d[*p] | (d[*p + 1] << 8);
    *p += 2;
    return 1;
}

static int rd32(const unsigned char *d, size_t n, size_t *p, unsigned long *v) {
    if (*p + 4 > n) return 0;
    *v = (unsigned long)d[*p] | ((unsigned long)d[*p + 1] << 8) |
         ((unsigned long)d[*p + 2] << 16) | ((unsigned long)d[*p + 3] << 24);
    *p += 4;
    return 1;
}

static int read_style(Bundle *b, const unsigned char *d, size_t n, size_t *p) {
    TaoStyle *s;
    int flags;
    unsigned long c;
    int v;

    if (b->nstyle >= BUNDLE_MAX_STYLE) return -1;
    s = &b->style[b->nstyle++];
    memset(s, 0, sizeof *s);
    if (!rd16(d, n, p, &flags)) return -1;
    if (flags & ~(STYLE_MARGIN | STYLE_PADDING | STYLE_WIDTH | STYLE_HEIGHT |
                  STYLE_BG | STYLE_COLOR | STYLE_SIZE | STYLE_DISPLAY |
                  STYLE_DIRECTION | STYLE_JUSTIFY | STYLE_ALIGN | STYLE_GAP |
                  STYLE_GROW | STYLE_RADIUS | STYLE_BORDER | STYLE_BORDER_COLOR))
        return -1;
    s->flags = (unsigned short)flags;
    if (flags & STYLE_MARGIN)
        for (int i = 0; i < 4; i++) {
            if (!rd16(d, n, p, &v)) return -1;
            s->margin[i] = (short)v;
        }
    if (flags & STYLE_PADDING)
        for (int i = 0; i < 4; i++) {
            if (!rd16(d, n, p, &v)) return -1;
            s->padding[i] = (short)v;
        }
    if (flags & STYLE_WIDTH) {
        if (!rd8(d, n, p, &v)) return -1;
        s->width_mode = (unsigned char)v;
        if (!rd16(d, n, p, &v)) return -1;
        s->width = (short)v;
    }
    if (flags & STYLE_HEIGHT) {
        if (!rd8(d, n, p, &v)) return -1;
        s->height_mode = (unsigned char)v;
        if (!rd16(d, n, p, &v)) return -1;
        s->height = (short)v;
    }
    if (flags & STYLE_BG) {
        if (!rd32(d, n, p, &c)) return -1;
        s->bg = c;
    }
    if (flags & STYLE_COLOR) {
        if (!rd32(d, n, p, &c)) return -1;
        s->color = c;
    }
    if (flags & STYLE_SIZE) {
        if (!rd8(d, n, p, &v)) return -1;
        s->size = (unsigned char)v;
    }
    if (flags & STYLE_DISPLAY) {
        if (!rd8(d, n, p, &v)) return -1;
        s->display = (unsigned char)v;
    }
    if (flags & STYLE_DIRECTION) {
        if (!rd8(d, n, p, &v)) return -1;
        s->direction = (unsigned char)v;
    }
    if (flags & STYLE_JUSTIFY) {
        if (!rd8(d, n, p, &v)) return -1;
        s->justify = (unsigned char)v;
    }
    if (flags & STYLE_ALIGN) {
        if (!rd8(d, n, p, &v)) return -1;
        s->align = (unsigned char)v;
    }
    if (flags & STYLE_GAP) {
        if (!rd16(d, n, p, &v)) return -1;
        s->gap = (short)v;
    }
    if (flags & STYLE_GROW) {
        if (!rd8(d, n, p, &v)) return -1;
        s->grow = (unsigned char)v;
    }
    if (flags & STYLE_RADIUS) {
        if (!rd8(d, n, p, &v)) return -1;
        s->radius = (unsigned char)v;
    }
    if (flags & STYLE_BORDER) {
        if (!rd8(d, n, p, &v)) return -1;
        s->border = (unsigned char)v;
    }
    if (flags & STYLE_BORDER_COLOR) {
        if (!rd32(d, n, p, &c)) return -1;
        s->border_color = c;
    }
    return 0;
}

static const char *rdstr(Bundle *b, const unsigned char *d, size_t n, size_t *p) {
    int len;
    char *s;

    if (!rd16(d, n, p, &len)) return NULL;
    if (*p + (size_t)len > n) return NULL;
    if (b->pool_used + (size_t)len + 1 > sizeof b->strpool) return NULL;
    s = b->strpool + b->pool_used;
    memcpy(s, d + *p, (size_t)len);
    s[len] = 0;
    *p += (size_t)len;
    b->pool_used += (size_t)len + 1;
    return s;
}

static int parse_elem(Bundle *b, const unsigned char *d, size_t n, size_t *p, int depth) {
    int rectag, tag, style_id, idx, v;
    Node *e;
    char *text;
    int nslots, nkids;

    if (depth >= BUNDLE_MAX_DEPTH) return -1;
    if (!rd8(d, n, p, &rectag) || rectag != REC_ELEM) return -1;
    if (!rd8(d, n, p, &tag) || !bundle_tag_valid(tag)) return -1;
    if (!rd16(d, n, p, &style_id) || style_id >= BUNDLE_MAX_STYLE) return -1;
    if (b->nnode >= BUNDLE_MAX_NODE) return -1;
    idx = b->nnode++;
    e = &b->node[idx];
    memset(e, 0, sizeof *e);
    e->tag = tag;
    e->style_id = style_id;
    e->event = 255;

    text = (char *)rdstr(b, d, n, p);
    if (!text) return -1;
    e->text = text;

    if (!rd8(d, n, p, &nslots) || nslots > BUNDLE_MAX_SLOTS) return -1;
    e->nslots = nslots;
    for (int i = 0; i < nslots; i++) {
        if (!rd8(d, n, p, &v)) return -1;
        e->slots[i] = (unsigned char)v;
    }
    if (!rd8(d, n, p, &v)) return -1;
    e->event = v;
    if (!rd8(d, n, p, &v)) return -1;
    if (v) {
        unsigned long a;
        if (!rd32(d, n, p, &a)) return -1;
        e->arg = (int)a;
    }
    if (!rd8(d, n, p, &v)) return -1;
    if (v) {
        int wl;
        if (!rd16(d, n, p, &wl) || wl < 0 || wl > BUNDLE_MAX_CODE) return -1;
        if (b->when_used + (size_t)wl > sizeof b->whenpool) return -1;
        if (*p + (size_t)wl > n) return -1;
        e->when_off = (int)b->when_used;
        e->when_len = wl;
        memcpy(b->whenpool + b->when_used, d + *p, (size_t)wl);
        b->when_used += (size_t)wl;
        *p += (size_t)wl;
    }

    if (!rd16(d, n, p, &nkids) || nkids > BUNDLE_MAX_KIDS) return -1;
    e->nkids = nkids;
    for (int i = 0; i < nkids; i++) {
        int kid = parse_elem(b, d, n, p, depth + 1);
        if (kid < 0) return -1;
        e->kids[i] = kid;
    }
    return idx;
}

static int load(Bundle *b, const unsigned char *d, size_t n) {
    size_t p = 8;
    int seen = 0;

    if (n < 8 || memcmp(d, BUNDLE_MAGIC, 4) != 0) return -1;
    if (d[4] != BUNDLE_VERSION) return -1;
    memset(b, 0, sizeof *b);
    b->scene.title = "app";
    b->scene.w = 320;
    b->scene.h = 200;

    while (p < n) {
        int tag = d[p++];
        if (tag == REC_END) {
            if (!seen) return -1;
            for (int i = 0; i < b->nnode; i++)
                if (b->node[i].style_id >= b->nstyle) return -1;
            return 0;
        }
        if (tag == REC_WINDOW) {
            int w, h;
            unsigned long bg;
            const char *title;
            if (!rd16(d, n, &p, &w) || !rd16(d, n, &p, &h) ||
                !rd32(d, n, &p, &bg)) return -1;
            title = rdstr(b, d, n, &p);
            if (!title) return -1;
            b->scene.w = w;
            b->scene.h = h;
            b->scene.bg = bg;
            b->scene.title = (char *)title;
            b->has_window = 1;
            seen = 1;
        } else if (tag == REC_ELEM) {
            int idx;
            p--;
            idx = parse_elem(b, d, n, &p, 0);
            if (idx < 0) return -1;
            if (b->nrootkids >= BUNDLE_MAX_KIDS) return -1;
            b->rootkids[b->nrootkids++] = idx;
            seen = 1;
        } else if (tag == REC_STATE) {
            int slot;
            unsigned long init;
            if (!rd8(d, n, &p, &slot) || !rd32(d, n, &p, &init)) return -1;
            if (slot >= BUNDLE_MAX_STATE) return -1;
            b->state[slot] = (int)init;
            if (slot + 1 > b->nstate) b->nstate = slot + 1;
            seen = 1;
        } else if (tag == REC_ARRAY) {
            int base, count;
            if (!rd16(d, n, &p, &base) || !rd16(d, n, &p, &count)) return -1;
            if (base < 0 || count < 1 || base + count > BUNDLE_MAX_STATE)
                return -1;
            if (base + count > b->nstate) b->nstate = base + count;
            seen = 1;
        } else if (tag == REC_STYLE) {
            if (read_style(b, d, n, &p) < 0) return -1;
            seen = 1;
        } else if (tag == REC_HANDLER) {
            int ev, len;
            Handler *h;
            if (!rd8(d, n, &p, &ev) || !rd16(d, n, &p, &len)) return -1;
            if (len > BUNDLE_MAX_CODE || p + (size_t)len > n ||
                b->nhandlers >= BUNDLE_MAX_HANDLERS) return -1;
            h = &b->handlers[b->nhandlers++];
            h->event = ev;
            h->len = len;
            memcpy(h->code, d + p, (size_t)len);
            p += (size_t)len;
            seen = 1;
        } else {
            return -1;
        }
    }
    return -1;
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
    unsigned char head[7] = { 'T', 'A', 'O', 'S', STATE_VERSION, 0, 0 };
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
            bundle_run_handler(b, btn->event, btn->arg);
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
                    load(next, data, len) == 0) {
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

int bundle_run(const char *path) {
    static Bundle pool[2];
    static unsigned char data[BUNDLE_FILE_MAX];
    size_t len;

    if (read_bundle_file(path, data, sizeof data, &len) < 0) {
        perror(path);
        return 1;
    }
    if (load(&pool[0], data, len) < 0) {
        fprintf(stderr, "%s: invalid bundle\n", path);
        return 1;
    }
    return run_loaded(&pool[0], &pool[1], path, data, len, 1);
}

int bundle_run_memory(const unsigned char *bytes, size_t len) {
    static Bundle pool[2];

    if (load(&pool[0], bytes, len) < 0) {
        fprintf(stderr, "invalid bundle\n");
        return 1;
    }
    return run_loaded(&pool[0], &pool[1], NULL, NULL, 0, 0);
}
