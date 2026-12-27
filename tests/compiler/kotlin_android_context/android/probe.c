#include "modules/host/android.h"
#include "zx/image.h"
#include "zx/runtime.h"
#include <android/asset_manager_jni.h>
#include <time.h>

void zx_private_storage_prepare(ZxRuntime *, void *);
void zx_activity_results_prepare(ZxRuntime *, void *);
void zx_pcm_prepare(ZxRuntime *, void *);
void zx_gatt_prepare(ZxRuntime *, void *);
void zx_broadcasts_prepare(ZxRuntime *, void *);

JNIEXPORT void JNICALL Java_org_ziranlang_kotlincontext_test_Probe_runImage(
    JNIEnv *env, jclass type, jobject application, jobject assets, jobject window) {
  (void)type;
  AAssetManager *manager = AAssetManager_fromJava(env, assets);
  AAsset *asset = AAssetManager_open(manager, window ? "activity.zx" : "app.zx",
                                     AASSET_MODE_BUFFER);
  const unsigned char *bytes = asset ? AAsset_getBuffer(asset) : NULL;
  ZxRuntime runtime = {0};
  char error[512] = "Cannot read app.zx";
  if (bytes && zx_protected_load(&runtime, bytes, AAsset_getLength(asset), error,
                                 sizeof error)) {
    ZxAndroidContext context = {env, application, window};
    if (window) {
      zx_activity_results_prepare(&runtime, &context);
    }
    zx_private_storage_prepare(&runtime, &context);
    zx_pcm_prepare(&runtime, &context);
    zx_gatt_prepare(&runtime, &context);
    zx_broadcasts_prepare(&runtime, &context);
    zx_start(&runtime);
    while (zx_async_pending(&runtime)) {
      if (!zx_async_pump(&runtime)) {
        double wait = zx_async_delay_ms(&runtime, 20);
        if (wait > 0) {
          nanosleep(&(struct timespec){0, (long)(wait * 1e6)}, NULL);
        }
      }
    }
  } else {
    (*env)->ThrowNew(env, (*env)->FindClass(env, "java/lang/IllegalArgumentException"),
                     error);
  }
  zx_dispose(&runtime);
  if (asset) {
    AAsset_close(asset);
  }
}
