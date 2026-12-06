#include <stdlib.h>
#include <string.h>

#include "bundle_internal.h"
#include "bundle_bytes.h"
#include "elements.h"

int bundle_tag_valid(int tag) {
    enum { count = 0
#define X(n, k, m, p, s) + 1
        ELEMENTS(X)
#undef X
    };
    return tag >= 1 && tag <= count;
}

static int embed_tag_id(void) {
    int id = 0;
#define X(n, k, m, p, s) id++; if (strcmp(#n, "embed") == 0) return id;
    ELEMENTS(X)
#undef X
    return 0;
}

static char *module_string(const unsigned char *d, size_t n, size_t *p) {
    int length;
    char *value;

    if (!rd16(d, n, p, &length) || length < 0 || *p + (size_t)length > n)
        return NULL;
    value = malloc((size_t)length + 1);
    if (!value) return NULL;
    memcpy(value, d + *p, (size_t)length);
    value[length] = 0;
    *p += (size_t)length;
    return value;
}

void bundle_dispose(Bundle *b) {
    if (!b) return;
    module_free(&b->module);
    for (int i = 0; i < BUNDLE_MAX_STATE; i++) b->data_key[i] = NULL;
    b->nnode = 0;
    b->nrootkids = 0;
    b->nstate = 0;
    b->state_dirty = 0;
    b->nstyle = 0;
    b->when_used = 0;
    b->nhandlers = 0;
    b->pool_used = 0;
    b->nlines = 0;
    b->parent = NULL;
    b->graph = NULL;
    b->instance = NULL;
    b->data = NULL;
    b->data_ops = NULL;
    free(b->data_root);
    b->data_root = NULL;
}

