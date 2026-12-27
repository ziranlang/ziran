#include "modules/host/android.h"
#include "zx/image.h"
#include <android/asset_manager_jni.h>

void zx_barcode_prepare(ZxRuntime *, void *);
void zx_crypto_register(ZxRuntime *, void *);

JNIEXPORT jint JNICALL Java_org_ziranlang_barcode_test_Probe_runImage(JNIEnv *env,
                                                                      jclass type,
                                                                      jobject app,
                                                                      jobject assets) {
  (void)type;
  AAssetManager *manager = AAssetManager_fromJava(env, assets);
  AAsset *asset = AAssetManager_open(manager, "app.zx", AASSET_MODE_BUFFER);
  if (!asset) {
    return -2;
  }
  ZxRuntime runtime = {0};
  char error[512];
  int code = -3;
  const unsigned char *bytes = AAsset_getBuffer(asset);
  if (bytes && zx_protected_load(&runtime, bytes, AAsset_getLength(asset), error,
                                 sizeof error)) {
    ZxAndroidContext context = {env, app, NULL};
    zx_barcode_prepare(&runtime, &context);
    zx_crypto_register(&runtime, &context);
    ZxValue value = zx_start(&runtime);
    code = value.type == ZX_NUMBER ? (int)value.number : -4;
  }
  zx_dispose(&runtime);
  AAsset_close(asset);
  return code;
}
