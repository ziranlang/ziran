#include <android/asset_manager.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <stddef.h>
#include <sys/types.h>

#include "bundle.h"
#include "platform/android/platform.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "tao", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "tao", __VA_ARGS__)

static unsigned char bundle_data[512 * 1024];

void android_main(struct android_app *state) {
    AAsset *asset;
    off_t len;
    int got;

    platform_android_set_app(state);
    asset = AAssetManager_open(state->activity->assetManager, "app.tao",
                               AASSET_MODE_BUFFER);
    if (!asset) {
        LOGE("missing app.tao");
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

    bundle_run_memory(bundle_data, (size_t)len);
    LOGI("bundle returned");
}
