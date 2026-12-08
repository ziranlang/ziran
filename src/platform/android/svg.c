#include "svg.h"
#include "../../ui/svg.h"
#include "../../zx/runtime.h"
#include <limits.h>
#include <stdlib.h>

void android_svg_draw(JNIEnv *env, jobject activity, jmethodID draw, jobject canvas,
                      const AppImage *image) {
  _Static_assert(sizeof(SvgPoint) == 3 * sizeof(jfloat), "SVG point wire layout");
  const SvgImage *svg = image->svg;
  size_t length = 0;
  for (size_t i = 0; i < svg->count; i++) {
    length += 4 + svg->paths[i].count * 3;
  }
  if (length > INT_MAX || svg->count > INT_MAX / 4) {
    zx_error("SVG geometry is too large");
  }
  jfloatArray geometry = (*env)->NewFloatArray(env, (jsize)length);
  jintArray colors = (*env)->NewIntArray(env, (jsize)svg->count * 4);
  if (!geometry || !colors) {
    return;
  }
  size_t offset = 0;
  for (size_t i = 0; i < svg->count; i++) {
    const SvgPath *p = &svg->paths[i];
    jfloat header[] = {(float)p->count, (float)p->ellipse, (float)p->closed,
                       p->stroke_width};
    jint style[] = {(jint)p->fill, (jint)p->stroke, p->cap, p->join};
    (*env)->SetFloatArrayRegion(env, geometry, (jsize)offset, 4, header);
    offset += 4;
    (*env)->SetFloatArrayRegion(env, geometry, (jsize)offset, (jsize)p->count * 3,
                                (const jfloat *)p->points);
    offset += p->count * 3;
    (*env)->SetIntArrayRegion(env, colors, (jsize)i * 4, 4, style);
    if ((*env)->ExceptionCheck(env)) {
      break;
    }
  }
  if (!(*env)->ExceptionCheck(env)) {
    (*env)->CallVoidMethod(env, activity, draw, canvas, geometry, colors, image->x,
                           image->y, image->w, image->h);
  }
  (*env)->DeleteLocalRef(env, geometry);
  (*env)->DeleteLocalRef(env, colors);
}
