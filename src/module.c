#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "module.h"
#include "bundle_format.h"
#include "bundle_bytes.h"

struct ModuleImage {
    Module module;
    unsigned char *bytes;
    size_t length;
    int app;
};

struct ModuleGraph {
    char **roots;
    size_t root_count;
    ModuleImage **images;
    size_t image_count;
    struct Mapping { char *id, *path; int app; unsigned char *bytes; size_t length; } *mappings;
    size_t mapping_count;
    char error[512];
};

static int error(ModuleGraph *g, const char *format, ...) {
    va_list args;
    va_start(args, format);
    vsnprintf(g->error, sizeof g->error, format, args);
    va_end(args);
    return 0;
}

int module_id(const char *id) {
    const char *start = id;
    if (!id || !*id) return 0;
    for (const char *p = id;; p++) {
        unsigned char c = (unsigned char)*p;
        if (!c || c == '/') {
            if (p == start || (p - start == 1 && *start == '.') ||
                (p - start == 2 && start[0] == '.' && start[1] == '.')) return 0;
            if (!c) return 1;
            start = p + 1;
        } else if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                     (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) return 0;
    }
}

static char *string(const unsigned char *data, size_t size, size_t *at) {
    int length;
    if (!rd16(data, size, at, &length) || (size_t)length > size - *at ||
        memchr(data + *at, 0, (size_t)length)) return NULL;
    char *value = malloc((size_t)length + 1);
    if (!value) return NULL;
    memcpy(value, data + *at, (size_t)length);
    value[length] = 0;
    *at += (size_t)length;
    return value;
}

void module_free(Module *m) {
    free(m->id);
    for (size_t i = 0; i < m->import_count; i++) {
        free(m->imports[i].name);
        free(m->imports[i].id);
    }
    for (size_t i = 0; i < m->export_count; i++) {
        free(m->exports[i].name);
        free(m->exports[i].code);
    }
    free(m->imports);
    free(m->exports);
    for (int i = 0; i < m->nstrlit; i++) free((void *)m->strlit[i]);
    free(m->strlit);
    memset(m, 0, sizeof *m);
}

/* Module records form a prefix, before view/state records, in both formats. */
int module_read(Module *m, const unsigned char *d, size_t n, size_t *p) {
    memset(m, 0, sizeof *m);
    if (*p >= n || d[(*p)++] != REC_APP_ID || !(m->id = string(d, n, p)) ||
        !module_id(m->id)) goto invalid;
    while (*p < n) {
        int tag = d[*p];
        if (tag != REC_STRPOOL && tag != REC_IMPORT && tag != REC_EXPORT) return 1;
        (*p)++;
        if (tag == REC_STRPOOL) {
            int count;
            if (!rd16(d, n, p, &count) || count < 0 || count > BUNDLE_MAX_STRLIT) goto invalid;
            const char **pool = calloc((size_t)(count > 0 ? count : 1), sizeof *pool);
            if (!pool) goto invalid;
            for (int i = 0; i < count; i++) {
                char *lit = string(d, n, p);
                if (!lit) {
                    for (int j = 0; j < i; j++) free((void *)pool[j]);
                    free(pool);
                    goto invalid;
                }
                pool[i] = lit;
            }
            for (int i = 0; i < m->nstrlit; i++) free((void *)m->strlit[i]);
            free(m->strlit);
            m->strlit = pool;
            m->nstrlit = count;
        } else if (tag == REC_IMPORT) {

            ModuleImport entry = {0};
            entry.app = 2;
            if (!(entry.name = string(d, n, p)) || !(entry.id = string(d, n, p)) ||
                !module_id(entry.name) || !module_id(entry.id)) {
                free(entry.name); free(entry.id); goto invalid;
            }
            for (size_t i = 0; i < m->import_count; i++)
                if (!strcmp(m->imports[i].name, entry.name)) {
                    free(entry.name); free(entry.id); goto invalid;
                }
            ModuleImport *next = realloc(m->imports, (m->import_count + 1) * sizeof *next);
            if (!next) { free(entry.name); free(entry.id); goto invalid; }
            m->imports = next;
            m->imports[m->import_count++] = entry;
        } else {
            ModuleExport entry = {0};
            int length;
            if (!(entry.name = string(d, n, p)) || !module_id(entry.name) ||
                !rd8(d, n, p, &entry.public) || entry.public > 2 ||
                !rd8(d, n, p, &entry.params) || entry.params > 15 ||
                !rd8(d, n, p, &entry.arity) || entry.arity > 4 ||
                (entry.params >> entry.arity) || !rd16(d, n, p, &length) ||
                length == 0 || (size_t)length > n - *p) {
                free(entry.name); goto invalid;
            }
            for (size_t i = 0; i < m->export_count; i++)
                if (!strcmp(m->exports[i].name, entry.name)) { free(entry.name); goto invalid; }
            entry.code = malloc((size_t)length);
            if (!entry.code) { free(entry.name); goto invalid; }
            memcpy(entry.code, d + *p, (size_t)length);
            *p += (size_t)length;
            entry.length = (size_t)length;
            ModuleExport *next = realloc(m->exports, (m->export_count + 1) * sizeof *next);
            if (!next) { free(entry.name); free(entry.code); goto invalid; }
            m->exports = next;
            m->exports[m->export_count++] = entry;
        }
    }
invalid:
    module_free(m);
    return 0;
}

