#include "svg.h"
#include "../../ui/svg.h"
#include "../../zx/runtime.h"
#include <limits.h>
#include <string.h>

/* Layout can replace or mutate the SVG at the same address. Match the exact
 * transformed wire data, never a scene pointer. Placement is a draw argument.
 * Keep only small icons on the UI thread, until eviction or activity stop. */
enum { ICON_SLOTS = 16, ICON_FLOATS = 320, ICON_STYLES = 32 };

typedef struct {
  jfloat points[ICON_FLOATS];
  jint styles[ICON_STYLES];
  size_t length, count;
  jfloatArray geometry;
  jintArray colors;
} Icon;

static Icon icons[ICON_SLOTS];
static unsigned next_icon;

static void drop_icon(JNIEnv *env, Icon *icon) {
  if (icon->geometry) {
    (*env)->DeleteGlobalRef(env, icon->geometry);
    (*env)->DeleteGlobalRef(env, icon->colors);
    icon->geometry = NULL;
    icon->colors = NULL;
  }
}

void android_svg_close(JNIEnv *env) {
  for (unsigned i = 0; i < ICON_SLOTS; i++) {
    drop_icon(env, &icons[i]);
  }
  next_icon = 0;
}

/* Pack small icons for a single transfer per array. Stream larger drawings
 * straight into the Java arrays without a second full-size native copy. */
static void encode(JNIEnv *env, const SvgImage *svg, Icon *packed, jfloatArray geometry,
                   jintArray colors) {
  _Static_assert(sizeof(SvgPoint) == 3 * sizeof(jfloat), "SVG point wire layout");
  size_t offset = 0;
  for (size_t i = 0; i < svg->count; i++) {
    const SvgPath *p = &svg->paths[i];
    jfloat header[] = {(float)p->count, (float)p->ellipse, (float)p->closed,
                       p->stroke_width};
    jint style[] = {(jint)p->fill, (jint)p->stroke, p->cap, p->join};
    if (packed) {
      memcpy(packed->points + offset, header, sizeof header);
      memcpy(packed->points + offset + 4, p->points, p->count * sizeof *p->points);
      memcpy(packed->styles + i * 4, style, sizeof style);
    } else {
      (*env)->SetFloatArrayRegion(env, geometry, (jsize)offset, 4, header);
      (*env)->SetFloatArrayRegion(env, geometry, (jsize)offset + 4, (jsize)p->count * 3,
                                  (const jfloat *)p->points);
      (*env)->SetIntArrayRegion(env, colors, (jsize)i * 4, 4, style);
      if ((*env)->ExceptionCheck(env)) {
        return;
      }
    }
    offset += 4 + p->count * 3;
  }
}

static void retain_icon(JNIEnv *env, const Icon *data, jfloatArray geometry,
                        jintArray colors) {
  jfloatArray g = (*env)->NewGlobalRef(env, geometry);
  if (!g) {
    return;
  }
  jintArray c = (*env)->NewGlobalRef(env, colors);
  if (!c) {
    (*env)->DeleteGlobalRef(env, g);
    return;
  }
  Icon *icon = &icons[next_icon];
  drop_icon(env, icon);
  icon->geometry = g;
  icon->colors = c;
  icon->length = data->length;
  icon->count = data->count;
  memcpy(icon->points, data->points, data->length * sizeof *data->points);
  memcpy(icon->styles, data->styles, data->count * sizeof *data->styles);
  next_icon = (next_icon + 1) % ICON_SLOTS;
}

void android_svg_draw(JNIEnv *env, jobject activity, jmethodID draw, jobject canvas,
                      const AppImage *image) {
  const SvgImage *svg = image->svg;
  if (svg->count > INT_MAX / 4) {
    zx_error("SVG geometry is too large");
  }
  size_t count = 4 * svg->count, length = count;
  for (size_t i = 0; i < svg->count; i++) {
    if (svg->paths[i].count > (INT_MAX - length) / 3) {
      zx_error("SVG geometry is too large");
    }
    length += svg->paths[i].count * 3;
  }
  int small = length <= ICON_FLOATS && count <= ICON_STYLES;
  Icon data;
  if (small) {
    data.length = length;
    data.count = count;
    encode(env, svg, &data, NULL, NULL);
    for (unsigned i = 0; i < ICON_SLOTS; i++) {
      const Icon *icon = &icons[i];
      if (icon->geometry && icon->length == length && icon->count == count &&
          !memcmp(icon->points, data.points, length * sizeof *data.points) &&
          !memcmp(icon->styles, data.styles, count * sizeof *data.styles)) {
        (*env)->CallVoidMethod(env, activity, draw, canvas, icon->geometry,
                               icon->colors, image->x, image->y, image->w, image->h);
        return;
      }
    }
  }
  jfloatArray geometry = (*env)->NewFloatArray(env, (jsize)length);
  if (!geometry) {
    return;
  }
  jintArray colors = (*env)->NewIntArray(env, (jsize)count);
  if (!colors) {
    (*env)->DeleteLocalRef(env, geometry);
    return;
  }
  if (small) {
    (*env)->SetFloatArrayRegion(env, geometry, 0, (jsize)length, data.points);
    (*env)->SetIntArrayRegion(env, colors, 0, (jsize)count, data.styles);
    if (!(*env)->ExceptionCheck(env)) {
      retain_icon(env, &data, geometry, colors);
    }
  } else {
    encode(env, svg, NULL, geometry, colors);
  }
  if (!(*env)->ExceptionCheck(env)) {
    (*env)->CallVoidMethod(env, activity, draw, canvas, geometry, colors, image->x,
                           image->y, image->w, image->h);
  }
  (*env)->DeleteLocalRef(env, geometry);
  (*env)->DeleteLocalRef(env, colors);
}
