#include "renderer.h"
#include "internal.h"
#include <GLES3/gl3.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  GLuint framebuffer, texture, depth;
  int w, h;
} Target;

typedef struct {
  GLuint id;
  uint64_t hash, image;
  int width, height, mask;
} Texture;

struct GpuRenderer {
  GpuRenderHost host;
  const GpuScene *uploaded, *drawn;
  unsigned last_target;
  int output_w, output_h, limit;
  GLuint program, vao, buffer;
  Texture *textures;
  size_t texture_count;
  Target layers[GPU_MAX_GROUPS], three;
  GLint size, clips, clip_a, clip_b, clip_c;
  char error[512];
};

static const char *vertex_source =
    "#version 300 es\nprecision highp float;\n"
    "layout(location=0) in vec2 position;layout(location=1) in vec2 "
    "local;layout(location=2) in vec2 uv;layout(location=3) in vec4 "
    "color;layout(location=4) in vec4 box;layout(location=5) in vec4 params;uniform "
    "vec2 size;out vec2 p;out vec2 screen;out vec2 tex;out vec4 tint;out vec4 "
    "bounds;out vec4 shape;void "
    "main(){gl_Position=vec4(position.x/size.x*2.-1.,1.-position.y/"
    "size.y*2.,0.,1.);p=local;screen=position;tex=uv;tint=color;bounds=box;shape="
    "params;}";
static const char *fragment_source =
    "#version 300 es\nprecision highp float;\n"
    "in vec2 p;in vec2 screen;in vec2 tex;in vec4 tint;in vec4 bounds;in vec4 "
    "shape;uniform sampler2D image;uniform int clips;uniform "
    "vec4 clipA[16];uniform vec4 clipB[16];uniform vec4 clipC[16];out vec4 outputColor;"
    "float distanceBox(vec2 p,vec4 b,float r){vec2 "
    "q=abs(p-b.xy-b.zw*.5)-b.zw*.5+r;return length(max(q,0.))+min(max(q.x,q.y),0.)-r;}"
    "float coverage(float d){float aa=max(fwidth(d),.001);return clamp(.5-d/aa,0.,1.);}"
    "void main(){float cover=1.;for(int i=0;i<16;i++){if(i>=clips)break;vec4 "
    "a=clipA[i],b=clipB[i],c=clipC[i];if(c.x<=0.||c.y<=0.)cover=0.;vec2 "
    "pt=vec2(a.x*screen.x+a.z*screen.y,a.y*screen.x+a.w*screen.y)+b.xy;vec4 "
    "box=vec4(b.zw,c.xy);float d;if(c.w>1.5){vec2 e=max(box.zw,vec2(1e-6));vec2 "
    "q=(pt-box.xy-e*.5)/(e*.5);d=(length(q)-1.)*min(e.x,e.y)*.5;}else{d=distanceBox(pt,"
    "box,c.z);}"
    "cover=min(cover,coverage(d));}"
    "float d=distanceBox(p,bounds,shape.x);cover*=coverage(d);if(shape.y>0.){vec4 "
    "inner=vec4(bounds.xy+shape.y,bounds.zw-2.*shape.y);if(inner.z>0.&&inner.w>0.)"
    "cover*=1.-coverage(distanceBox(p,inner,max(0.,shape.x-shape.y)));}vec4 "
    "c=tint;if(shape.z>1.5)c*=texture(image,tex).r;else "
    "if(shape.z>.5)c*=texture(image,tex);outputColor=c*cover;}";

static int fail(GpuRenderer *r, const char *s) {
  snprintf(r->error, sizeof r->error, "%s", s);
  return -1;
}

static void info_log(GpuRenderer *r, GLuint object, int program) {
  GLint length = 0;
  if (program) {
    glGetProgramiv(object, GL_INFO_LOG_LENGTH, &length);
  } else {
    glGetShaderiv(object, GL_INFO_LOG_LENGTH, &length);
  }
  char *log = length > 1 ? calloc((size_t)length, 1) : NULL;
  if (!log) {
    fail(r, program ? "GPU program link failed" : "GPU shader compile failed");
    return;
  }
  if (program) {
    glGetProgramInfoLog(object, length, NULL, log);
  } else {
    glGetShaderInfoLog(object, length, NULL, log);
  }
  size_t n = strlen(log), from = n >= sizeof r->error ? n - (sizeof r->error - 1) : 0;
  memcpy(r->error, log + from, n - from);
  r->error[n - from] = 0;
  free(log);
}

