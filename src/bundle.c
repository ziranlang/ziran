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
#define STATE_VERSION 2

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
    char full[4096];
    FILE *f;
    int ver, ns;

    snprintf(full, sizeof full, "%s.state", path);
    f = fopen(full, "rb");
    if (!f) return;
    if (fgetc(f) != 0x5A || fgetc(f) != 0x49 ||
        fgetc(f) != 0x52 || fgetc(f) != 0x53) {
        fclose(f);
        return;
    }
    ver = fgetc(f);
    ns = fgetc(f) | (fgetc(f) << 8);
    if (ver != 1 && ver != 2) {
        fclose(f);
        return;
    }
    for (int i = 0; i < ns && i < b->nstate; i++) {
        int kind = ver == 2 ? fgetc(f) : 0;
        if (kind == 1) {
            unsigned int len = (unsigned int)fgetc(f) |
                               ((unsigned int)fgetc(f) << 8);
            char *t = malloc((size_t)len + 1);
            if (!t) break;
            if (fread(t, 1, len, f) != len) {
                free(t);
                break;
            }
            t[len] = 0;
            free(b->state_text[i]);
            b->state_text[i] = t;
        } else {
            unsigned int v = (unsigned int)fgetc(f) |
                             ((unsigned int)fgetc(f) << 8) |
                             ((unsigned int)fgetc(f) << 16) |
                             ((unsigned int)fgetc(f) << 24);
            b->state[i] = (int)v;
        }
    }
    fclose(f);
}

static void state_save(Bundle *b, const char *path) {
    char full[4096], tmp[4130];
    unsigned char head[7] = { 0x5A, 0x49, 0x52, 0x53, 2, 0, 0 };
    FILE *f;

    snprintf(full, sizeof full, "%s.state", path);
    snprintf(tmp, sizeof tmp, "%s.tmp", full);
    f = fopen(tmp, "wb");
    if (!f) return;
    head[5] = (unsigned char)(b->nstate & 0xFF);
    head[6] = (unsigned char)((b->nstate >> 8) & 0xFF);
    if (fwrite(head, 1, sizeof head, f) != sizeof head) goto fail;
    for (int i = 0; i < b->nstate; i++) {
        unsigned char kind = b->state_text[i] ? 1 : 0;
        if (fwrite(&kind, 1, 1, f) != 1) goto fail;
        if (kind) {
            size_t len = strlen(b->state_text[i]);
            unsigned char lb[2];
            if (len > 65000) len = 65000;
            lb[0] = (unsigned char)(len & 0xFF);
            lb[1] = (unsigned char)((len >> 8) & 0xFF);
            if (fwrite(lb, 1, 2, f) != 2) goto fail;
            if (fwrite(b->state_text[i], 1, len, f) != len) goto fail;
        } else {
            int v = b->state[i];
            unsigned char q[4] = { (unsigned char)(v & 0xFF),
                                   (unsigned char)((v >> 8) & 0xFF),
                                   (unsigned char)((v >> 16) & 0xFF),
                                   (unsigned char)((v >> 24) & 0xFF) };
            if (fwrite(q, 1, 4, f) != 4) goto fail;
        }
    }
    fclose(f);
    rename(tmp, full);
    return;
fail:
    fclose(f);
    remove(tmp);
}

static void unfocus(Bundle *b) {
    b->focus_node = -1;
    b->focus_slot = -1;
}

static void focus_input(Bundle *b, int idx) {
    Node *n;
    if (idx < 0 || idx >= b->nnode) return;
    n = &b->node[idx];
    if (n->value_slot < 0) return;
    if (!b->state_text[n->value_slot]) {
        b->state_text[n->value_slot] = strdup("");
        if (!b->state_text[n->value_slot]) bundle_fatal("out of memory");
    }
    b->focus_node = idx;
    b->focus_slot = n->value_slot;
}

static void refresh(Bundle *b, const char *path, int app) {
    bundle_layout_all(b);
    if (platform_apply(&b->scene) < 0) bundle_fatal("cannot apply scene");
    platform_redraw(&b->scene);
    if (app) {
        if (!bundle_save(b)) bundle_fatal("cannot save app data");
    } else if (path && b->state_dirty) {
        state_save(b, path);
        b->state_dirty = 0;
    }
}

