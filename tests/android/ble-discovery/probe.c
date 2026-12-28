#include "modules/host/android.h"
#include "zx/image.h"
#include <android/asset_manager_jni.h>

void zx_private_storage_prepare(ZxRuntime *, void *);
void zx_location_settings_prepare(ZxRuntime *, void *);
void zx_gatt_prepare(ZxRuntime *, void *);
void zx_ble_discovery_prepare(ZxRuntime *, void *);

JNIEXPORT jint JNICALL Java_org_ziranlang_discovery_test_Probe_settings(
    JNIEnv *env, jclass type, jobject app, jobject assets) {
  (void)type;
  AAssetManager *manager = AAssetManager_fromJava(env, assets);
  AAsset *image = AAssetManager_open(manager, "discovery.zx", AASSET_MODE_BUFFER);
  if (!image) {
    return -1;
  }
  ZxRuntime runtime = {0};
  char error[512];
  int code = -2;
  const void *bytes = AAsset_getBuffer(image);
  if (bytes && zx_protected_load(&runtime, bytes, AAsset_getLength(image), error,
                                 sizeof error)) {
    ZxAndroidContext context = {env, app, NULL};
    zx_private_storage_prepare(&runtime, &context);
    zx_location_settings_prepare(&runtime, &context);
    zx_gatt_prepare(&runtime, &context);
    zx_ble_discovery_prepare(&runtime, &context);
    ZxValue value = zx_start(&runtime);
    if (value.type == ZX_NUMBER) {
      code = (int)value.number;
    }
  }
  zx_dispose(&runtime);
  AAsset_close(image);
  return code;
}
