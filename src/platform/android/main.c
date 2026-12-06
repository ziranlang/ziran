#include <android/asset_manager.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#include "bundle.h"
#include "bundle_format.h"
#include "data.h"
#include "module.h"
#include "platform/android/platform.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "ziran", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "ziran", __VA_ARGS__)

#define IMAGE_MAX (16 * 1024 * 1024)

static unsigned char bundle_data[512 * 1024];

static char *asset_id(const unsigned char *bytes, size_t length) {
    Module module;
    size_t at = 8;
    char *id;

    if (!module_read(&module, bytes, length, &at)) return NULL;
    id = strdup(module.id);
    module_free(&module);
    return id;
}

/* Module images ship as APK assets under modules/; ids come from the images. */
static int map_asset_modules(struct android_app *state, ModuleGraph *graph) {
    AAssetDir *dir = AAssetManager_openDir(state->activity->assetManager, "modules");
    int mapped = 0;
    const char *name;

    if (!dir) return 0;
    while ((name = AAssetDir_getNextFileName(dir))) {
        size_t path_length = strlen(name) + 9;
        char *path = malloc(path_length);
        AAsset *asset;
        off_t length;
        unsigned char *bytes;
        int got;

        if (!path) {
            LOGE("out of memory");
            break;
        }
        snprintf(path, path_length, "modules/%s", name);
        asset = AAssetManager_open(state->activity->assetManager, path,
                                   AASSET_MODE_BUFFER);
        free(path);
        if (!asset) {
            LOGE("cannot open module asset %s", name);
            break;
        }
        length = AAsset_getLength(asset);
        bytes = malloc(length > 0 ? (size_t)length : 1);
        got = (length > 0 && length <= IMAGE_MAX)
            ? AAsset_read(asset, bytes, (size_t)length) : -1;
        AAsset_close(asset);
        if (got != (int)length) {
            free(bytes);
            LOGE("cannot read module asset %s", name);
            break;
        }
        if (memcmp(bytes, ZX_APP_MAGIC, 4) && memcmp(bytes, ZX_LIBRARY_MAGIC, 4)) {
            free(bytes);
            LOGE("skipping %s: not a ZX image", name);
            continue;
        }
        char *id = asset_id(bytes, (size_t)length);
        int ok = id && module_graph_map_memory(graph, id,
            memcmp(bytes, ZX_APP_MAGIC, 4) == 0, bytes, (size_t)length);
        free(id);
        free(bytes);
        if (!ok) {
            LOGE("cannot map module asset %s: %s", name, module_graph_error(graph));
            break;
        }
        mapped++;
    }
    AAssetDir_close(dir);
    return mapped;
}

void android_main(struct android_app *state) {
    AAsset *asset;
    off_t len;
    int got;

    platform_android_set_app(state);
    asset = AAssetManager_open(state->activity->assetManager, "app.zx",
                               AASSET_MODE_BUFFER);
    if (!asset) {
        LOGE("missing app.zx");
        return;
    }
    len = AAsset_getLength(asset);
    if (len <= 0 || len > (off_t)sizeof bundle_data) {
        LOGE("bad bundle length %ld", (long)len);
        AAsset_close(asset);
        return;
    }
    got = AAsset_read(asset, bundle_data, (size_t)len);
    AAsset_close(asset);
    if (got != (int)len) {
        LOGE("short bundle read");
        return;
    }

    ModuleGraph *graph = module_graph_new();
    if (graph && map_asset_modules(state, graph)) {
        const char *data_root = state->activity->internalDataPath;
        size_t at = 8;
        Module module;
        char *id = NULL;
        ModuleImage *image;
        size_t image_length = 0;
        const unsigned char *image_bytes;
        int status;

        if (module_read(&module, bundle_data, (size_t)len, &at)) {
            id = strdup(module.id);
            module_free(&module);
        }
        int mapped = id && module_graph_map_memory(graph, id, 1, bundle_data,
                                                   (size_t)len);
        image = mapped ? module_graph_load(graph, id, 1) : NULL;
        image_bytes = image ? module_image_bytes(image, &image_length) : NULL;
        if (!image_bytes || !data_root || !*data_root) {
            LOGE("graph run failed: %s", module_graph_error(graph));
            free(id);
            module_graph_free(graph);
            return;
        }
        status = bundle_app_run(graph, image_bytes, image_length, &data_posix,
                                data_root);
        free(id);
        module_graph_free(graph);
        LOGI("bundle returned %d", status);
        return;
    }
    if (graph) module_graph_free(graph);
    bundle_run_memory(bundle_data, (size_t)len);
    LOGI("bundle returned");
}