static int read_style(Bundle *b, const unsigned char *d, size_t n, size_t *p) {
    Style *s;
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

static int valid_text(const unsigned char *s, size_t n, int allow_empty) {
    size_t i = 0;

    if (!n) return allow_empty;
    while (i < n) {
        unsigned char c = s[i];
        unsigned long code;
        int count;

        if (c < 0x80) { count = 1; code = c; }
        else if ((c & 0xe0) == 0xc0) { count = 2; code = c & 0x1f; }
        else if ((c & 0xf0) == 0xe0) { count = 3; code = c & 0x0f; }
        else if ((c & 0xf8) == 0xf0) { count = 4; code = c & 0x07; }
        else return 0;
        if (count == 1 && c == 0) return 0;
        if (i + (size_t)count > n) return 0;
        for (int j = 1; j < count; j++) {
            if ((s[i + j] & 0xc0) != 0x80) return 0;
            code = (code << 6) | (s[i + j] & 0x3f);
        }
        if ((count == 2 && code < 0x80) || (count == 3 && code < 0x800) ||
            (count == 4 && code < 0x10000) || code > 0x10ffff ||
            (code >= 0xd800 && code <= 0xdfff)) return 0;
        i += (size_t)count;
    }
    return 1;
}

static int read_meta(Bundle *b, const unsigned char *d, size_t n, size_t *p) {
    int count;

    if (!rd8(d, n, p, &count) || count > BUNDLE_MAX_META ||
        b->nmeta + count > BUNDLE_MAX_META) return -1;
    for (int i = 0; i < count; i++) {
        int key_len, value_len;
        MetaValue *m = &b->meta[b->nmeta];

        if (!rd8(d, n, p, &key_len) || key_len < 1 ||
            key_len > BUNDLE_MAX_META_KEY ||
            *p + (size_t)key_len > n ||
            !valid_text(d + *p, (size_t)key_len, 0)) return -1;
        for (int j = 0; j < b->nmeta; j++) {
            size_t old = strlen(b->meta[j].key);
            if (old == (size_t)key_len &&
                !memcmp(b->meta[j].key, d + *p, old)) return -1;
        }
        memcpy(m->key, d + *p, (size_t)key_len);
        m->key[key_len] = 0;
        *p += (size_t)key_len;
        if (!rd8(d, n, p, &value_len) || value_len > BUNDLE_MAX_META_VALUE ||
            *p + (size_t)value_len > n ||
            !valid_text(d + *p, (size_t)value_len, 1)) return -1;
        memcpy(m->value, d + *p, (size_t)value_len);
        m->value[value_len] = 0;
        *p += (size_t)value_len;
        b->nmeta++;
    }
    return 0;
}

static int read_asset(Bundle *b, const unsigned char *d, size_t n, size_t *p) {
    int id, format;
    unsigned long len;
    Asset *a;

    if (b->nasset >= (int)(sizeof b->asset / sizeof b->asset[0])) return -1;
    if (!rd8(d, n, p, &id) || (id != ASSET_ICON && id != ASSET_SOCIAL_IMAGE) ||
        !rd8(d, n, p, &format) || format < IMAGE_PNG || format > IMAGE_WEBP ||
        !rd32(d, n, p, &len) || len < 1 || len > BUNDLE_MAX_ASSET ||
        *p + len > n) return -1;
    for (int i = 0; i < b->nasset; i++) if (b->asset[i].id == id) return -1;
    a = &b->asset[b->nasset++];
    a->id = id;
    a->format = format;
    a->len = (int)len;
    memcpy(a->data, d + *p, len);
    *p += len;
    return 0;
}

static int parse_sem(Bundle *b, const unsigned char *d, size_t n, size_t *p,
                     Node *e) {
    int count, key, type, len, v;

    if (!rd8(d, n, p, &count) || count > BUNDLE_MAX_SEM) return -1;
    e->nsem = count;
    for (int i = 0; i < count; i++) {
        SemAttr *a = &e->sem[i];

        if (!rd8(d, n, p, &key) || key >= SEM_KEY_COUNT ||
            !rd8(d, n, p, &type) || type > SEM_CODE) return -1;
        a->key = (unsigned char)key;
        a->type = (unsigned char)type;
        if (type == SEM_STRING) {
            a->str = rdstr(b, d, n, p);
            if (!a->str) return -1;
        } else if (type == SEM_BOOL) {
            if (!rd8(d, n, p, &v) || v > 1) return -1;
            a->int_value = v;
        } else if (type == SEM_INT) {
            unsigned long iv;
            if (!rd32(d, n, p, &iv)) return -1;
            a->int_value = (int)iv;
        } else {
            if (!rd16(d, n, p, &len) || len < 0 || len > BUNDLE_MAX_CODE ||
                b->when_used + (size_t)len > sizeof b->whenpool ||
                *p + (size_t)len > n) return -1;
            a->code_off = (int)b->when_used;
            a->code_len = len;
            memcpy(b->whenpool + b->when_used, d + *p, (size_t)len);
            b->when_used += (size_t)len;
            *p += (size_t)len;
        }
    }
    return 0;
}

static int parse_elem(Bundle *b, const unsigned char *d, size_t n, size_t *p,
                      int depth);
static int parse_child(Bundle *b, const unsigned char *d, size_t n,
                       size_t *p, int depth);

static int parse_text(Bundle *b, const unsigned char *d, size_t n, size_t *p) {
    int idx, style_id, v, nslots;
    Node *e;
    char *text;

    if (b->nnode >= BUNDLE_MAX_NODE) return -1;
    idx = b->nnode++;
    e = &b->node[idx];
    memset(e, 0, sizeof *e);
    e->kind = NODE_TEXT;
    e->event = 255;
    if (!rd16(d, n, p, &style_id) || style_id >= BUNDLE_MAX_STYLE) return -1;
    e->style_id = style_id;
    text = (char *)rdstr(b, d, n, p);
    if (!text) return -1;
    e->text = text;
    if (!rd8(d, n, p, &nslots) || nslots > BUNDLE_MAX_SLOTS) return -1;
    e->nslots = nslots;
    for (int i = 0; i < nslots; i++) {
        if (!rd8(d, n, p, &v)) return -1;
        e->slots[i] = (unsigned char)v;
    }
    return idx;
}

static int parse_child(Bundle *b, const unsigned char *d, size_t n,
                       size_t *p, int depth) {
    int rectag;

    if (depth >= BUNDLE_MAX_DEPTH) return -1;
    if (!rd8(d, n, p, &rectag)) return -1;
    if (rectag == REC_TEXT) {
        return parse_text(b, d, n, p);
    }
    if (rectag == REC_ELEM) {
        (*p)--;
        return parse_elem(b, d, n, p, depth);
    }
    return -1;
}

static int parse_elem(Bundle *b, const unsigned char *d, size_t n, size_t *p,
                      int depth) {
    int rectag, tag, style_id, idx, v, sem_tag;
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
    e->kind = NODE_ELEMENT;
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

    if (!rd8(d, n, p, &sem_tag)) return -1;
    if (sem_tag == REC_SEM) {
        if (parse_sem(b, d, n, p, e) < 0) return -1;
    } else if (sem_tag != 0) return -1;
    if (tag == embed_tag_id()) {
        int found = 0;
        for (int i = 0; i < e->nsem; i++) {
            if (e->sem[i].key == SEM_TARGET && e->sem[i].type == SEM_STRING) {
                e->embed_module = e->sem[i].str;
                found = 1;
            }
            if (e->sem[i].key == SEM_ID && e->sem[i].type == SEM_STRING)
                e->embed_instance = e->sem[i].str;
        }
        if (!found || !e->embed_instance) return -1;
    }

    if (!rd16(d, n, p, &nkids) || nkids > BUNDLE_MAX_KIDS) return -1;
    e->nkids = nkids;
    for (int i = 0; i < nkids; i++) {
        int kid = parse_child(b, d, n, p, depth + 1);
        if (kid < 0) return -1;
        e->kids[i] = kid;
    }
    return idx;
}

int bundle_read_memory(Bundle *b, const unsigned char *d, size_t n) {
    size_t p = 8;
    int seen = 0;

    if (n < 8 || memcmp(d, ZX_APP_MAGIC, 4) != 0) return -1;
    if (d[4] != ZX_APP_VERSION) return -1;
    bundle_dispose(b);
    memset(b, 0, sizeof *b);
    b->scene.title = "app";
    b->scene.w = 320;
    b->scene.h = 200;

    while (p < n) {
        int tag = d[p++];
        if (tag == REC_END) {
            if (!seen) return -1;
            for (int i = 0; i < b->nnode; i++)
                if (b->node[i].kind == NODE_ELEMENT &&
                    b->node[i].style_id >= b->nstyle) return -1;
            return 0;
        }
        if (tag == REC_APP_ID) {
            if (b->module.id) return -1;
            b->module.id = module_string(d, n, &p);
            if (!b->module.id || !module_id(b->module.id) ||
                strlen(b->module.id) >= sizeof b->app_id) return -1;
            strcpy(b->app_id, b->module.id);
        } else if (tag == REC_IMPORT) {
            ModuleImport entry = {0};
            if (!rd8(d, n, &p, &entry.app) || entry.app > 2) return -1;
            entry.name = module_string(d, n, &p);
            entry.id = module_string(d, n, &p);
            if (!entry.name || !entry.id || !module_id(entry.name) ||
                !module_id(entry.id)) {
                free(entry.name); free(entry.id); return -1;
            }
            for (size_t i = 0; i < b->module.import_count; i++)
                if (!strcmp(b->module.imports[i].name, entry.name)) {
                    free(entry.name); free(entry.id); return -1;
                }
            {
                ModuleImport *next = realloc(b->module.imports,
                    (b->module.import_count + 1) * sizeof *next);
                if (!next) { free(entry.name); free(entry.id); return -1; }
                b->module.imports = next;
                b->module.imports[b->module.import_count++] = entry;
            }
        } else if (tag == REC_DATA) {
            int slot;
            unsigned long init;
            const char *key;
            if (!rd8(d, n, &p, &slot) || !rd32(d, n, &p, &init) ||
                slot >= BUNDLE_MAX_STATE) return -1;
            key = rdstr(b, d, n, &p);
            if (!key) return -1;
            b->state[slot] = (int)init;
            b->data_key[slot] = (char *)key;
            if (slot + 1 > b->nstate) b->nstate = slot + 1;
            seen = 1;
        } else if (tag == REC_META) {
            if (read_meta(b, d, n, &p) < 0) return -1;
        } else if (tag == REC_ASSET) {
            if (read_asset(b, d, n, &p) < 0) return -1;
        } else if (tag == REC_WINDOW) {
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
        } else if (tag == REC_TEXT) {
            int idx;
            p--;
            idx = parse_text(b, d, n, &p);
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

