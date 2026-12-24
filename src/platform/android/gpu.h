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
/* Rasters a page an app prepared while nobody sees it, offscreen. Takes the
 * scene over and frees it, on the render thread. */
void android_gpu_warm(GpuScene *);
/* The time between two display frames, in milliseconds. */
void android_gpu_interval(double);
/* Views that OWNER drives stop until the next scene. Returns the moment they show. */
double android_gpu_hold(int owner);
/* A touch at TIME stops what glides, until the first scene after the runtime took it.
 */
void android_gpu_hold_glide(double time);
void android_gpu_touch_done(void);
/* Where a finger is, on the thread that hears of it first. */
void android_gpu_finger(const GpuFinger *);
int android_gpu_presented(int width, int height);
/* Asks for a new scene: pictures of the last one went with the graphics context.
 * Called on the render thread. */
extern void (*android_gpu_ask)(void);
/* A 3D scene of the picture being drawn isn't complete: its textures are uploaded
 * between pictures, and then it is drawn again. Called on the render thread. */
void android_gpu_unfinished(void);
/* Called by the shader worker. Retry if the render queue is full. */
int android_gpu_programs_ready(void);
/* Frees the images and textures that no picture shows. */
void android_gpu_trim(void);
/* A page with 3D scenes was left: frees what they held, after the next picture. */
void android_gpu_settle(void);
void android_gpu_stop(void);
#endif
