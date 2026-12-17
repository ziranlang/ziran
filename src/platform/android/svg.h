#ifndef ZIRAN_ANDROID_SVG_H
#define ZIRAN_ANDROID_SVG_H
#include <jni.h>
#include "../../app.h"
void android_svg_draw(JNIEnv *, jobject activity, jmethodID draw, jobject canvas,
                      const AppImage *);
void android_svg_close(JNIEnv *);
#endif