ModuleGraph *module_graph_new(void) { return calloc(1, sizeof(ModuleGraph)); }

void module_graph_free(ModuleGraph *g) {
    if (!g) return;
    for (size_t i = 0; i < g->image_count; i++) {
        module_free(&g->images[i]->module);
        free(g->images[i]->bytes);
        free(g->images[i]);
    }
    for (size_t i = 0; i < g->root_count; i++) free(g->roots[i]);
    for (size_t i = 0; i < g->mapping_count; i++) {
        free(g->mappings[i].id); free(g->mappings[i].path);
        free(g->mappings[i].bytes);
    }
    free(g->mappings); free(g->images); free(g->roots); free(g);
}

int module_graph_map(ModuleGraph *g, const char *id, int app, const char *path) {
    if (!module_id(id) || !path || !*path) return error(g, "invalid module mapping");
    for (size_t i = 0; i < g->mapping_count; i++)
        if (!strcmp(g->mappings[i].id, id))
            return (g->mappings[i].app == app && !strcmp(g->mappings[i].path, path)) ||
                error(g, "conflicting module mapping: %s", id);
    struct Mapping item = {strdup(id), strdup(path), app, NULL, 0};
    struct Mapping *next = realloc(g->mappings, (g->mapping_count + 1) * sizeof *next);
    if (!next || !item.id || !item.path) {
        if (next) g->mappings = next;
        free(item.id); free(item.path); return error(g, "cannot allocate module mapping");
    }
    g->mappings = next;
    g->mappings[g->mapping_count++] = item;
    return 1;
}

int module_graph_root(ModuleGraph *g, const char *root) {
    char *copy = strdup(root);
    if (!copy) return error(g, "cannot allocate module root");
    char **next = realloc(g->roots, (g->root_count + 1) * sizeof *next);
    if (!next) { free(copy); return error(g, "cannot allocate module roots"); }
    g->roots = next;
    g->roots[g->root_count++] = copy;
    return 1;
}

int module_graph_map_memory(ModuleGraph *g, const char *id, int app,
                            const unsigned char *bytes, size_t length) {
    if (!module_id(id) || !bytes || length < 9 || length > 16 * 1024 * 1024)
        return error(g, "invalid module mapping: %s", id ? id : "(null)");
    for (size_t i = 0; i < g->mapping_count; i++)
        if (!strcmp(g->mappings[i].id, id))
            return (g->mappings[i].app == app && g->mappings[i].length == length &&
                !memcmp(g->mappings[i].bytes, bytes, length)) ||
                error(g, "conflicting module mapping: %s", id);
    char *copy_id = strdup(id);
    unsigned char *copy = malloc(length);
    struct Mapping *next = realloc(g->mappings, (g->mapping_count + 1) * sizeof *next);
    if (!next || !copy_id || !copy) {
        if (next) g->mappings = next;
        free(copy_id); free(copy); return error(g, "cannot allocate module mapping");
    }
    memcpy(copy, bytes, length);
    g->mappings = next;
    struct Mapping item = {copy_id, NULL, app, copy, length};
    g->mappings[g->mapping_count++] = item;
    return 1;
}

