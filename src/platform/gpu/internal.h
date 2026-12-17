#ifndef ZIRAN_GPU_INTERNAL_H
#define ZIRAN_GPU_INTERNAL_H
#include "scene.h"
#define GPU_MAX_CLIPS 16
#define GPU_MAX_GROUPS 32
#define GPU_ATLAS_EDGE 1024
#define GPU_ATLAS_ITEM 256

typedef struct {
  float inverse[6], box[4], radius, kind;
} GpuClip;

typedef struct {
  float position[2], local[2], uv[2], color[4], box[4], params[4];
} GpuVertex;

enum { GPU_DRAW, GPU_GROUP_BEGIN, GPU_GROUP_END, GPU_THREE };

typedef struct {
  int kind, texture, first, count, clip_count, simple, end;
  GpuClip clips[GPU_MAX_CLIPS];
  float bounds[4], extent[4];
  void *three;
  int width, height;
} GpuBatch;

typedef struct {
  uint64_t key, source;
  float bounds[4];
} GpuQuad;

struct GpuImage {
  unsigned char *pixels;
  int width, height, mask, references;
  uint64_t id;
};

typedef struct {
  unsigned char *pixels;
  int width, height, mask;
  uint64_t hash, id;
  GpuImage *image;
} GpuTexture;

struct GpuScene {
  uint64_t id;
  int width, height;
  float background[4];
  GpuVertex *vertices;
  size_t vertex_count, vertex_capacity;
  GpuQuad *quads;
  size_t quad_capacity;
  GpuBatch *batches;
  size_t batch_count, batch_capacity;
  GpuTexture *textures;
  size_t texture_count, texture_capacity;
  void *placed;
  size_t placed_capacity;
  void *glyph_keys;
  size_t glyph_keys_capacity;
  GpuCapture capture;
};
#endif
