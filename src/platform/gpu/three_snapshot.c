#include "three_snapshot.h"
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

typedef struct Block {
  void *data;
  struct Block *next;
} Block;

typedef struct {
  Scene3d scene;
  Block *blocks;
  int failed;
  GpuThreeDecoder decode;
} Snapshot;

static const char raw_mime[] = "application/x-ziran-owned-rgba";

static void *own(Snapshot *s, void *p) {
  if (!p) {
    s->failed = 1;
    return NULL;
  }
  Block *b = malloc(sizeof *b);
  if (!b) {
    free(p);
    s->failed = 1;
    return NULL;
  }
  *b = (Block){p, s->blocks};
  s->blocks = b;
  return p;
}

static void *copy(Snapshot *s, const void *p, size_t count, size_t size) {
  if (!count || !p) {
    return NULL;
  }
  if (count > SIZE_MAX / size) {
    s->failed = 1;
    return NULL;
  }
  void *q = own(s, malloc(count * size));
  if (q) {
    memcpy(q, p, count * size);
  }
  return q;
}

static const char *text(Snapshot *s, const char *p) {
  return p ? copy(s, p, strlen(p) + 1, 1) : NULL;
}

static AppImage image(Snapshot *s, AppImage src) {
  AppImage dst = src;
  dst.bytes = NULL;
  dst.mime = NULL;
  dst.svg = NULL;
  dst.scene3d = NULL;
  dst.load = NULL;
  dst.result = NULL;
  dst.source = NULL;
  dst.length = 0;
  dst.resource = 0;
  dst.paged = 0;
  int w = 0, h = 0;
  unsigned char *rgba = s->decode ? s->decode(&src, &w, &h) : NULL;
  if (!rgba || w <= 0 || h <= 0 || (size_t)w > SIZE_MAX / 4 / (size_t)h) {
    free(rgba);
    s->failed = 1;
    return dst;
  }
  dst.bytes = own(s, rgba);
  dst.length = (size_t)w * h * 4;
  dst.mime = raw_mime;
  dst.natural_w = w;
  dst.natural_h = h;
  dst.natural_checked = 1;
  return dst;
}

unsigned char *gpu_three_snapshot_decode(const AppImage *im, int *w, int *h) {
  if (!im || !im->mime || strcmp(im->mime, raw_mime) || !im->bytes ||
      im->natural_w <= 0 || im->natural_h <= 0 ||
      (size_t)im->natural_w > SIZE_MAX / 4 / (size_t)im->natural_h ||
      im->length != (size_t)im->natural_w * im->natural_h * 4) {
    return NULL;
  }
  unsigned char *p = malloc(im->length);
  if (!p) {
    return NULL;
  }
  memcpy(p, im->bytes, im->length);
  *w = im->natural_w;
  *h = im->natural_h;
  return p;
}

void gpu_three_snapshot_destroy(Scene3d *scene) {
  if (!scene) {
    return;
  }
  Snapshot *s = (Snapshot *)scene;
  Block *b = s->blocks;
  while (b) {
    Block *next = b->next;
    free(b->data);
    free(b);
    b = next;
  }
  free(s);
}

Scene3d *gpu_three_snapshot(const Scene3d *src, GpuThreeDecoder decode) {
  if (!src || (src->draw_count && !src->draws) || (src->light_count && !src->lights)) {
    return NULL;
  }
  Snapshot *s = calloc(1, sizeof *s);
  if (!s) {
    return NULL;
  }
  s->scene = *src;
  s->decode = decode;
  s->scene.draws = copy(s, src->draws, src->draw_count, sizeof(Scene3dDraw));
  s->scene.lights = copy(s, src->lights, src->light_count, sizeof(Scene3dLight));
  if (s->failed) {
    goto fail;
  }
  for (size_t i = 0; i < src->draw_count && !s->failed; i++) {
    Scene3dDraw *d = &s->scene.draws[i];
    const Scene3dDraw *from = &src->draws[i];
    if (!from->geometry || !from->material) {
      s->failed = 1;
      break;
    }
    size_t previous;
    for (previous = 0; previous < i; previous++) {
      if (src->draws[previous].geometry == from->geometry) {
        break;
      }
    }
    if (previous < i) {
      d->geometry = s->scene.draws[previous].geometry;
    } else {
      Scene3dGeometry *g = copy(s, from->geometry, 1, sizeof *g);
      if (!g) {
        break;
      }
      d->geometry = g;
      g->references = NULL;
      size_t n = g->vertex_count;
      if (n > SIZE_MAX / 3) {
        s->failed = 1;
        break;
      }
      g->positions = copy(s, g->positions, n * 3, sizeof(float));
      g->normals = copy(s, g->normals, n * 3, sizeof(float));
      g->uvs = copy(s, g->uvs, n * 2, sizeof(float));
      g->colors = copy(s, g->colors, n * 3, sizeof(float));
      g->line_distances = copy(s, g->line_distances, n, sizeof(float));
      g->indices = copy(s, g->indices, g->index_count, sizeof(uint32_t));
    }
    for (previous = 0; previous < i; previous++) {
      if (src->draws[previous].material == from->material) {
        break;
      }
    }
    if (previous < i) {
      d->material = s->scene.draws[previous].material;
      continue;
    }
    Scene3dMaterial *m = copy(s, from->material, 1, sizeof *m);
    if (!m) {
      break;
    }
    d->material = m;
    m->vertex_shader = text(s, m->vertex_shader);
    m->fragment_shader = text(s, m->fragment_shader);
    if (m->has_map) {
      m->map = image(s, m->map);
    } else {
      memset(&m->map, 0, sizeof m->map);
    }
    if (m->uniform_count && !m->uniforms) {
      s->failed = 1;
      break;
    }
    m->uniforms = copy(s, m->uniforms, m->uniform_count, sizeof(Scene3dUniform));
    if (s->failed) {
      break;
    }
    for (size_t j = 0; j < m->uniform_count; j++) {
      Scene3dUniform *u = &m->uniforms[j];
      u->name = (char *)text(s, u->name);
      if (u->type == Scene3dUniformTexture) {
        u->image = image(s, u->image);
      } else {
        memset(&u->image, 0, sizeof u->image);
      }
    }
  }
  if (s->failed) {
    goto fail;
  }
  return &s->scene;
fail:
  gpu_three_snapshot_destroy(&s->scene);
  return NULL;
}
