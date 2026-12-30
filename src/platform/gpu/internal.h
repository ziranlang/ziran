#ifndef ZIRAN_GPU_INTERNAL_H
#define ZIRAN_GPU_INTERNAL_H
#include "scene.h"
#include "../../ui/effect.h"
#include <stdlib.h>
#define GPU_MAX_CLIPS 16
#define GPU_MAX_GROUPS 32
#define GPU_ATLAS_EDGE 1024
#define GPU_ATLAS_ITEM 256
#define GPU_THUMBNAIL_PIXELS 16384

typedef struct {
  float inverse[6], box[4], radius, kind;
} GpuClip;

typedef struct {
  float position[2], local[2], uv[2], color[4], box[4], params[4];
} GpuVertex;

enum { GPU_DRAW, GPU_GROUP_BEGIN, GPU_GROUP_END, GPU_THREE };

typedef struct {
  int kind, texture, first, count, clip_count, end;
  int dirty;           /* refresh keys and geometry before drawing */
  int translated_fill; /* solid or color texture with only a translation */
  int simple;     /* upright quads without corners or borders, whatever clips them */
  GpuClip *clips; /* its own slice of the scene clips */
  float bounds[4], extent[4];
  int stretched; /* a group's end that shows it in strips at fixed places */
  /* What a group does with its layer, and in layout units of the window its standard
   * deviation and the way of its shadow. */
  const AppEffect *effect;
  float sigma, shift[2];
  void *three;
  float three_dpr;
  int three_single_sample;
  int three_multisample;
  int width, height;
} GpuBatch;

typedef struct {
  uint64_t key, source;
  float bounds[4];
} GpuQuad;

/* Native provider fragment images carry a repeatable RGBA lookup texture,
 * 20 vec4 parameters (native floats) and a NUL-terminated GLES 3 function
 * vec4 shade(vec2 uv, vec2 extent) returning premultiplied color. */
typedef struct {
  float params[20][4];
  char source[];
} GpuFragment;

struct GpuImage {
  GpuFragment *fragment;
  unsigned char *pixels; /* NULL once a texture has replaced them */
  int width, height, mask, references;
  int renewable, lost;
  uint64_t id;
  int seen[4]; /* the pixels that aren't empty: left, top, right and bottom */
};

enum { GPU_TEXTURE_BUCKETS = 256 };

typedef struct {
  unsigned char *pixels;
  int width, height, mask;
  uint64_t hash, id;
  GpuImage *image;
  int next;       /* next texture in the capture bucket, one-based */
  int glyph_page; /* packed UVs are local to this capture */
} GpuTexture;

/* The commands of one moving transform group. */
typedef struct {
  int first, end;  /* its batches */
  int clips;       /* clips around the group, which stay in place */
  int fade;        /* the batch opening its opacity group, or -1 */
  float outer[6];  /* its enclosing coordinates */
  int pose, count; /* its places in GpuScene.poses */
  uint64_t owners;
  int follows;                   /* a finger, as GpuScene.follow says */
  int axis, offset, least, most; /* captured scroll range, axis 4 or 5 for a list */
  float thumb[2];                /* for a scrollbar sharing the list's poses */
  AppPose now;                   /* the place its vertices have */
} GpuMotion;

/* Quads that appear or disappear from one moment to another. */
typedef struct {
  int first, count; /* vertices */
  double from, to;
  int out, batch;
  float color[4], opacity; /* the one its vertices have */
} GpuFade;

struct GpuScene {
  uint64_t id;
  uint64_t fade_base;  /* preceding scene ID when only fade colors changed */
  uint64_t capture_id; /* unchanged as the renderer moves this capture */
  double time;
  int width, height;
  int stretched; /* a group shows its contents elsewhere than they are drawn */
  float background[4];
  GpuVertex *vertices;
  size_t vertex_count, vertex_capacity;
  GpuQuad *quads;
  size_t quad_capacity;
  GpuBatch *batches;
  size_t batch_count, batch_capacity;
  GpuClip *clips;
  size_t clip_count, clip_capacity;
  GpuTexture *textures;
  size_t texture_count, texture_capacity;
  GpuMotion *motions;
  size_t motion_count, motion_capacity;
  GpuFade *fades;
  size_t fade_count, fade_capacity;
  AppFollow follow;
  AppGlide glide;
  int glide_list; /* one-based motion index of the finger's released list */
  AppPose *poses;
  size_t pose_count, pose_capacity;
  void *placed;
  size_t placed_capacity;
  void *glyph_keys;
  size_t glyph_keys_capacity;
  GpuCapture capture;
};

/* Only for the thread that draws: the texture of IMAGE is ready. */
static inline void gpu_image_uploaded(GpuImage *image) {
  free(image->pixels);
  image->pixels = NULL;
}

/* Only for the thread that draws: the texture of IMAGE is gone. */
static inline void gpu_image_lost(GpuImage *image) {
  if (!image->pixels) {
    __atomic_store_n(&image->lost, 1, __ATOMIC_RELEASE);
  }
}

static inline int gpu_image_shared(const GpuImage *image) {
  return __atomic_load_n(&image->references, __ATOMIC_ACQUIRE) > 1;
}

static inline size_t gpu_pixel_bytes(int mask) {
  return mask == GPU_MASK ? 1 : 4;
}

/* The layout units the target shows: a window 1001 pixels wide at 125 % shows 800.8
 * of the scene's 801, so one layout unit stays exactly 1.25 pixels. */
static inline void gpu_scene_span(const GpuScene *s, float span[2]) {
  int exact = s->capture.output_width > 0 && s->capture.output_height > 0;
  span[0] = exact ? s->capture.output_width / s->capture.scale : (float)s->width;
  span[1] = exact ? s->capture.output_height / s->capture.scale : (float)s->height;
}
#endif
