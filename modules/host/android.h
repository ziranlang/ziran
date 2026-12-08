#ifndef ZIRAN_HOST_ANDROID_H
#define ZIRAN_HOST_ANDROID_H
#include "services.h"
#include <jni.h>

// Borrowed during prepare only. Providers retain their own global references.
typedef struct {
  JNIEnv *env;
  jobject activity;
} ZxAndroidContext;

typedef struct {
  JavaVM *vm;
  jobject object;
  jmethodID call, close;
} ZxJavaService;

ZxJavaService *zx_java_service(void *, const char *);
ZxValue zx_java_call(ZxRuntime *, ZxJavaService *, ZxValue);
void zx_java_dispose(void *);
#endif
