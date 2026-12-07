#include "protocol.h"
#include "../host/services.h"
#include <jni.h>
#include <stdlib.h>

typedef struct { JavaVM *vm; jobject object; jmethodID call, close; } Http;
static JNIEnv *environment(Http *h, int *attached) {
  JNIEnv *env = NULL; *attached = 0;
  if ((*h->vm)->GetEnv(h->vm,(void **)&env,JNI_VERSION_1_6) == JNI_OK) return env;
  if ((*h->vm)->AttachCurrentThread(h->vm,&env,NULL) != JNI_OK) return NULL;
  *attached = 1; return env;
}
static ZxValue call(ZxRuntime *r, void *state, ZxValue request) {
  ZxHttpRequest q = {0};
  int valid = zx_http_request(r,request,&q); zx_http_request_free(&q);
  if (!valid) return zx_http_error(r,"request");
  Http *h = state; int attached;
  JNIEnv *env = environment(h,&attached);
  if (!env) return zx_http_error(r,"network");
  jstring input = (*env)->NewString(env,request.heap->text,(jsize)request.heap->length);
  jstring output = input ? (*env)->CallObjectMethod(env,h->object,h->call,input) : NULL;
  int failed = (*env)->ExceptionCheck(env);
  if (failed) (*env)->ExceptionClear(env);
  ZxValue reply;
  if (!failed && output) {
    const jchar *text = (*env)->GetStringChars(env,output,NULL);
    if (text) {
      reply = zx_string(r,text,(size_t)(*env)->GetStringLength(env,output));
      (*env)->ReleaseStringChars(env,output,text);
    } else { (*env)->ExceptionClear(env); reply = zx_http_error(r,"network"); }
  } else reply = zx_http_error(r,"network");
  if (input) (*env)->DeleteLocalRef(env,input);
  if (output) (*env)->DeleteLocalRef(env,output);
  if (attached) (*h->vm)->DetachCurrentThread(h->vm);
  return reply;
}
static void dispose(void *state) {
  Http *h = state; int attached;
  JNIEnv *env = environment(h,&attached);
  if (env) {
    (*env)->CallVoidMethod(env,h->object,h->close);
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    (*env)->DeleteGlobalRef(env,h->object);
    if (attached) (*h->vm)->DetachCurrentThread(h->vm);
  }
  free(h);
}
void zx_http_prepare(ZxRuntime *r, void *platform) {
  JNIEnv *env = platform;
  if (!env) zx_error("Android HTTP requires a JNI environment");
  Http *h = calloc(1,sizeof *h);
  if (!h || (*env)->GetJavaVM(env,&h->vm) != JNI_OK) zx_error("cannot initialize HTTP");
  jclass type = (*env)->FindClass(env,"com/ziran/modules/Http");
  if (!type) zx_error("HTTP module Java class is missing");
  jmethodID constructor = (*env)->GetMethodID(env,type,"<init>","()V");
  h->call = (*env)->GetMethodID(env,type,"call","(Ljava/lang/String;)Ljava/lang/String;");
  h->close = (*env)->GetMethodID(env,type,"close","()V");
  if (!constructor || !h->call || !h->close) zx_error("invalid HTTP module Java class");
  jobject object = (*env)->NewObject(env,type,constructor);
  if (!object) zx_error("cannot initialize HTTP");
  h->object = (*env)->NewGlobalRef(env,object);
  (*env)->DeleteLocalRef(env,object); (*env)->DeleteLocalRef(env,type);
  if (!h->object) zx_error("cannot initialize HTTP");
  zx_register_service(r,"http",call,h,dispose);
}
