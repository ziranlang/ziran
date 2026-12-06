#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bundle.h"
#include "bundle_format.h"
#include "data.h"
#include "module.h"

#define IMAGE_MAX (16 * 1024 * 1024)

static void usage(const char *prog) {
    fprintf(stderr, "usage: %s app.zx [--module id=image]... [--data-root dir]\n", prog);
    exit(1);
}

static char *image_id(const unsigned char *bytes, size_t len) {
    Module module;
    size_t at = 8;
    char *id;

    if (!module_read(&module, bytes, len, &at)) return NULL;
    id = strdup(module.id);
    module_free(&module);
    return id;
}

static int run_graph(const char *file, ModuleGraph *graph, const char *data_root) {
    unsigned char *bytes;
    size_t len = 0;
    char *id;
    ModuleImage *image;
    FILE *f = fopen(file, "rb");

    if (!f) {
        perror(file);
        return 1;
    }
    bytes = malloc(IMAGE_MAX);
    if (!bytes || !(len = fread(bytes, 1, IMAGE_MAX, f)) || ferror(f) ||
        getc(f) != EOF) {
        fprintf(stderr, "%s: cannot read image\n", file);
        fclose(f);
        free(bytes);
        return 1;
    }
    fclose(f);
    id = image_id(bytes, len);
    if (!id) {
        fprintf(stderr, "%s: image has no module id\n", file);
        free(bytes);
        return 1;
    }
    image = module_graph_load(graph, id, 1);
    if (!image) {
        fprintf(stderr, "%s\n", module_graph_error(graph));
        free(id);
        free(bytes);
        return 1;
    }
    size_t n = 0;
    const unsigned char *image_bytes = module_image_bytes(image, &n);
    int status = bundle_app_run(graph, image_bytes, n, &data_posix, data_root);
    free(id);
    free(bytes);
    return status;
}

int main(int argc, char **argv) {
    const char *file = NULL;
    const char *data_root = NULL;
    ModuleGraph *graph = module_graph_new();
    int mapped = 0;

    if (!graph) return 1;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--module") && i + 1 < argc) {
            char *spec = argv[++i];
            char *eq = strchr(spec, '=');
            const char *path;
            unsigned char magic[4];
            int app;
            FILE *f;
            if (!eq) usage(argv[0]);
            *eq = 0;
            path = eq + 1;
            f = fopen(path, "rb");
            if (!f || fread(magic, 1, 4, f) != 4) {
                fprintf(stderr, "cannot read image %s\n", path);
                return 1;
            }
            fclose(f);
            app = memcmp(magic, ZX_APP_MAGIC, 4) == 0;
            if (!app && memcmp(magic, ZX_LIBRARY_MAGIC, 4) != 0) {
                fprintf(stderr, "%s: not a ZX image\n", path);
                return 1;
            }
            if (!module_graph_map(graph, spec, app, path)) {
                fprintf(stderr, "%s\n", module_graph_error(graph));
                return 1;
            }
            mapped++;
        } else if (!strcmp(argv[i], "--data-root") && i + 1 < argc) {
            data_root = argv[++i];
        } else if (!file) {
            file = argv[i];
        } else {
            usage(argv[0]);
        }
    }
    if (!file) usage(argv[0]);
    if (mapped) {
        char default_root[512];
        if (!data_root) {
            const char *xdg = getenv("XDG_DATA_HOME");
            const char *home = getenv("HOME");
            if (xdg && *xdg) snprintf(default_root, sizeof default_root, "%s/ziran", xdg);
            else if (home) snprintf(default_root, sizeof default_root, "%s/.local/share/ziran", home);
            else return bundle_run(file);
            data_root = default_root;
        }
        return run_graph(file, graph, data_root);
    }
    return bundle_run(file);
}
