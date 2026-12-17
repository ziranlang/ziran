#ifndef ZIRAN_ANDROID_GPU_H
#define ZIRAN_ANDROID_GPU_H
#include <jni.h>
#include "../gpu/scene.h"
void android_gpu_surface(JNIEnv *, jobject);
void android_gpu_submit(GpuScene *);
void android_gpu_stop(void);
#endif
