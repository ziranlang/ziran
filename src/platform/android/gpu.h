#ifndef ZIRAN_ANDROID_GPU_H
#define ZIRAN_ANDROID_GPU_H
#include <jni.h>
#include "../gpu/scene.h"
#include "input_timing.h"
void android_gpu_surface(JNIEnv *, jobject);
#if ZIRAN_ANDROID_INPUT_TIMING
void android_gpu_submit(GpuScene *, uint64_t input_frame);
#else
void android_gpu_submit(GpuScene *);
#endif
int android_gpu_presented(int width, int height);
void android_gpu_stop(void);
#endif