static GLuint shader(GpuRenderer *r, GLenum kind, const char *source) {
  GLuint s = glCreateShader(kind);
  glShaderSource(s, 1, &source, NULL);
  glCompileShader(s);
  GLint ok = 0;
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    info_log(r, s, 0);
    glDeleteShader(s);
    return 0;
  }
  return s;
}

static void state(GpuRenderer *r, const GpuScene *s, GLuint fbo, int w, int h) {
  glBindFramebuffer(GL_FRAMEBUFFER, fbo);
  glViewport(0, 0, w, h);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_STENCIL_TEST);
  glDisable(GL_SCISSOR_TEST);
  glDisable(GL_CULL_FACE);
  glDisable(GL_RASTERIZER_DISCARD);
  glDisable(GL_POLYGON_OFFSET_FILL);
  glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
  glDisable(GL_SAMPLE_COVERAGE);
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glEnable(GL_BLEND);
  glBlendEquation(GL_FUNC_ADD);
  glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  glUseProgram(r->program);
  glBindVertexArray(r->vao);
  glActiveTexture(GL_TEXTURE0);
  glBindSampler(0, 0);
  glUniform2f(r->size, s->width, s->height);
}

static void set_clips(GpuRenderer *r, const GpuBatch *b) {
  float a[GPU_MAX_CLIPS * 4], c[GPU_MAX_CLIPS * 4], d[GPU_MAX_CLIPS * 4];
  glUniform1i(r->clips, b->clip_count);
  for (int i = 0; i < b->clip_count; i++) {
    const GpuClip *p = &b->clips[i];
    memcpy(a + i * 4, p->inverse, 4 * sizeof(float));
    c[i * 4] = p->inverse[4];
    c[i * 4 + 1] = p->inverse[5];
    c[i * 4 + 2] = p->box[0];
    c[i * 4 + 3] = p->box[1];
    d[i * 4] = p->box[2];
    d[i * 4 + 1] = p->box[3];
    d[i * 4 + 2] = p->radius;
    d[i * 4 + 3] = p->kind;
  }
  if (b->clip_count) {
    glUniform4fv(r->clip_a, b->clip_count, a);
    glUniform4fv(r->clip_b, b->clip_count, c);
    glUniform4fv(r->clip_c, b->clip_count, d);
  }
}

static void target_free(Target *t) {
  glDeleteFramebuffers(1, &t->framebuffer);
  glDeleteTextures(1, &t->texture);
  glDeleteRenderbuffers(1, &t->depth);
  memset(t, 0, sizeof *t);
}

static int target(GpuRenderer *r, Target *t, int w, int h, int depth) {
  if (t->w == w && t->h == h) {
    glBindFramebuffer(GL_FRAMEBUFFER, t->framebuffer);
    return 1;
  }
  target_free(t);
  if (w <= 0 || h <= 0 || w > r->limit || h > r->limit) {
    return fail(r, "offscreen target exceeds GPU limit");
  }
  glGenTextures(1, &t->texture);
  glBindTexture(GL_TEXTURE_2D, t->texture);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glGenFramebuffers(1, &t->framebuffer);
  glBindFramebuffer(GL_FRAMEBUFFER, t->framebuffer);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                         t->texture, 0);
  if (depth) {
    glGenRenderbuffers(1, &t->depth);
    glBindRenderbuffer(GL_RENDERBUFFER, t->depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                              GL_RENDERBUFFER, t->depth);
  }
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    target_free(t);
    return fail(r, "GPU target incomplete");
  }
  t->w = w;
  t->h = h;
  return 1;
}