ModuleImage *module_graph_load(ModuleGraph *g, const char *id, int app) {
    if (!module_id(id)) { error(g, "invalid module id: %s", id); return NULL; }
    if (app == 2) {
        /* Wildcard import: the record does not carry a kind, so resolve one
         * from a configured mapping or by probing the roots. */
        for (size_t i = 0; i < g->mapping_count; i++)
            if (!strcmp(g->mappings[i].id, id))
                return module_graph_load(g, id, g->mappings[i].app);
        for (size_t i = 0; i < g->root_count; i++) {
            int found = -1;
            size_t size = strlen(g->roots[i]) + strlen(id) +
                sizeof "/." + sizeof(ZX_IMAGE_EXTENSION);
            char *path = malloc(size);
            if (!path) { error(g, "cannot allocate module path"); return NULL; }
            snprintf(path, size, "%s/%s." ZX_IMAGE_EXTENSION, g->roots[i], id);
            FILE *probe = fopen(path, "rb");
            if (probe) {
                unsigned char magic[4];
                if (fread(magic, 1, 4, probe) == 4) {
                    if (!memcmp(magic, ZX_APP_MAGIC, 4)) found = 1;
                    else if (!memcmp(magic, ZX_LIBRARY_MAGIC, 4)) found = 0;
                }
                fclose(probe);
            }
            free(path);
            if (found >= 0) return module_graph_load(g, id, found);
        }
        error(g, "module is absent from the configured roots: %s", id);
        return NULL;
    }
    for (size_t i = 0; i < g->image_count; i++)
        if (!strcmp(g->images[i]->module.id, id)) {
            if (app != 2 && g->images[i]->app != app) { error(g, "module kind conflict: %s", id); return NULL; }
            return g->images[i];
        }
    FILE *file = NULL;
    int mapped = 0;
    const unsigned char *memory = NULL;
    size_t memory_length = 0;
    for (size_t i = 0; i < g->mapping_count; i++) {
        if (strcmp(g->mappings[i].id, id)) continue;
        mapped = 1;
        if (app != 2 && g->mappings[i].app != app) {
            error(g, "cannot open mapped module: %s", id); return NULL;
        }
        if (g->mappings[i].bytes) {
            memory = g->mappings[i].bytes;
            memory_length = g->mappings[i].length;
        } else if (!(file = fopen(g->mappings[i].path, "rb"))) {
            error(g, "cannot open mapped module: %s", id); return NULL;
        }
        break;
    }
    for (size_t i = 0; !mapped && i < g->root_count; i++) {
        size_t size = strlen(g->roots[i]) + strlen(id) +
            sizeof "/." + sizeof(ZX_IMAGE_EXTENSION);
        char *path = malloc(size);
        if (!path) { error(g, "cannot allocate module path"); return NULL; }
        snprintf(path, size, "%s/%s." ZX_IMAGE_EXTENSION, g->roots[i], id);
        file = fopen(path, "rb");
        int saved = errno;
        free(path);
        if (file) break;
        if (saved != ENOENT && saved != ENOTDIR) {
            error(g, "cannot read module %s: %s", id, strerror(saved)); return NULL;
        }
    }
    if (!file && !memory) { error(g, "module is absent from the configured roots: %s", id); return NULL; }
    ModuleImage *image = calloc(1, sizeof *image);
    if (!image) goto invalid;
    image->app = app;
    if (memory) {
        image->length = memory_length;
        if (!(image->bytes = malloc(memory_length))) goto invalid;
        memcpy(image->bytes, memory, memory_length);
    } else {
        long size = -1;
        if (fseek(file, 0, SEEK_END) || (size = ftell(file)) < 9 || size > 16 * 1024 * 1024 ||
            fseek(file, 0, SEEK_SET) || !(image->bytes = malloc((size_t)size))) goto invalid;
        image->length = (size_t)size;
        if (fread(image->bytes, 1, image->length, file) != image->length || ferror(file)) goto invalid;
        fclose(file); file = NULL;
    }
    size_t at = 8;
    int real = memcmp(image->bytes, ZX_APP_MAGIC, 4) ? 0 : 1;
    if (memcmp(image->bytes, real ? ZX_APP_MAGIC : ZX_LIBRARY_MAGIC, 4) ||
        image->bytes[4] != (real ? ZX_APP_VERSION : ZX_LIBRARY_VERSION) ||
        (app != 2 && real != app) ||
        !module_read(&image->module, image->bytes, image->length, &at) ||
        strcmp(image->module.id, id) || (!real && (at + 1 != image->length || image->bytes[at] != REC_END))) goto invalid;
    image->app = real;
    ModuleImage **next = realloc(g->images, (g->image_count + 1) * sizeof *next);
    if (!next) goto invalid;
    g->images = next;
    g->images[g->image_count++] = image;
    return image;
invalid:
    if (file) fclose(file);
    if (image) { module_free(&image->module); free(image->bytes); free(image); }
    error(g, "invalid module image: %s", id);
    return NULL;
}

const Module *module_image_module(const ModuleImage *i) { return &i->module; }
const unsigned char *module_image_bytes(const ModuleImage *i, size_t *n) { *n = i->length; return i->bytes; }
const ModuleExport *module_export(const Module *m, const char *name) {
    for (size_t i = 0; i < m->export_count; i++)
        if (!strcmp(m->exports[i].name, name)) return &m->exports[i];
    return NULL;
}
const Module *module_graph_import(ModuleGraph *g, const Module *m, const char *name, int app) {
    for (size_t i = 0; i < m->import_count; i++)
        if ((m->imports[i].app == app || m->imports[i].app == 2) &&
            !strcmp(m->imports[i].name, name)) {
            ModuleImage *image = module_graph_load(g, m->imports[i].id, m->imports[i].app);
            return image ? &image->module : NULL;
        }
    error(g, "undeclared module import: %s", name);
    return NULL;
}

int module_graph_link(ModuleGraph *g, const Module *root) {
    /* Loading adds each image once. Iterate the growing image list instead of
     * recursively walking it so shared or cyclic library imports stay finite. */
    for (size_t i = 0; i < root->import_count; i++)
        if (!module_graph_load(g, root->imports[i].id, root->imports[i].app)) return 0;
    for (size_t i = 0; i < g->image_count; i++) {
        const Module *module = &g->images[i]->module;
        for (size_t j = 0; j < module->import_count; j++)
            if (!module_graph_load(g, module->imports[j].id, module->imports[j].app)) return 0;
    }
    return 1;
}
const char *module_graph_error(const ModuleGraph *g) { return g->error; }
size_t module_graph_count(const ModuleGraph *g) { return g->image_count; }
const Module *module_graph_module(const ModuleGraph *g, size_t i) {
    return i < g->image_count ? &g->images[i]->module : NULL;
}