static int handle_key(Bundle *b, unsigned long keysym, const char *text) {
    char *s;
    Node *n;
    int ev;
    size_t len, a;
    if (keysym == 0xFF1B) {
        if (b->focus_node >= 0) {
            unfocus(b);
            return 1;
        }
        return 0;
    }
    if (b->focus_slot < 0 || b->focus_slot >= BUNDLE_MAX_STATE) return 1;
    if (!b->state_text[b->focus_slot]) {
        b->state_text[b->focus_slot] = strdup("");
        if (!b->state_text[b->focus_slot]) bundle_fatal("out of memory");
    }
    s = b->state_text[b->focus_slot];
    if (keysym == 0xFF08) {
        len = strlen(s);
        if (len) s[len - 1] = 0;
        b->state_dirty = 1;
        return 1;
    }
    if (keysym == 0xFF0D || keysym == 0xFF8D) {
        n = b->focus_node >= 0 && b->focus_node < b->nnode ?
            &b->node[b->focus_node] : NULL;
        ev = n ? n->input_event : 0xFFFF;
        unfocus(b);
        b->state_dirty = 1;
        if (ev != 0xFFFF) bundle_run_handler(b, ev, 0);
        return 1;
    }
    if (text && (unsigned char)text[0] >= 32) {
        len = strlen(s);
        a = strlen(text);
        if (len + a < 256) {
            memcpy(s + len, text, a + 1);
            b->state_dirty = 1;
        }
    }
    return 1;
}

static int handle_release(Bundle *b, int x, int y) {
    if (!b->drag_active) return 0;
    b->drag_active = 0;
    for (int i = 0; i < b->scene.nbutton; i++) {
        AppButton *btn = &b->scene.button[i];
        if (btn->kind == 2 &&
            x >= btn->x && x < btn->x + btn->w &&
            y >= btn->y && y < btn->y + btn->h) {
            bundle_run_handler((Bundle *)btn->owner, btn->event, btn->arg);
            return 1;
        }
    }
    return 1;
}

static int handle_click(Bundle *b, int x, int y) {
    for (int i = 0; i < b->scene.nbutton; i++) {
        AppButton *btn = &b->scene.button[i];
        if (x >= btn->x && x < btn->x + btn->w &&
            y >= btn->y && y < btn->y + btn->h) {
            if (btn->kind == 2) continue;
            if (btn->kind == 3) {
                unfocus(b);
                focus_input(b, (int)btn->arg);
                return 1;
            }
            if (btn->kind == 1) {
                b->drag_active = 1;
                unfocus(b);
                bundle_run_handler((Bundle *)btn->owner, btn->event, btn->arg);
                return 1;
            }
            if (b->focus_node >= 0) unfocus(b);
            bundle_run_handler((Bundle *)btn->owner, btn->event, btn->arg);
            return 1;
        }
    }
    if (b->focus_node >= 0) {
        unfocus(b);
        return 1;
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
                unsigned long key = 0;
        char ktext[32];
        int ev = platform_poll(100, &x, &y, &key, ktext, sizeof ktext);
        if (ev & PlatformQuit) break;
        if (ev & PlatformExpose) platform_redraw(&cur->scene);
        if (ev & PlatformClick) {
            if (handle_click(cur, x, y)) refresh(cur, path, 0);
        }
        if (ev & PlatformRelease) {
            if (handle_release(cur, x, y)) refresh(cur, path, 0);
        }
        if (ev & PlatformKey) {
            if (handle_key(cur, key, ktext)) refresh(cur, path, 0);
            else if (key == 0xFF1B) break;
        }

        if (watch) {
            struct stat st;
            if (stat(path, &st) == 0 && bundle_changed(&last, &st)) {
                last = st;
                if (read_bundle_file(path, data, BUNDLE_FILE_MAX, &len) == 0 &&
                    bundle_read_memory(next, data, len) == 0) {
                    int keep = cur->nstate < next->nstate ? cur->nstate : next->nstate;
                    for (int i = 0; i < keep; i++) {
                        next->state[i] = cur->state[i];
                        free(next->state_text[i]);
                        next->state_text[i] = cur->state_text[i] ? strdup(cur->state_text[i]) : NULL;
                    }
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
                unsigned long key = 0;
        char ktext[32];
        int ev = platform_poll(100, &x, &y, &key, ktext, sizeof ktext);
        if (ev & PlatformQuit) break;
        if (ev & PlatformExpose) platform_redraw(&root->scene);
        if (ev & PlatformClick) {
            if (handle_click(root, x, y)) refresh(root, NULL, 1);
        }
        if (ev & PlatformRelease) {
            if (handle_release(root, x, y)) refresh(root, NULL, 1);
        }
        if (ev & PlatformKey) {
            if (handle_key(root, key, ktext)) refresh(root, NULL, 1);
            else if (key == 0xFF1B) break;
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