GpuRenderer *gpu_renderer_create(const GpuRenderHost *host, char *error, size_t cap) {
  GpuRenderer *r = calloc(1, sizeof *r);
  if (!r) {
    if (cap) {
      snprintf(error, cap, "GPU renderer allocation failed");
    }
    return NULL;
  }
  if (host) {
    r->host = *host;
  }
  GLuint vs = shader(r, GL_VERTEX_SHADER, vertex_source),
         fs = vs ? shader(r, GL_FRAGMENT_SHADER, fragment_source) : 0;
  if (!vs || !fs) {
    glDeleteShader(vs);
    goto failed;
  }
  r->program = glCreateProgram();
  glAttachShader(r->program, vs);
  glAttachShader(r->program, fs);
  glLinkProgram(r->program);
  glDeleteShader(vs);
  glDeleteShader(fs);
  GLint ok = 0;
  glGetProgramiv(r->program, GL_LINK_STATUS, &ok);
  if (!ok) {
    info_log(r, r->program, 1);
    goto failed;
  }
  r->size = glGetUniformLocation(r->program, "size");
  r->clips = glGetUniformLocation(r->program, "clips");
  r->clip_a = glGetUniformLocation(r->program, "clipA[0]");
  r->clip_b = glGetUniformLocation(r->program, "clipB[0]");
  r->clip_c = glGetUniformLocation(r->program, "clipC[0]");
  glUseProgram(r->program);
  glUniform1i(glGetUniformLocation(r->program, "image"), 0);
  GLint texture_limit = 0, renderbuffer_limit = 0;
  glGetIntegerv(GL_MAX_TEXTURE_SIZE, &texture_limit);
  glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &renderbuffer_limit);
  r->limit = texture_limit < renderbuffer_limit ? texture_limit : renderbuffer_limit;
  glGenVertexArrays(1, &r->vao);
  glGenBuffers(1, &r->buffer);
  glBindVertexArray(r->vao);
  glBindBuffer(GL_ARRAY_BUFFER, r->buffer);
  static const int widths[] = {2, 2, 2, 4, 4, 4};
  static const size_t offsets[] = {
      offsetof(GpuVertex, position), offsetof(GpuVertex, local),
      offsetof(GpuVertex, uv),       offsetof(GpuVertex, color),
      offsetof(GpuVertex, box),      offsetof(GpuVertex, params)};
  for (int i = 0; i < 6; i++) {
    glEnableVertexAttribArray(i);
    glVertexAttribPointer(i, widths[i], GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                          (const void *)offsets[i]);
  }
  glBindVertexArray(0);
  if (glGetError() != GL_NO_ERROR || r->limit <= 0) {
    fail(r, "GPU renderer initialization failed");
    goto failed;
  }
  if (cap) {
    error[0] = 0;
  }
  return r;
failed:
  if (cap) {
    snprintf(error, cap, "%s", r->error);
  }
  gpu_renderer_destroy(r);
  return NULL;
}

void gpu_renderer_viewport(GpuRenderer *r, int w, int h) {
  if (!r) {
    return;
  }
  if (w < 0 || h < 0 || (!w != !h)) {
    fail(r, "invalid output viewport");
    return;
  }
  if (r->output_w != w || r->output_h != h) {
    r->output_w = w;
    r->output_h = h;
    r->drawn = NULL;
  }
}

void gpu_renderer_forget(GpuRenderer *r) {
  if (r) {
    r->uploaded = r->drawn = NULL;
  }
}

const char *gpu_renderer_error(const GpuRenderer *r) {
  return r ? r->error : "renderer is NULL";
}

static void textures_free(Texture *t, size_t n) {
  for (size_t i = 0; i < n; i++) {
    glDeleteTextures(1, &t[i].id);
  }
  free(t);
}

void gpu_renderer_destroy(GpuRenderer *r) {
  if (!r) {
    return;
  }
  textures_free(r->textures, r->texture_count);
  for (int i = 0; i < GPU_MAX_GROUPS; i++) {
    target_free(&r->layers[i]);
  }
  target_free(&r->three);
  glDeleteBuffers(1, &r->buffer);
  glDeleteVertexArrays(1, &r->vao);
  glDeleteProgram(r->program);
  free(r);
}

