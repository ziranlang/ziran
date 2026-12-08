#include "android.h"
#include <stdlib.h>

static JNIEnv *environment(ZxJavaService *h, int *attached) {
  JNIEnv *env = NULL;
  *attached = 0;
  if ((*h->vm)->GetEnv(h->vm, (void **)&env, JNI_VERSION_1_6) == JNI_OK) {
    return env;
  }
  if ((*h->vm)->AttachCurrentThread(h->vm, &env, NULL) != JNI_OK) {
    return NULL;
  }
  *attached = 1;
  return env;
}

ZxValue zx_java_call(ZxRuntime *r, ZxJavaService *h, ZxValue request) {
  int attached;
  JNIEnv *env = environment(h, &attached);
  if (!env) {
    return zx_void();
  }
  jstring input =
      (*env)->NewString(env, request.heap->text, (jsize)request.heap->length);
  jstring output =
      input ? (*env)->CallObjectMethod(env, h->object, h->call, input) : NULL;
  int failed = (*env)->ExceptionCheck(env);
  if (failed) {
    (*env)->ExceptionClear(env);
  }
  ZxValue reply = zx_void();
  if (!failed && output) {
    const jchar *text = (*env)->GetStringChars(env, output, NULL);
    if (text) {
      reply = zx_string(r, text, (size_t)(*env)->GetStringLength(env, output));
      (*env)->ReleaseStringChars(env, output, text);
    } else if ((*env)->ExceptionCheck(env)) {
      (*env)->ExceptionClear(env);
    }
  }
  if (input) {
    (*env)->DeleteLocalRef(env, input);
  }
  if (output) {
    (*env)->DeleteLocalRef(env, output);
  }
  if (attached) {
    (*h->vm)->DetachCurrentThread(h->vm);
  }
  return reply;
}

void zx_java_dispose(void *state) {
  ZxJavaService *h = state;
  int attached;
  JNIEnv *env = environment(h, &attached);
  if (env) {
    (*env)->CallVoidMethod(env, h->object, h->close);
    if ((*env)->ExceptionCheck(env)) {
      (*env)->ExceptionClear(env);
    }
    (*env)->DeleteGlobalRef(env, h->object);
    if (attached) {
      (*h->vm)->DetachCurrentThread(h->vm);
    }
  }
  free(h);
}

ZxJavaService *zx_java_service(void *platform, const char *name) {
  ZxAndroidContext *context = platform;
  JNIEnv *env = context ? context->env : NULL;
  if (!env) {
    zx_error("Android Java service requires a JNI context");
  }
  ZxJavaService *h = calloc(1, sizeof *h);
  if (!h || (*env)->GetJavaVM(env, &h->vm) != JNI_OK) {
    zx_error("cannot initialize Java service");
  }
  jclass type = (*env)->FindClass(env, name);
  if (!type) {
    zx_error("Java service class is missing: %s", name);
  }
  jmethodID constructor =
      (*env)->GetMethodID(env, type, "<init>", "(Landroid/app/Activity;)V");
  h->call =
      (*env)->GetMethodID(env, type, "call", "(Ljava/lang/String;)Ljava/lang/String;");
  h->close = (*env)->GetMethodID(env, type, "close", "()V");
  if (!constructor || !h->call || !h->close) {
    zx_error("invalid Java service class: %s", name);
  }
  jobject object = (*env)->NewObject(env, type, constructor, context->activity);
  if (!object) {
    zx_error("cannot initialize Java service: %s", name);
  }
  h->object = (*env)->NewGlobalRef(env, object);
  (*env)->DeleteLocalRef(env, object);
  (*env)->DeleteLocalRef(env, type);
  if (!h->object) {
    zx_error("cannot retain Java service: %s", name);
  }
  return h;
}