static int upload(GpuRenderer *r, const GpuScene *s) {
  Texture *next = calloc(s->texture_count ? s->texture_count : 1, sizeof *next);
  if (!next) {
    return fail(r, "GPU texture table allocation failed");
  }
  for (size_t i = 0; i < s->texture_count; i++) {
    const GpuTexture *t = &s->textures[i];
    next[i] = (Texture){0, t->hash, t->id, t->width, t->height, t->mask};
    for (size_t j = 0; j < r->texture_count; j++) {
      Texture *old = &r->textures[j];
      if (old->id && old->image == t->id && old->hash == t->hash &&
          old->width == t->width && old->height == t->height && old->mask == t->mask) {
        next[i].id = old->id;
        old->id = 0;
        break;
      }
    }
  }
  textures_free(r->textures, r->texture_count);
  r->textures = next;
  r->texture_count = s->texture_count;
  glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
  glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
  glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
  for (size_t i = 0; i < s->texture_count; i++) {
    const GpuTexture *t = &s->textures[i];
    if (next[i].id) {
      continue;
    }
    if (t->width > r->limit || t->height > r->limit) {
      return fail(r, "scene texture exceeds GPU limit");
    }
    glGenTextures(1, &next[i].id);
    glBindTexture(GL_TEXTURE_2D, next[i].id);
    glTexImage2D(GL_TEXTURE_2D, 0, t->mask ? GL_R8 : GL_RGBA8, t->width, t->height, 0,
                 t->mask ? GL_RED : GL_RGBA, GL_UNSIGNED_BYTE,
                 t->image ? t->image->pixels : t->pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  }
  glBindBuffer(GL_ARRAY_BUFFER, r->buffer);
  glBufferData(GL_ARRAY_BUFFER, s->vertex_count * sizeof(GpuVertex), s->vertices,
               GL_STATIC_DRAW);
  return 1;
}

static void scissor(const GpuBatch *b, float sx, float sy, int h) {
  int x0 = (int)floorf(b->bounds[0] * sx), x1 = (int)ceilf(b->bounds[2] * sx);
  int y0 = (int)floorf(b->bounds[1] * sy), y1 = (int)ceilf(b->bounds[3] * sy);
  glEnable(GL_SCISSOR_TEST);
  glScissor(x0, h - y1, x1 - x0, y1 - y0);
}

int gpu_renderer_draw(GpuRenderer *r, const GpuScene *s, unsigned fbo, int force) {
  if (!r || !s) {
    return -1;
  }
  if (r->drawn == s && r->last_target == fbo && !force) {
    return 0;
  }
  r->error[0] = 0;
  r->drawn = NULL;
  if (r->uploaded != s) {
    r->uploaded = NULL;
    if (upload(r, s) < 0) {
      return -1;
    }
    r->uploaded = s;
  }
  int w = r->output_w ? r->output_w : s->width,
      h = r->output_h ? r->output_h : s->height;
  float sx = w / (float)s->width, sy = h / (float)s->height;
  state(r, s, fbo, w, h);
  glClearColor(s->background[0], s->background[1], s->background[2], s->background[3]);
  glClear(GL_COLOR_BUFFER_BIT);
  int depth = 0;
  GLuint current = fbo;
  for (size_t i = 0; i < s->batch_count; i++) {
    const GpuBatch *b = &s->batches[i];
    GLuint tex = b->texture >= 0 ? r->textures[b->texture].id : 0;
    if (b->kind == GPU_GROUP_BEGIN) {
      if (depth == GPU_MAX_GROUPS) {
        return fail(r, "GPU group limit exceeded");
      }
      if (target(r, &r->layers[depth], w, h, 0) < 0) {
        return -1;
      }
      current = r->layers[depth++].framebuffer;
      state(r, s, current, w, h);
      scissor(b, sx, sy, h);
      glClearColor(0, 0, 0, 0);
      glClear(GL_COLOR_BUFFER_BIT);
      glDisable(GL_SCISSOR_TEST);
      continue;
    }
    if (b->kind == GPU_GROUP_END) {
      if (!depth) {
        return fail(r, "GPU group mismatch");
      }
      tex = r->layers[--depth].texture;
      current = depth ? r->layers[depth - 1].framebuffer : fbo;
      state(r, s, current, w, h);
    } else if (b->kind == GPU_THREE) {
      if (!r->host.three) {
        return fail(r, "Three GPU callback unavailable");
      }
      int tw = (int)ceilf(b->width * sx), th = (int)ceilf(b->height * sy);
      if (target(r, &r->three, tw, th, 1) < 0) {
        return -1;
      }
      glBindVertexArray(0);
      glUseProgram(0);
      glViewport(0, 0, tw, th);
      glDisable(GL_SCISSOR_TEST);
      glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
      glDepthMask(GL_TRUE);
      glStencilMask(~0u);
      glClearColor(0, 0, 0, 0);
      glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
      if (!r->host.three(r->host.user, b->three, r->three.framebuffer, tw, th)) {
        return fail(r, "Three GPU callback failed");
      }
      state(r, s, current, w, h);
      tex = r->three.texture;
    }
    if (!b->count) {
      continue;
    }
    set_clips(r, b);
    glBindTexture(GL_TEXTURE_2D, tex);
    glDrawArrays(GL_TRIANGLES, b->first, b->count);
  }
  if (depth) {
    return fail(r, "GPU group unclosed");
  }
  if (glGetError() != GL_NO_ERROR) {
    return fail(r, "GPU scene submission failed");
  }
  r->drawn = s;
  r->last_target = fbo;
  return 1;
}
