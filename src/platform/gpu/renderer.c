#define _POSIX_C_SOURCE 200809L
#include "internal.h"
#include "renderer.h"
#include "effect.h"
#if defined(__APPLE__)
#include <TargetConditionals.h>
#if TARGET_OS_OSX
#define ZIRAN_GL_CORE 1
#include <OpenGL/gl3.h>
#else
#include <OpenGLES/ES3/gl.h>
#endif
#elif defined(ZIRAN_GL_CORE)
#define GL_GLEXT_PROTOTYPES 1
#include <GL/glcorearb.h>
#else
#include <GLES3/gl3.h>
#endif
#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* From GL_EXT_blend_func_extended, whose header not every platform's SDK
 * carries. */
#ifndef GL_SRC1_COLOR_EXT
#define GL_SRC1_COLOR_EXT 0x88F9
#define GL_ONE_MINUS_SRC1_COLOR_EXT 0x88FA
#define GL_ONE_MINUS_SRC1_ALPHA_EXT 0x88FB
#endif

/* WebGL can only answer glGetError once the graphics process has caught up, and
 * the page waits meanwhile. A web build therefore only asks when it starts; its
 * tests ask after each upload and picture as well. */
#if defined(__EMSCRIPTEN__) && !defined(GPU_CHECK_ERRORS)
enum { CHECK_ERRORS = 0 };
#else
enum { CHECK_ERRORS = 1 };
#endif

typedef struct {
  GLuint framebuffer, texture, depth;
  int w, h;
} Target;

typedef struct {
  GLuint id;
  float bounds[4], mapping[4];
} Tile;

typedef struct {
  GLuint id;
  int width, height;
} Spare;

typedef struct {
  /* Only oversized images need a tile map. All other uploads keep the
   * GL name inline, including on 32-bit hosts. */
  union {
    GLuint whole;
    Tile *tiles;
  } storage;

  size_t tile_count; /* zero for a whole texture */

  enum { TEXTURE_PENDING, TEXTURE_DEFERRED, TEXTURE_READY } state;

  int next; /* one-based link during matching, then during upload */

  uint64_t hash, image;
  int width, height, mask;
  GpuImage *owner; /* a renewable image, whose pixels are only here */
} Texture;

typedef struct {
  GLuint program;
  GLint size, clips, clip_a, clip_b, clip_c, tile_bounds, tile_mapping, gamma;
  int whole_texture, clip_count;
  float clip_values[3][GPU_MAX_CLIPS * 4];
} Program;

typedef struct {
  uint64_t key;
  float bounds[4];
  int first, texture;
} VisibleQuad;

enum { HISTORY = 4, KEPT = 64 };

/* Two extra color targets of at most one MiB each. The first also serves
 * as the ordinary scratch target for large or non-cacheable scenes. */
enum { THREE_TARGETS = 3, THREE_PIXELS = 256 * 1024 };

typedef struct {
  Target color;
  uint64_t serial, used;
  size_t batch;
} ThreeTarget;

/* At most one MiB of RGBA storage for pending uploads and scrolling. */
enum { SPARES = 32, SPARE_PIXELS = 1024 * 1024 / 4 };

typedef struct {
  float bounds[4];
  float pieces[GPU_REPAIR_LIMIT][4];
  int count, marks;
} Damage;

enum { STREAM_SLOTS = 3, VERTEX_BUFFERS = STREAM_SLOTS + 1 };

struct GpuRenderer {
  GpuRenderHost host;
  uint64_t uploaded_id, drawn_id, texture_capture;
#if ZIRAN_ANDROID_FRAME_TIMING
  uint64_t upload_times[GPU_UPLOAD_MARKS];
#endif
  unsigned last_target;
  int output_w, output_h, limit, texture_limit, three_limit;
  Program general, simple, fill, effect, rows, filter;
  GLint filter_data;
  Target below; /* what a layer with a blend mode comes on */
  char *effect_source;
  GLint effect_params;
  GLint fill_pixel;
  Program *current;
  float program_span[2], program_gamma[4];
  GLuint vao[VERTEX_BUFFERS], buffer[VERTEX_BUFFERS];
  GpuVertex *packed;
  size_t packed_capacity;
  size_t stream_capacity[VERTEX_BUFFERS];
  int stream;
  int compact;
  Texture *textures;
  size_t texture_count, deferred_count;
  Texture kept[KEPT]; /* images of earlier scenes, latest first */
  size_t kept_count;
  Texture *held; /* renewable images outside the scene that someone still holds */
  size_t held_count, held_capacity;
  Spare spare[SPARES];
  size_t spare_count, spare_pixels, thumbnail_count, thumbnail_slot;
  int moving;
  Target layers[GPU_MAX_GROUPS], warm;
  ThreeTarget three[THREE_TARGETS];
  uint64_t three_draws, last_three[THREE_TARGETS];
  size_t prepare_three;
  VisibleQuad *previous, *next;
  uint64_t previous_capture;
  size_t previous_count, previous_capacity, next_count, next_capacity;
  size_t *match;
  size_t match_capacity;
  int previous_valid, previous_w, previous_h;
  unsigned previous_target;
  float previous_background[4], previous_span[2], previous_gamma[4];
  Damage history[HISTORY];
  int history_count;
  int scissoring, scissor[4], damaged, damage[4];
  char error[512];
};

static const char *vertex_source =
    "precision highp float;\n"
    "layout(location=0) in vec2 position;layout(location=1) in vec2 "
    "local;layout(location=2) in vec2 uv;layout(location=3) in vec4 "
    "color;layout(location=4) in vec4 box;layout(location=5) in vec4 "
    "params;uniform "
    "vec2 size;out vec2 p;out vec2 screen;out vec2 tex;out vec4 tint;out vec4 "
    "bounds;out vec4 shape;void "
    "main(){gl_Position=vec4(position.x/size.x*2.-1.,1.-position.y/"
    "size.y*2.,0.,1.);p=local;screen=position;tex=uv;tint=color;bounds=box;"
    "shape="
    "params;}";
/* Half-open UV rectangles assign each fragment to exactly one tile. */
#define TILE_UNIFORMS "uniform vec4 tileBounds;uniform vec4 tileMapping;"
#define TILE_SAMPLE "texture(image,tex*tileMapping.xy+tileMapping.zw)"
#define TILE_CLIP                                                                      \
  "if(shape.z>.5&&(any(lessThan(tex,tileBounds.xy))||any(greaterThanEqual("            \
  "tex,"                                                                               \
  "tileBounds.zw))))discard;"

/* With TEXT_KINDS a second output carries each channel's own coverage to the
 * blender. Contrast and gamma follow DirectWrite's correction as Microsoft
 * publishes it for shaders (Windows Terminal,
 * src/renderer/atlas/dwrite_helpers.hlsl, MIT license, Copyright (c) Microsoft
 * Corporation). shape.z holds the kind in its whole part and (contrast + 1) /
 * 32 in the rest. */
#define OUTPUTS                                                                        \
  "\n#ifdef TEXT_KINDS\n"                                                              \
  "layout(location=0,index=0) out vec4 outputColor;"                                   \
  "layout(location=0,index=1) out vec4 outputCover;uniform vec4 gamma;"                \
  "vec4 textCover(vec4 a){float k=fract(shape.z)*32.-1.;a=a*(k+1.)/(a*k+1.);"          \
  "vec4 "                                                                              \
  "f=tint/max(tint.a,.001);if(shape.z<4.)f=vec4(dot(f,vec4(.25,.5,.25,0.)));"          \
  "return a+a*(1.-a)*((gamma.x*f+gamma.y)*a+gamma.z*f+gamma.w);}"                      \
  "\n#else\nout vec4 outputColor;\n#endif\n"
#define TEXT_COLOR                                                                     \
  "\n#ifdef TEXT_KINDS\nvec4 m;if(shape.z>=3.){m=textCover(" TILE_SAMPLE               \
  ");c=tint*m;m*=tint.a;}else\n#endif\n"
#define TEXT_COVER(COVER)                                                              \
  "\n#ifdef TEXT_KINDS\noutputCover=(shape.z>=3.?m:c.aaaa)" COVER ";\n#"               \
  "endif\n"

static const char *fragment_source =
    "#ifdef PROCEDURAL\nprecision highp float;uniform vec4 data[20];vec4 shade(vec2 "
    "uv,vec2 extent);\n#endif\n"
    "precision highp float;\n"
    "in vec2 p;in vec2 screen;in vec2 tex;in vec4 tint;in vec4 bounds;in vec4 "
    "shape;uniform sampler2D image;" TILE_UNIFORMS "uniform int clips;uniform "
    "vec4 clipA[16];uniform vec4 clipB[16];uniform vec4 clipC[16];" OUTPUTS
    /* The gradient's length, not fwidth's sum of its parts: that sum blurs a
     * diagonal edge over 1.41 pixels. */
    "float coverage(float d){float aa=max(length(vec2(dFdx(d),dFdy(d))),.001);"
    "return clamp(.5-d/aa,0.,1.);}"
    /* A box's distance bends along the corner's diagonal, so its derivatives depend
     * on which pixels of the 2x2 quad the GPU takes them from; D3D11 mixed both sides
     * into a gradient of 1.41 and square corners lost 15% of their cover. The box's
     * own unit gradient, carried through the position's derivatives, is the same on
     * every GL. */
    /* Inside the corner centers the nearest edge is straight. Its projected
     * half-width is bounded by half the L1 norm of that coordinate's derivatives.
     * Fully covered pixels need neither a normal nor a distance calculation. */
    "float boxCoverage(vec2 p,vec4 b,float r,vec2 dx,vec2 dy){vec2 "
    "v=p-b.xy-b.zw*.5;vec2 q=abs(v)-b.zw*.5+r;float edge=max(q.x,q.y);"
    "vec2 span=abs(dx)+abs(dy);"
    "if(edge<=0.&&edge-r<=-.5*max(.001,max(span.x,span.y)))return 1.;"
    "vec2 o=max(q,0.);float l=length(o);vec2 "
    "s=vec2(v.x<0.?-1.:1.,v.y<0.?-1.:1.);vec2 "
    "g=s*(l>0.?o/l:q.x>q.y?vec2(1.,0.):vec2(0.,1.));"
    "float aa=max(length(vec2(dot(g,dx),dot(g,dy))),.001);"
    "return clamp(.5-(l+min(edge,0.)-r)/aa,0.,1.);}"
    "void main(){vec2 dx=dFdx(p),dy=dFdy(p);float cover=1.;for(int "
    "i=0;i<16;i++){if(i>=clips)break;vec4 "
    "a=clipA[i],b=clipB[i],c=clipC[i];if(c.x<=0.||c.y<=0.)cover=0.;vec2 "
    "pt=vec2(a.x*screen.x+a.z*screen.y,a.y*screen.x+a.w*screen.y)+b.xy;vec4 "
    "box=vec4(b.zw,c.xy);float k;if(c.w>1.5){vec2 "
    "e=max(box.zw,vec2(1e-6));vec2 "
    "q=(pt-box.xy-e*.5)/"
    "(e*.5);k=coverage((length(q)-1.)*min(e.x,e.y)*.5);}else{k=boxCoverage(pt,"
    "box,c.z,dFdx(pt),dFdy(pt));}"
    "cover=min(cover,k);}"
    "cover*=boxCoverage(p,bounds,shape.x,dx,dy);if(shape.y>0.){vec4 "
    "inner=vec4(bounds.xy+shape.y,bounds.zw-2.*shape.y);if(inner.z>0.&&inner.w>"
    "0.)"
    "cover*=1.-boxCoverage(p,inner,max(0.,shape.x-shape.y),dx,dy);}"
    /* A ring's sweep: from the top clockwise to the angle shape.w. The bisector
     * keeps the two edges from meeting again on the far side. */
    "if(shape.w>0.){vec2 v=p-bounds.xy-bounds.zw*.5;float h=shape.w*.5;float "
    "e=-v.x*cos(shape.w)-v.y*sin(shape.w);float m=v.x*sin(h)-v.y*cos(h);"
    "cover*=coverage(-(shape.w>3.14159265?max(max(v.x,e),m):min(min(v.x,e),m)))"
    ";}"
    "vec4 c=tint;" TEXT_COLOR "if(shape.z>1.5)c*=" TILE_SAMPLE ".r;else "
    "\n#ifdef PROCEDURAL\nif(shape.z>.5)c*=shade(tex,bounds.zw);\n#else\n"
    "if(shape.z>.5)c*=" TILE_SAMPLE ";" TILE_CLIP "\n#endif\n"
    "outputColor=c*cover;" TEXT_COVER("*cover") "}";

/* A translated box has axis-aligned pixel steps. Even a rounded viewport
 * can give them different lengths. Project the corner normal onto those
 * steps only in the antialias band. Whole images need no tile remap. */
static const char *fill_source =
    "precision highp float;\n"
    "in vec2 p;in vec2 tex;in vec4 tint;in vec4 bounds;in vec4 shape;"
    "uniform sampler2D image;uniform vec2 pixel;" OUTPUTS
    "void main(){vec2 halfSize=bounds.zw*.5;"
    "vec2 q=abs(p-bounds.xy-halfSize)-halfSize+shape.x;"
    "vec2 o=max(q,0.);float l=length(o);"
    "float d=l+min(max(q.x,q.y),0.)-shape.x;"
    "float aa=max(pixel.x,pixel.y);"
    "if(pixel.x!=pixel.y&&abs(d)<.5*aa){"
    "aa=l>0.?length((o/l)*pixel):(q.x>q.y?pixel.x:pixel.y);}"
    "vec4 c=tint;if(shape.z>.5)c*=texture(image,tex);"
    "outputColor=c*clamp(.5-d/max(aa,.001),0.,1.);\n"
    "#ifdef TEXT_KINDS\noutputCover=outputColor.aaaa;\n#endif\n}";

static const char *simple_source =
    "precision highp float;\n"
    "in vec2 tex;in vec4 tint;in vec4 shape;uniform sampler2D "
    "image;" TILE_UNIFORMS OUTPUTS "void main(){vec4 c=tint;" TEXT_COLOR
    "if(shape.z>1.5)c*=" TILE_SAMPLE ".r;else if(shape.z>.5)c*=" TILE_SAMPLE
    ";" TILE_CLIP "outputColor=c;" TEXT_COVER("") "}";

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
#ifdef ZIRAN_GL_CORE
  const char *version = "#version 410 core\n";
#else
  const char *version = "#version 300 es\n";
#endif
  const char *parts[] = {version,
                         r->host.text_kinds && kind == GL_FRAGMENT_SHADER
                             ? "#extension GL_EXT_blend_func_extended:require\n#define "
                               "TEXT_KINDS\n"
                             : "",
                         source};
  glShaderSource(s, 3, parts, NULL);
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

static void use(GpuRenderer *r, Program *p) {
  if (r->current != p) {
    glUseProgram(p->program);
    r->current = p;
  }
}

static void clip_to_damage(GpuRenderer *r) {
  if (r->scissoring) {
    glEnable(GL_SCISSOR_TEST);
    glScissor(r->scissor[0], r->scissor[1], r->scissor[2], r->scissor[3]);
  } else {
    glDisable(GL_SCISSOR_TEST);
  }
}

static void state(GpuRenderer *r, const GpuScene *s, GLuint fbo, int w, int h) {
  float span[2];
  gpu_scene_span(s, span);
  glBindFramebuffer(GL_FRAMEBUFFER, fbo);
  glViewport(0, 0, w, h);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_STENCIL_TEST);
  clip_to_damage(r);
  glDisable(GL_CULL_FACE);
  glDisable(GL_RASTERIZER_DISCARD);
  glDisable(GL_POLYGON_OFFSET_FILL);
  glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
  glDisable(GL_SAMPLE_COVERAGE);
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glEnable(GL_BLEND);
  glBlendEquation(GL_FUNC_ADD);
  if (r->host.text_kinds) {
    glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC1_COLOR_EXT, GL_ONE,
                        GL_ONE_MINUS_SRC1_ALPHA_EXT);
  } else {
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  }
  glBindVertexArray(r->vao[r->stream]);
  glActiveTexture(GL_TEXTURE0);
  glBindSampler(0, 0);
  /* Host rendering can change the active program, but these two linked
   * programs retain their own uniforms across frames and layer switches. */
  r->current = NULL;
  if (memcmp(span, r->program_span, sizeof span) ||
      memcmp(s->capture.text_gamma, r->program_gamma, sizeof r->program_gamma)) {
    memcpy(r->program_span, span, sizeof span);
    memcpy(r->program_gamma, s->capture.text_gamma, sizeof r->program_gamma);
    Program *programs[] = {&r->simple, &r->general};
    for (int i = 0; i < 2; i++) {
      Program *p = programs[i];
      use(r, p);
      glUniform2f(p->size, span[0], span[1]);
      glUniform4fv(p->gamma, 1, r->program_gamma);
    }
  }
}

typedef struct {
  int keep[GPU_MAX_CLIPS], count; /* clips left to the shader */
  int area[4];                    /* left, top, right and bottom pixel */
  int cut;                        /* AREA does the other clips' work */
  int plain;                      /* the simple program draws the batch as well */
} Clipping;

/* Whether the clip edge at EDGE lets a run of pixels alone that begins at
 * FIRST, or cuts it exactly between two pixels. */
static int clean_edge(float edge, float first, float *at) {
  *at = edge <= first + .001f ? first : roundf(edge);
  return edge <= first + .001f || fabsf(edge - *at) < .001f;
}

static int upright_edges(const GpuClip *c, float sx, float sy, float *edge) {
  const float *m = c->inverse;
  if (m[1] != 0 || m[2] != 0 || !(m[0] > 0 && m[3] > 0)) {
    return 0;
  }
  edge[0] = (c->box[0] - m[4]) / m[0] * sx;
  edge[1] = (c->box[1] - m[5]) / m[3] * sy;
  edge[2] = (c->box[0] + c->box[2] - m[4]) / m[0] * sx;
  edge[3] = (c->box[1] + c->box[3] - m[5]) / m[3] * sy;
  return 1;
}

/* Finds what upright clips leave of a batch, so that no pixel outside them is
 * computed. Those that end between two pixels need no shader at all. Large
 * clipped pictures cost phones several times less this way, and those of a
 * hidden neighbor nothing. */
static void settle_clips(const GpuScene *s, const GpuBatch *b, float sx, float sy,
                         int w, int h, Clipping *out) {
  /* The pixels whose centers the batch covers. */
  float see[4] = {fmaxf(0, ceilf(b->extent[0] * sx - .5f)),
                  fmaxf(0, ceilf(b->extent[1] * sy - .5f)),
                  fminf((float)w, floorf(b->extent[2] * sx + .5f)),
                  fminf((float)h, floorf(b->extent[3] * sy + .5f))};
  float area[4] = {see[0], see[1], see[2], see[3]};
  out->count = 0;
  for (int i = 0; i < b->clip_count; i++) {
    const GpuClip *c = &b->clips[i];
    const float *m = c->inverse;
    float edge[4];
    if (!upright_edges(c, sx, sy, edge)) {
      out->keep[out->count++] = i;
      continue;
    }
    float rx = c->radius / m[0] * sx, ry = c->radius / m[3] * sy;
    int across = edge[0] <= see[0] && edge[2] >= see[2];
    int down = edge[1] <= see[1] && edge[3] >= see[3];
    int plain = c->kind < 1.5f && c->box[2] > 0 && c->box[3] > 0;
    float at[4];
    if (c->radius > 0) {
      plain &= across && down &&
               ((edge[0] + rx <= see[0] && edge[2] - rx >= see[2]) ||
                (edge[1] + ry <= see[1] && edge[3] - ry >= see[3]));
    }
    plain &= clean_edge(edge[0], see[0], &at[0]) & clean_edge(edge[1], see[1], &at[1]) &
             clean_edge(-edge[2], -see[2], &at[2]) &
             clean_edge(-edge[3], -see[3], &at[3]);
    if (!plain) {
      /* The shader softens the edge up to a pixel outside it. */
      out->keep[out->count++] = i;
      at[0] = floorf(edge[0] - 1);
      at[1] = floorf(edge[1] - 1);
      at[2] = floorf(-edge[2] - 1);
      at[3] = floorf(-edge[3] - 1);
    }
    area[0] = fmaxf(area[0], at[0]);
    area[1] = fmaxf(area[1], at[1]);
    area[2] = fminf(area[2], -at[2]);
    area[3] = fminf(area[3], -at[3]);
  }
  out->cut = memcmp(area, see, sizeof area) != 0;
  for (int k = 0; k < 4; k++) {
    out->area[k] = (int)area[k];
  }
  out->plain = b->simple && !out->count;
  /* The simple program has hard edges: use it for a clipped batch only where
   * the other one's soft edges look the same. */
  for (int v = b->first; out->plain && b->clip_count && v < b->first + b->count;
       v += 6) {
    const float *q = s->quads[v / 6].bounds;
    float at;
    out->plain =
        clean_edge(q[0] * sx, see[0], &at) && clean_edge(q[1] * sy, see[1], &at) &&
        clean_edge(-q[2] * sx, -see[2], &at) && clean_edge(-q[3] * sy, -see[3], &at);
  }
}

/* Confines drawing to the settled clips; false when nothing is left to draw. */
static int cut(GpuRenderer *r, const Clipping *c, int h) {
  int x0 = c->area[0], x1 = c->area[2], y0 = h - c->area[3], y1 = h - c->area[1];
  if (r->scissoring) {
    const int *s = r->scissor;
    x0 = x0 > s[0] ? x0 : s[0];
    y0 = y0 > s[1] ? y0 : s[1];
    x1 = x1 < s[0] + s[2] ? x1 : s[0] + s[2];
    y1 = y1 < s[1] + s[3] ? y1 : s[1] + s[3];
  }
  if (x1 <= x0 || y1 <= y0) {
    return 0;
  }
  glEnable(GL_SCISSOR_TEST);
  glScissor(x0, y0, x1 - x0, y1 - y0);
  return 1;
}

static void set_clips(GpuRenderer *r, const GpuBatch *b, const Clipping *settled,
                      Program *g) {
  if (settled->plain && g == &r->general) {
    use(r, &r->simple);
    return;
  }
  use(r, g);
  float a[GPU_MAX_CLIPS * 4], c[GPU_MAX_CLIPS * 4], d[GPU_MAX_CLIPS * 4];
  if (g->clip_count != settled->count) {
    glUniform1i(g->clips, settled->count);
    g->clip_count = settled->count;
  }
  for (int i = 0; i < settled->count; i++) {
    const GpuClip *p = &b->clips[settled->keep[i]];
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
  if (settled->count) {
    /* Linked programs retain each uniform independently. Scrolling often
     * changes just the origin, while images share the same clip geometry.
     * Keep the tail intact when a shorter clip stack temporarily hides it. */
    const GLint location[] = {g->clip_a, g->clip_b, g->clip_c};
    const float *values[] = {a, c, d};
    size_t bytes = settled->count * 4 * sizeof(float);
    for (int i = 0; i < 3; i++) {
      if (memcmp(g->clip_values[i], values[i], bytes)) {
        glUniform4fv(location[i], settled->count, values[i]);
        memcpy(g->clip_values[i], values[i], bytes);
      }
    }
  }
}

static void target_free(Target *t) {
  glDeleteFramebuffers(1, &t->framebuffer);
  glDeleteTextures(1, &t->texture);
  glDeleteRenderbuffers(1, &t->depth);
  memset(t, 0, sizeof *t);
}

static int target(GpuRenderer *r, Target *t, int w, int h, int depth) {
  if (t->w == w && t->h == h && !!t->depth == depth) {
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

static int build(GpuRenderer *r, Program *p, GLuint vs, const char *fragment) {
  GLuint fs = shader(r, GL_FRAGMENT_SHADER, fragment);
  if (!fs) {
    return 0;
  }
  p->program = glCreateProgram();
  glAttachShader(p->program, vs);
  glAttachShader(p->program, fs);
  glLinkProgram(p->program);
  glDeleteShader(fs);
  GLint ok = 0;
  glGetProgramiv(p->program, GL_LINK_STATUS, &ok);
  if (!ok) {
    info_log(r, p->program, 1);
    return 0;
  }
  p->size = glGetUniformLocation(p->program, "size");
  p->tile_bounds = glGetUniformLocation(p->program, "tileBounds");
  p->tile_mapping = glGetUniformLocation(p->program, "tileMapping");
  p->gamma = glGetUniformLocation(p->program, "gamma");
  p->clips = glGetUniformLocation(p->program, "clips");
  p->clip_a = glGetUniformLocation(p->program, "clipA[0]");
  p->clip_b = glGetUniformLocation(p->program, "clipB[0]");
  p->clip_c = glGetUniformLocation(p->program, "clipC[0]");
  glUseProgram(p->program);
  glUniform1i(glGetUniformLocation(p->program, "image"), 0);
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
  const char *extensions =
      r->host.text_kinds ? (const char *)glGetString(GL_EXTENSIONS) : NULL;
  if (r->host.text_kinds &&
      (!extensions || !strstr(extensions, "GL_EXT_blend_func_extended"))) {
    fail(r, "text needs GL_EXT_blend_func_extended, which this GPU driver lacks");
    goto failed;
  }
  GLuint vs = shader(r, GL_VERTEX_SHADER, vertex_source);
  int built = vs && build(r, &r->general, vs, fragment_source) &&
              build(r, &r->simple, vs, simple_source) &&
              build(r, &r->fill, vs, fill_source);
  glDeleteShader(vs);
  if (!built) {
    goto failed;
  }
  r->fill_pixel = glGetUniformLocation(r->fill.program, "pixel");
  GLint texture_limit = 0, renderbuffer_limit = 0;
  glGetIntegerv(GL_MAX_TEXTURE_SIZE, &texture_limit);
  glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &renderbuffer_limit);
  r->texture_limit = texture_limit;
  /* Three resolves a 2x sampling surface into the requested texture. */
  r->three_limit = renderbuffer_limit / 2;
  r->limit = texture_limit < renderbuffer_limit ? texture_limit : renderbuffer_limit;
  glGenVertexArrays(VERTEX_BUFFERS, r->vao);
  glGenBuffers(VERTEX_BUFFERS, r->buffer);
  static const int widths[] = {2, 2, 2, 4, 4, 4};
  static const size_t offsets[] = {
      offsetof(GpuVertex, position), offsetof(GpuVertex, local),
      offsetof(GpuVertex, uv),       offsetof(GpuVertex, color),
      offsetof(GpuVertex, box),      offsetof(GpuVertex, params)};
  for (int slot = 0; slot < VERTEX_BUFFERS; slot++) {
    glBindVertexArray(r->vao[slot]);
    glBindBuffer(GL_ARRAY_BUFFER, r->buffer[slot]);
    for (int i = 0; i < 6; i++) {
      glEnableVertexAttribArray(i);
      glVertexAttribPointer(i, widths[i], GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                            (const void *)offsets[i]);
    }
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
    /* The softened clip edge is a physical pixel. A new scale can change
     * which rows need vertices and textures even in the same capture. */
    if (r->compact || r->deferred_count) {
      r->uploaded_id = 0;
    }
    r->drawn_id = 0;
  }
}

void gpu_renderer_forget(GpuRenderer *r) {
  if (r) {
    r->uploaded_id = r->drawn_id = 0;
    for (int i = 0; i < THREE_TARGETS; i++) {
      r->three[i].serial = 0;
    }
    r->previous_valid = r->history_count = 0;
  }
}

int gpu_renderer_damage(const GpuRenderer *r, int rect[4]) {
  if (!r || !r->damaged) {
    return 0;
  }
  memcpy(rect, r->damage, sizeof r->damage);
  return 1;
}

const char *gpu_renderer_error(const GpuRenderer *r) {
  return r ? r->error : "renderer is NULL";
}

/* A single grid update can retire hundreds of textures. Group their GL
 * names on the stack and flush the last partial batch before returning. */
typedef struct {
  GLsizei count;
  GLuint ids[32];
} Retired;

static void delete_retired(Retired *batch) {
  if (batch->count) {
    glDeleteTextures(batch->count, batch->ids);
    batch->count = 0;
  }
}

static void retire(Retired *batch, GLuint id) {
  if (id) {
    batch->ids[batch->count++] = id;
    if (batch->count == sizeof batch->ids / sizeof batch->ids[0]) {
      delete_retired(batch);
    }
  }
}

static void texture_free(Texture *t, Retired *batch) {
  if (t->tile_count) {
    for (size_t i = 0; i < t->tile_count; i++) {
      retire(batch, t->storage.tiles[i].id);
    }
    free(t->storage.tiles);
  } else {
    retire(batch, t->storage.whole);
  }
  if (t->owner) {
    gpu_image_lost(t->owner);
    gpu_image_release(t->owner);
  }
  memset(t, 0, sizeof *t);
}

static void textures_clear(Texture *t, size_t n) {
  Retired batch = {0};
  for (size_t i = 0; i < n; i++) {
    texture_free(&t[i], &batch);
  }
  delete_retired(&batch);
}

static int texture_matches(const Texture *old, const GpuTexture *t) {
  return old->state != TEXTURE_PENDING && old->image == t->id && old->hash == t->hash &&
         old->width == t->width && old->height == t->height && old->mask == t->mask;
}

/* Scrolling or fading often changes only the vertices. Keep the texture slots
 * in place when every reference still matches, including atlas content. A
 * resize must also update the cache budget for recently removed pictures. */
static int same_textures(const GpuRenderer *r, const GpuScene *s, int w, int h) {
  if (r->texture_count != s->texture_count || w != r->previous_w ||
      h != r->previous_h) {
    return 0;
  }
  /* Moving and fading a capture never changes its texture table. The
   * last displayed capture may have skipped submission on empty damage,
   * so only trust the identity recorded by the last successful upload. */
  if (s->capture_id && s->capture_id == r->texture_capture) {
    return 1;
  }
  for (size_t i = 0; i < s->texture_count; i++) {
    if (!texture_matches(&r->textures[i], &s->textures[i])) {
      return 0;
    }
  }
  return 1;
}

/* Match each resident texture to the first unfilled slot requesting it.
 * Unlink before transferring ownership, even for identical atlas pages. */
static void reuse_textures(const GpuScene *s, Texture *next, int *wanted, Texture *from,
                           size_t count) {
  for (size_t i = 0; i < count; i++) {
    Texture *old = &from[i];
    if (old->state != TEXTURE_READY) {
      continue;
    }
    int *link = &wanted[(old->image ^ old->hash) % GPU_TEXTURE_BUCKETS];
    while (*link) {
      int slot = *link - 1;
      if (texture_matches(old, &s->textures[slot])) {
        *link = next[slot].next;
        next[slot] = *old;
        memset(old, 0, sizeof *old);
        break;
      }
      link = &next[slot].next;
    }
  }
}

static int room_to_hold(GpuRenderer *r) {
  if (r->held_count == r->held_capacity) {
    size_t capacity = r->held_capacity ? r->held_capacity * 2 : 16;
    Texture *grown = realloc(r->held, capacity * sizeof *grown);
    if (!grown) {
      return 0;
    }
    r->held = grown;
    r->held_capacity = capacity;
  }
  return 1;
}

static void hold(GpuRenderer *r, Texture *t, Retired *batch) {
  if (!room_to_hold(r)) {
    texture_free(t, batch);
    return;
  }
  r->held[r->held_count++] = *t;
  memset(t, 0, sizeof *t);
}

/* Small, single-tile pictures can share storage. Masks and fragment programs
 * use different formats or sampling rules. */
static int can_recycle(const GpuImage *image) {
  return image && image->renewable && !image->fragment && !image->mask &&
         (size_t)image->width * image->height <= GPU_THUMBNAIL_PIXELS;
}

/* Pixel storage and the number of GL objects have separate bounds. Retiring
 * a live texture and preparing a blank one both use this same pool. */
static int spare_fits(const GpuRenderer *r, size_t limit, int width, int height) {
  return r->spare_count < SPARES && r->spare_count < limit &&
         r->spare_pixels + (size_t)width * height <= SPARE_PIXELS;
}

static void add_spare(GpuRenderer *r, GLuint id, int width, int height) {
  r->spare[r->spare_count++] = (Spare){id, width, height};
  r->spare_pixels += (size_t)width * height;
}

static GLuint take_spare(GpuRenderer *r, size_t index) {
  Spare slot = r->spare[index];
  /* Preserve retirement order. Moving the newest texture into the first
   * free slot can make the very next refill wait for its last draw. */
  r->spare_count--;
  if (index < r->spare_count) {
    memmove(r->spare + index, r->spare + index + 1,
            (r->spare_count - index) * sizeof *r->spare);
  }
  r->spare_pixels -= (size_t)slot.width * slot.height;
  return slot.id;
}

/* A live picture keeps its texture. Only reuse storage after the last
 * reference is gone, and always release the picture itself. */
static void sweep(GpuRenderer *r, size_t limit) {
  Retired batch = {0};
  while (r->spare_count > limit) {
    retire(&batch, take_spare(r, r->spare_count - 1));
  }
  size_t count = 0;
  for (size_t i = 0; i < r->held_count; i++) {
    Texture *t = &r->held[i];
    if (t->owner && gpu_image_shared(t->owner)) {
      r->held[count++] = *t;
      continue;
    }
    if (!t->tile_count && can_recycle(t->owner) &&
        spare_fits(r, limit, t->width, t->height)) {
      add_spare(r, t->storage.whole, t->width, t->height);
      t->storage.whole = 0;
    }
    texture_free(t, &batch);
  }
  delete_retired(&batch);
  r->held_count = count;
}

void gpu_renderer_sweep(GpuRenderer *r) {
  if (r) {
    /* The previous scene releases its tiles after drawing the new one.
     * During motion, keep room for the next row even if this draw used
     * the last pending tile. A memory trim always clears the pool. */
    size_t limit = r->deferred_count;
    /* A resting grid can drop every clipped row between swipes. Keep up
     * to four existing slots for the first reveal, at most 256 KiB. */
    size_t reserve = r->moving ? r->thumbnail_count : r->thumbnail_slot ? 4 : 0;
    sweep(r, reserve > limit ? reserve : limit);
  }
}

/* Sending a large image again takes longer than a frame on a phone. Those that leave
 * the scene stay for a return to their page, up to the pixels of two windows. */
static void keep_images(GpuRenderer *r, double room) {
  Retired batch = {0};
  Texture next[KEPT] = {0};
  size_t count = 0;
  for (int pass = 0; pass < 2; pass++) {
    Texture *from = pass ? r->kept : r->textures;
    size_t n = pass ? r->kept_count : r->texture_count;
    for (size_t i = 0; i < n; i++) {
      if (from[i].owner) {
        hold(r, &from[i], &batch);
        continue;
      }
      double bytes =
          (double)from[i].width * from[i].height * gpu_pixel_bytes(from[i].mask);
      if (from[i].state == TEXTURE_READY && from[i].image && count < KEPT &&
          bytes <= room) {
        next[count++] = from[i];
        room -= bytes;
      } else {
        texture_free(&from[i], &batch);
      }
    }
  }
  delete_retired(&batch);
  free(r->textures);
  memcpy(r->kept, next, sizeof next);
  r->kept_count = count;
  gpu_renderer_sweep(r);
}

void gpu_renderer_trim(GpuRenderer *r) {
  if (!r) {
    return;
  }
  for (int i = 0; i < THREE_TARGETS; i++) {
    target_free(&r->three[i].color);
    r->three[i] = (ThreeTarget){0};
  }
  textures_clear(r->kept, r->kept_count);
  r->kept_count = 0;
  sweep(r, 0);
}

void gpu_renderer_destroy(GpuRenderer *r) {
  if (!r) {
    return;
  }
  textures_clear(r->textures, r->texture_count);
  free(r->textures);
  gpu_renderer_trim(r);
  textures_clear(r->held, r->held_count);
  free(r->held);
  for (int i = 0; i < GPU_MAX_GROUPS; i++) {
    target_free(&r->layers[i]);
  }
  target_free(&r->warm);
  target_free(&r->below);
  glDeleteBuffers(VERTEX_BUFFERS, r->buffer);
  glDeleteVertexArrays(VERTEX_BUFFERS, r->vao);
  glDeleteProgram(r->general.program);
  glDeleteProgram(r->rows.program);
  glDeleteProgram(r->filter.program);
  glDeleteProgram(r->simple.program);
  glDeleteProgram(r->fill.program);
  glDeleteProgram(r->effect.program);
  free(r->effect_source);
  free(r->packed);
  free(r->previous);
  free(r->next);
  free(r->match);
  free(r);
}

#if ZIRAN_ANDROID_FRAME_TIMING
static uint64_t timing_now(void);

const uint64_t *gpu_renderer_upload_times(const GpuRenderer *r) {
  return r->upload_times;
}
#endif

static int match_textures(GpuRenderer *r, const GpuScene *s, int w, int h) {
  Texture *next = calloc(s->texture_count ? s->texture_count : 1, sizeof *next);
  if (!next) {
    return fail(r, "GPU texture table allocation failed");
  }
  int wanted[GPU_TEXTURE_BUCKETS] = {0};
  for (size_t i = s->texture_count; i-- > 0;) {
    const GpuTexture *t = &s->textures[i];
    int *head = &wanted[(t->id ^ t->hash) % GPU_TEXTURE_BUCKETS];
    next[i].next = *head;
    *head = (int)i + 1;
  }
  reuse_textures(s, next, wanted, r->textures, r->texture_count);
  reuse_textures(s, next, wanted, r->kept, r->kept_count);
  reuse_textures(s, next, wanted, r->held, r->held_count);
  r->deferred_count = 0;
  r->thumbnail_count = r->thumbnail_slot = 0;
  /* The table includes decoded tiles around the viewport. Measure their
   * common size here, before a glide can outrun the visible pictures. */
  int matches = 0, width = 0, height = 0;
  for (size_t i = 0; i < s->texture_count; i++) {
    const GpuTexture *t = &s->textures[i];
    if (r->thumbnail_count < SPARES && can_recycle(t->image)) {
      r->thumbnail_count++;
      if (width != t->width || height != t->height) {
        width = t->width;
        height = t->height;
        matches = 0;
      }
      if (++matches == 4 && width <= r->texture_limit && height <= r->texture_limit) {
        r->thumbnail_slot = i + 1;
      }
    }
    if (next[i].state == TEXTURE_READY) {
      continue;
    }
    next[i] = (Texture){.hash = t->hash,
                        .image = t->id,
                        .width = t->width,
                        .height = t->height,
                        .mask = t->mask};
    if (t->image && t->image->pixels && !t->image->fragment) {
      next[i].state = TEXTURE_DEFERRED;
      r->deferred_count++;
    }
  }
#if ZIRAN_ANDROID_FRAME_TIMING
  r->upload_times[GPU_TABLE_MATCHED] = timing_now();
#endif
  keep_images(r, 2.0 * 4 * w * h);
#if ZIRAN_ANDROID_FRAME_TIMING
  r->upload_times[GPU_OLD_RETIRED] = timing_now();
#endif
  r->textures = next;
  r->texture_count = s->texture_count;
  return 1;
}

/* Refill a whole retired tile. Its dimensions, mapping and GL parameters
 * already match. A new picture always replaces every pixel before drawing. */
static int refill(GpuRenderer *r, Texture *out, const GpuTexture *t) {
  if (!can_recycle(t->image)) {
    return 0;
  }
  for (size_t i = 0; i < r->spare_count; i++) {
    Spare *slot = &r->spare[i];
    if (slot->width == t->width && slot->height == t->height) {
      out->storage.whole = take_spare(r, i);
      glBindTexture(GL_TEXTURE_2D, out->storage.whole);
      glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, t->width, t->height, GL_RGBA,
                      GL_UNSIGNED_BYTE, t->image->pixels);
      return 1;
    }
  }
  return 0;
}

static GLuint create_texture(const GpuTexture *t, int w, int h,
                             const unsigned char *pixels) {
  GLuint id = 0;
  glGenTextures(1, &id);
  glBindTexture(GL_TEXTURE_2D, id);
  /* ES 3 can allocate the final storage for a recyclable thumbnail up
   * front. Its first upload and later refills then use the same path.
   * Desktop GL 4.1 does not require immutable texture storage. */
#ifndef ZIRAN_GL_CORE
  if (w == t->width && h == t->height && can_recycle(t->image)) {
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
    if (pixels) {
      glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    }
  } else
#endif
  {
    int single = gpu_pixel_bytes(t->mask) == 1;
    glTexImage2D(GL_TEXTURE_2D, 0, single ? GL_R8 : GL_RGBA8, w, h, 0,
                 single ? GL_RED : GL_RGBA, GL_UNSIGNED_BYTE, pixels);
  }
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  /* Fresh GL textures already magnify linearly and repeat on both axes. */
  if (!t->image || !t->image->fragment) {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  }
  return id;
}

static int has_scroll_axis(const GpuScene *s) {
  for (size_t i = 0; i < s->motion_count; i++) {
    if (s->motions[i].axis) {
      return 1;
    }
  }
  return 0;
}

/* Prepare one empty slot per transfer-free frame, or two for a large grid
 * so a short glide can cover a full screen. Clipped pixels stay on the CPU. */
static int reserve_thumbnails(GpuRenderer *r, const GpuScene *s) {
  if (!r->moving || !r->thumbnail_slot || r->previous_capture != s->capture_id ||
      s->fade_base) {
    return 1;
  }
  const GpuTexture *t = &s->textures[r->thumbnail_slot - 1];
  if (!spare_fits(r, r->thumbnail_count, t->width, t->height) || !has_scroll_axis(s)) {
    return 1;
  }
  glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
  int count = r->thumbnail_count >= 16 ? 2 : 1;
  do {
    GLuint id = create_texture(t, t->width, t->height, NULL);
    if (CHECK_ERRORS && glGetError() != GL_NO_ERROR) {
      glDeleteTextures(1, &id);
      return fail(r, "GPU thumbnail allocation failed");
    }
    add_spare(r, id, t->width, t->height);
  } while (--count && spare_fits(r, r->thumbnail_count, t->width, t->height));
  return 1;
}

static int upload_tiles(GpuRenderer *r, Texture *out, const GpuTexture *t,
                        const unsigned char *pixels) {
  int step_x = t->width > r->texture_limit ? r->texture_limit - 2 : t->width;
  int step_y = t->height > r->texture_limit ? r->texture_limit - 2 : t->height;
  size_t cols = 1 + (t->width - 1) / step_x;
  size_t rows = 1 + (t->height - 1) / step_y;
  if (cols > SIZE_MAX / rows / sizeof(Tile)) {
    return fail(r, "GPU tile size overflow");
  }
  Tile *tiles = calloc(cols * rows, sizeof *tiles);
  if (!tiles) {
    return fail(r, "GPU tile allocation failed");
  }
  out->storage.tiles = tiles;
  out->tile_count = cols * rows;
  glPixelStorei(GL_UNPACK_ROW_LENGTH, t->width);
  /* A one-texel halo on each interior edge preserves linear filtering. */
  for (size_t row = 0; row < rows; row++) {
    for (size_t col = 0; col < cols; col++) {
      int x = (int)(col * step_x), y = (int)(row * step_y);
      int cw = t->width - x < step_x ? t->width - x : step_x;
      int ch = t->height - y < step_y ? t->height - y : step_y;
      int left = x > 0, top = y > 0;
      int tw = cw + left + (cw < t->width - x);
      int th = ch + top + (ch < t->height - y);
      Tile *tile = &tiles[row * cols + col];
      *tile =
          (Tile){.bounds = {x ? x / (float)t->width : -FLT_MAX,
                            y ? y / (float)t->height : -FLT_MAX,
                            cw < t->width - x ? (x + cw) / (float)t->width : FLT_MAX,
                            ch < t->height - y ? (y + ch) / (float)t->height : FLT_MAX},
                 .mapping = {t->width / (float)tw, t->height / (float)th,
                             -(x - left) / (float)tw, -(y - top) / (float)th}};
      glPixelStorei(GL_UNPACK_SKIP_PIXELS, x - left);
      glPixelStorei(GL_UNPACK_SKIP_ROWS, y - top);
      tile->id = create_texture(t, tw, th, pixels);
    }
  }
  glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
  glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
  glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
  return 1;
}

static int upload_pixels(GpuRenderer *r, Texture *out, const GpuTexture *t) {
  if (t->width <= 0 || t->height <= 0 || r->texture_limit < 3) {
    return fail(r, "invalid scene texture dimensions or GPU limit");
  }
  if (t->mask > GPU_MASK && !r->host.text_kinds) {
    return fail(r, "this renderer was created without the text kinds");
  }
  if ((size_t)t->width > SIZE_MAX / (size_t)t->height / gpu_pixel_bytes(t->mask)) {
    return fail(r, "GPU tile size overflow");
  }
  const unsigned char *pixels = t->image ? t->image->pixels : t->pixels;
  if (!pixels) {
    return fail(r, "an image of the scene went with the context it was drawn in");
  }
  if (t->width > r->texture_limit || t->height > r->texture_limit) {
    return upload_tiles(r, out, t, pixels);
  }
  if (!r->spare_count || !refill(r, out, t)) {
    out->storage.whole = create_texture(t, t->width, t->height, pixels);
  }
  return 1;
}

static void unpack_pixels(void) {
  glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
  /* Ordinary grid images are tightly packed. Set the unpack state once
   * per batch. Only a tiled upload changes it and restores it afterward. */
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
  glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
  glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
}

static int prepare_tile(GpuRenderer *r, GpuImage *image, Texture *slot) {
  if (!r || !can_recycle(image) || !image->pixels || image->width > r->texture_limit ||
      image->height > r->texture_limit || (!slot && !room_to_hold(r))) {
    return 0;
  }
  GpuTexture source = {
      .id = image->id, .width = image->width, .height = image->height, .image = image};
  Texture tile = {.image = image->id, .width = image->width, .height = image->height};
  unpack_pixels();
  if (!refill(r, &tile, &source)) {
    tile.storage.whole =
        create_texture(&source, image->width, image->height, image->pixels);
  }
  if (glGetError() != GL_NO_ERROR) {
    glDeleteTextures(1, &tile.storage.whole);
    return 0;
  }
  gpu_image_retain(image);
  tile.owner = image;
  tile.state = TEXTURE_READY;
  if (slot) {
    tile.hash = slot->hash;
    *slot = tile;
    r->deferred_count--;
  } else {
    /* A later capture matches this decode by image ID. */
    r->held[r->held_count++] = tile;
  }
  gpu_image_uploaded(image);
  return 1;
}

int gpu_renderer_prepare_tile(GpuRenderer *r, GpuImage *image) {
  return prepare_tile(r, image, NULL);
}

static int stage_texture(GpuRenderer *r, const GpuScene *s, size_t index, int *head) {
  Texture *out = &r->textures[index];
  const GpuTexture *t = &s->textures[index];
  if (!*head) {
    unpack_pixels();
  }
  if (out->state == TEXTURE_DEFERRED) {
    r->deferred_count--;
    out->state = TEXTURE_PENDING;
  }
#if ZIRAN_ANDROID_FRAME_TIMING
  uint64_t start = timing_now();
  size_t spares = r->spare_count;
#endif
  if (upload_pixels(r, out, t) < 0) {
    return -1;
  }
#if ZIRAN_ANDROID_FRAME_TIMING
  uint64_t end = timing_now();
  int slot = spares == r->spare_count ? GPU_CREATE_START : GPU_REFILL_START;
  uint64_t *pair = r->upload_times + slot;
  if (start && end >= start && (!pair[0] || end - start > pair[1] - pair[0])) {
    pair[0] = start;
    pair[1] = end;
  }
#endif
  out->next = *head;
  *head = (int)index + 1;
  return 1;
}

/* Check all transfers together before releasing any CPU pixels. On failure
 * the pending slots cannot match, so the next draw retries the entire batch. */
static int finish_textures(GpuRenderer *r, const GpuScene *s, int head) {
  if (head && CHECK_ERRORS && glGetError() != GL_NO_ERROR) {
    return fail(r, "GPU scene texture upload failed");
  }
  while (head) {
    Texture *out = &r->textures[head - 1];
    GpuImage *image = s->textures[head - 1].image;
    head = out->next;
    out->state = TEXTURE_READY;
    if (image && image->renewable) {
      gpu_image_retain(image);
      out->owner = image;
      gpu_image_uploaded(image);
    }
  }
  return 1;
}

/* A new table needs its ordinary textures immediately. Warm draws and
 * stretched layers also need every row beyond the scrolling clip. */
static int upload_textures(GpuRenderer *r, const GpuScene *s, int w, int h, int defer) {
  int same = same_textures(r, s, w, h);
  /* Motion can start or stop without replacing the texture table. */
  r->moving = s->motion_count != 0;
#if ZIRAN_ANDROID_FRAME_TIMING
  if (same) {
    /* A retained scene has no retirement work. Clear every boundary even
     * when no pending texture needs the visibility pass. */
    uint64_t matched = timing_now();
    r->upload_times[GPU_TABLE_MATCHED] = matched;
    r->upload_times[GPU_OLD_RETIRED] = matched;
    r->upload_times[GPU_IMMEDIATE_READY] = matched;
    r->upload_times[GPU_TRANSFERS_DONE] = matched;
  }
#endif
  if (same && !r->deferred_count) {
    return defer ? reserve_thumbnails(r, s) : 1;
  }
  if (!same && match_textures(r, s, w, h) < 0) {
    return -1;
  }
  int staged = 0;
  if (!same || !defer) {
    for (size_t i = 0; i < s->texture_count; i++) {
      const Texture *t = &r->textures[i];
      if (t->state == TEXTURE_READY || (defer && t->state == TEXTURE_DEFERRED)) {
        continue;
      }
      if (stage_texture(r, s, i, &staged) < 0) {
        return -1;
      }
    }
  }
#if ZIRAN_ANDROID_FRAME_TIMING
  r->upload_times[GPU_IMMEDIATE_READY] = timing_now();
#endif
  /* Motion can reveal several quads of the same image. Upload it once
   * on first use without scanning the whole table again for each reveal. */
  for (size_t i = 0; r->deferred_count && i < r->next_count; i++) {
    int index = r->next[i].texture;
    if (index >= 0 && r->textures[index].state == TEXTURE_DEFERRED &&
        stage_texture(r, s, index, &staged) < 0) {
      return -1;
    }
  }
#if ZIRAN_ANDROID_FRAME_TIMING
  r->upload_times[GPU_TRANSFERS_DONE] = timing_now();
#endif
  if (same && defer && !staged) {
    return reserve_thumbnails(r, s);
  }
  return finish_textures(r, s, staged);
}

/* Visible quads are already in paint order. Pack long scrolling lists once
 * per frame, keeping the captured vertices intact for the next movement. */
static int upload_visible(GpuRenderer *r, const GpuScene *s) {
  size_t count = r->next_count * 6;
  if (count > r->packed_capacity) {
    GpuVertex *grown = realloc(r->packed, count * sizeof *grown);
    if (!grown) {
      return fail(r, "GPU visible vertex allocation failed");
    }
    r->packed = grown;
    r->packed_capacity = count;
  }
  for (size_t i = 0; i < r->next_count; i++) {
    memcpy(r->packed + 6 * i, s->vertices + r->next[i].first, 6 * sizeof(GpuVertex));
  }

  /* Some drivers serialize writes even to disjoint ranges of one buffer.
   * Keep the last two compact uploads in separate objects. Reserve slot zero
   * for full scenes and oversized uploads to bound the rotating storage. */
  if (count) {
    r->stream =
        count > (256 * 1024) / sizeof(GpuVertex) ? 0 : r->stream % STREAM_SLOTS + 1;
    glBindBuffer(GL_ARRAY_BUFFER, r->buffer[r->stream]);
    if (!r->stream || count > r->stream_capacity[r->stream]) {
      glBufferData(GL_ARRAY_BUFFER, count * sizeof(GpuVertex), r->packed,
                   GL_STREAM_DRAW);
      r->stream_capacity[r->stream] = count;
    } else {
      glBufferSubData(GL_ARRAY_BUFFER, 0, count * sizeof(GpuVertex), r->packed);
    }
  }
  return 1;
}

/* A fade changes only colors. A skipped frame or a disappearing thumb can
 * invalidate the offsets, so patch only an exact match for the last layout. */
static int upload_fades(GpuRenderer *r, const GpuScene *s, int defer) {
  if (!s->fade_base || r->uploaded_id != s->fade_base) {
    return 0;
  }
  glBindBuffer(GL_ARRAY_BUFFER, r->buffer[r->stream]);
  if (!r->compact) {
    for (size_t i = 0; i < s->fade_count; i++) {
      const GpuFade *fade = &s->fades[i];
      glBufferSubData(GL_ARRAY_BUFFER, fade->first * sizeof(GpuVertex),
                      fade->count * sizeof(GpuVertex), s->vertices + fade->first);
    }
    return 1;
  }
  if (!defer || r->previous_count != r->next_count ||
      r->previous_capture != s->capture_id) {
    return 0;
  }
  for (size_t i = 0; i < r->next_count; i++) {
    if (r->previous[i].first != r->next[i].first) {
      return 0;
    }
  }
  for (size_t i = 0; i < r->next_count; i++) {
    if (r->previous[i].key != r->next[i].key) {
      GpuVertex *quad = r->packed + 6 * i;
      memcpy(quad, s->vertices + r->next[i].first, 6 * sizeof *quad);
      glBufferSubData(GL_ARRAY_BUFFER, (6 * i) * sizeof *quad, 6 * sizeof *quad, quad);
    }
  }
  return 1;
}

static int upload(GpuRenderer *r, const GpuScene *s, int w, int h, int defer) {
#if ZIRAN_ANDROID_FRAME_TIMING
  memset(r->upload_times, 0, sizeof r->upload_times);
  r->upload_times[GPU_UPLOAD_START] = timing_now();
#endif
  /* A replacement capture between slides can still contain clipped rows.
   * Keep their pixels on the CPU until a draw needs them. Vertex packing
   * remains specific to motion, where the visible subset changes often. */
  if (upload_textures(r, s, w, h, defer) < 0) {
    r->texture_capture = 0;
    return -1;
  }
  r->texture_capture = s->capture_id;
#if ZIRAN_ANDROID_FRAME_TIMING
  r->upload_times[GPU_TEXTURES_READY] = timing_now();
#endif
  int pack = defer && s->motion_count;
  if (upload_fades(r, s, pack)) {
    return 1;
  }
  /* Only copy when the packed transfer saves at least as many bytes as we copy. */
  r->compact = pack && r->next_count * 6 <= s->vertex_count / 2;
  if (r->compact) {
    return upload_visible(r, s);
  }
  r->stream = 0;
  glBindBuffer(GL_ARRAY_BUFFER, r->buffer[0]);
  glBufferData(GL_ARRAY_BUFFER, s->vertex_count * sizeof(GpuVertex), s->vertices,
               GL_STATIC_DRAW);
  return 1;
}

/* Animation replaces lookup data and uniforms, never the linked program. */
static int build_effect(GpuRenderer *r, Program *out, const char *source) {
  size_t n = strlen(fragment_source) + strlen(source) + 32;
  char *body = malloc(n);
  if (!body) {
    return fail(r, "GPU effect allocation failed");
  }
  snprintf(body, n, "#define PROCEDURAL\n%s\n%s", fragment_source, source);
  GLuint vs = shader(r, GL_VERTEX_SHADER, vertex_source);
  Program next = {0};
  int ok = vs && build(r, &next, vs, body);
  glDeleteShader(vs);
  free(body);
  if (!ok) {
    glDeleteProgram(next.program);
    return -1;
  }
  *out = next;
  r->current = NULL;
  return 1;
}

static int effect_program(GpuRenderer *r, const char *source) {
  if (r->effect_source && !strcmp(source, r->effect_source)) {
    return 1;
  }
  char *key = strdup(source);
  if (!key) {
    return fail(r, "GPU effect allocation failed");
  }
  Program next;
  if (build_effect(r, &next, source) < 0) {
    free(key);
    return -1;
  }
  free(r->effect_source);
  glDeleteProgram(r->effect.program);
  r->effect_source = key;
  r->effect = next;
  r->effect_params = glGetUniformLocation(next.program, "data[0]");
  r->current = &r->effect;
  return 1;
}

static void draw_tile(GpuRenderer *r, GLuint id, const Tile *tile, int first,
                      int count) {
  static const Tile whole = {.bounds = {-FLT_MAX, -FLT_MAX, FLT_MAX, FLT_MAX},
                             .mapping = {1, 1, 0, 0}};
  /* Uniforms belong to the linked program. A strip of different images can
   * keep one UV mapping until a tiled image needs a subrectangle. */
  Program *p = r->current;
  if (tile || !p->whole_texture) {
    p->whole_texture = !tile;
    if (!tile) {
      tile = &whole;
    }
    glUniform4fv(p->tile_bounds, 1, tile->bounds);
    glUniform4fv(p->tile_mapping, 1, tile->mapping);
  }
  glBindTexture(GL_TEXTURE_2D, id);
  glDrawArrays(GL_TRIANGLES, first, count);
}

typedef struct {
  int first, count;
} VertexRange;

/* Walk the visible quads alongside their original batches. Damage repair
 * can skip whole groups, so advance past any omitted batches first. */
static VertexRange vertex_range(const GpuRenderer *r, const GpuBatch *b,
                                size_t *cursor) {
  if (!r->compact) {
    return (VertexRange){b->first, b->count};
  }
  while (*cursor < r->next_count && r->next[*cursor].first < b->first) {
    (*cursor)++;
  }
  size_t first = *cursor;
  while (*cursor < r->next_count && r->next[*cursor].first < b->first + b->count) {
    (*cursor)++;
  }
  return (VertexRange){(int)(6 * first), (int)(6 * (*cursor - first))};
}

static void draw_texture(GpuRenderer *r, const GpuScene *s, VertexRange range,
                         const Texture *t) {
  if (!t->tile_count) {
    draw_tile(r, t->storage.whole, NULL, range.first, range.count);
    return;
  }
  /* Batches mix overlapping textured and solid quads. Preserve paint order,
   * and draw solids once even when their batch uses a tiled texture. */
  for (int first = range.first; first < range.first + range.count; first += 6) {
    const GpuVertex *v = (r->compact ? r->packed : s->vertices) + first;
    if (v->params[2] <= .5f) {
      draw_tile(r, 0, NULL, first, 6);
      continue;
    }
    float lo[2] = {v->uv[0], v->uv[1]}, hi[2] = {v->uv[0], v->uv[1]};
    for (int j = 1; j < 6; j++) {
      for (int k = 0; k < 2; k++) {
        lo[k] = fminf(lo[k], v[j].uv[k]);
        hi[k] = fmaxf(hi[k], v[j].uv[k]);
      }
    }
    for (size_t j = 0; j < t->tile_count; j++) {
      const Tile *tile = &t->storage.tiles[j];
      if (hi[0] < tile->bounds[0] || hi[1] < tile->bounds[1] ||
          lo[0] >= tile->bounds[2] || lo[1] >= tile->bounds[3]) {
        continue;
      }
      draw_tile(r, tile->id, tile, first, 6);
    }
  }
}

static size_t damage_bucket(uint64_t key, size_t mask) {
  return (size_t)(key ^ (key >> 32)) & mask;
}

static void include(float *area, const float *bounds) {
  area[0] = fminf(area[0], bounds[0]);
  area[1] = fminf(area[1], bounds[1]);
  area[2] = fmaxf(area[2], bounds[2]);
  area[3] = fmaxf(area[3], bounds[3]);
}

static int touches(const float *a, const float *b) {
  return a[0] < b[2] && b[0] < a[2] && a[1] < b[3] && b[1] < a[3];
}

static void clip_bounds(const GpuClip *clips, int count, float sx, float sy,
                        float *box) {
  for (int j = 0; j < count; j++) {
    float edge[4];
    if (upright_edges(&clips[j], sx, sy, edge)) {
      /* Retain the full softened edge even when the current batch can
       * use a hard scissor. Batching can change between captures. */
      box[0] = fmaxf(box[0], floorf(edge[0] - 1) / sx);
      box[1] = fmaxf(box[1], floorf(edge[1] - 1) / sy);
      box[2] = fminf(box[2], ceilf(edge[2] + 1) / sx);
      box[3] = fminf(box[3], ceilf(edge[3] + 1) / sy);
    }
  }
}

/* A decoded picture can already belong to the current capture. Predict
 * the next rows without changing the displayed pose or the damage history. */
int gpu_renderer_prepare_reveal(GpuRenderer *r, const GpuScene *s, double time) {
  if (!r || !s || !r->deferred_count || !r->uploaded_id || r->uploaded_id != s->id ||
      r->texture_capture != s->capture_id || r->last_target) {
    return 0;
  }
  float span[2];
  gpu_scene_span(s, span);
  for (size_t i = 0; i < s->motion_count; i++) {
    const GpuMotion *m = &s->motions[i];
    if (!m->axis || m->follows || m->count < 2) {
      continue;
    }
    AppPose next = app_motion_at(s->poses + m->pose, m->count, time);
    float shift = next.transform[m->axis] - m->now.transform[m->axis];
    if (!shift) {
      continue;
    }
    int axis = m->axis - 4;
    float box[4] = {0, 0, span[0], span[1]};
    int clipped = 0;
    /* Visit the leading edge first in either direction of travel. */
    for (int j = m->first; j < m->end; j++) {
      const GpuBatch *b = &s->batches[shift < 0 ? j : m->end - 1 - (j - m->first)];
      if (b->kind != GPU_DRAW || b->texture < 0 ||
          r->textures[b->texture].state != TEXTURE_DEFERRED) {
        continue;
      }
      GpuImage *image = s->textures[b->texture].image;
      if (!can_recycle(image)) {
        continue;
      }
      if (!clipped) {
        /* The outer port is shared. Inner clips move with the pictures. */
        if (b->clip_count < m->clips) {
          continue;
        }
        clip_bounds(b->clips, m->clips, r->previous_w / span[0],
                    r->previous_h / span[1], box);
        box[axis] -= shift;
        box[axis + 2] -= shift;
        clipped = 1;
      }
      if (touches(b->extent, box)) {
        return prepare_tile(r, image, &r->textures[b->texture]);
      }
    }
  }
  return 0;
}

/* Clip before combining damage. Two hidden rows on opposite sides of a
 * scroll port would otherwise invalidate everything between them. Keep raw
 * scene geometry intact so motion can reveal the rows on a later frame. */
static int visible_quads(GpuRenderer *r, const GpuScene *s, const float *span, float sx,
                         float sy) {
  size_t n = s->vertex_count / 6;
  if (n > r->next_capacity) {
    VisibleQuad *grown = realloc(r->next, n * sizeof *grown);
    if (!grown) {
      return 0;
    }
    r->next = grown;
    r->next_capacity = n;
  }
  r->next_count = 0;
  r->prepare_three = 0;
  size_t canvases = 0;
  size_t fade = 0;
  for (size_t i = 0; i < s->batch_count; i++) {
    const GpuBatch *b = &s->batches[i];
    float box[4] = {0, 0, span[0], span[1]};
    int visible = touches(b->extent, box);
    /* Populate at most one stationary neighbor before a swipe. A changing
     * offscreen canvas must not compete with the visible animation. Only
     * prepare sets that fit together in the existing color target cache. */
    if (b->kind == GPU_THREE && r->host.three_serial && !s->motion_count &&
        ++canvases <= THREE_TARGETS) {
      uint64_t serial = r->host.three_serial(b->three);
      uint64_t *last = &r->last_three[canvases - 1];
      if (!visible && serial && serial == *last && !r->prepare_three) {
        float tw = ceilf(b->width * (b->three_dpr ? b->three_dpr : sx));
        float th = ceilf(b->height * (b->three_dpr ? b->three_dpr : sy));
        if (tw <= r->three_limit && th <= r->three_limit && tw * th <= THREE_PIXELS) {
          r->prepare_three = i + 1;
          for (int k = 0; k < THREE_TARGETS; k++) {
            if (r->three[k].serial == serial && r->three[k].color.w == tw &&
                r->three[k].color.h == th) {
              r->prepare_three = 0;
              break;
            }
          }
        }
      }
      *last = serial;
    }
    if (!visible) {
      continue;
    }
    clip_bounds(b->clips, b->clip_count, sx, sy, box);
    /* A skipped batch may also contain the next fade. */
    while (fade < s->fade_count && s->fades[fade].first < b->first) {
      fade++;
    }
    for (int v = b->first; v < b->first + b->count; v += 6) {
      /* Fade records follow paint order. A vanished thumb must damage its
       * old pixels once, then compare equal to its removal on idle refill. */
      if (fade < s->fade_count && s->fades[fade].first == v) {
        const GpuFade *f = &s->fades[fade++];
        if (f->out && f->opacity == 0) {
          continue;
        }
      }
      const GpuQuad *q = &s->quads[v / 6];
      const float *p = q->bounds;
      float x = p[0] > box[0] ? p[0] : box[0];
      float y = p[1] > box[1] ? p[1] : box[1];
      float right = p[2] < box[2] ? p[2] : box[2];
      float bottom = p[3] < box[3] ? p[3] : box[3];
      if (right > x && bottom > y) {
        int texture = b->kind == GPU_DRAW ? b->texture : -1;
        r->next[r->next_count++] =
            (VisibleQuad){q->key, {x, y, right, bottom}, v, texture};
      }
    }
  }
  if (canvases > THREE_TARGETS) {
    r->prepare_three = 0;
  }
  return 1;
}

/* Track a few distant edits without allocating per quad. A broad change
 * (e.g. scrolling) quickly returns to one bounding box. */
static void mark_damage(Damage *d, const float *bounds) {
  include(d->bounds, bounds);
  if (d->count < 0) {
    return;
  }
  if (++d->marks > 32) {
    d->count = -1;
    return;
  }
  float box[4];
  memcpy(box, bounds, sizeof box);
  for (int i = 0; i < d->count;) {
    const float *p = d->pieces[i];
    if (p[0] > box[2] + 8 || box[0] > p[2] + 8 || p[1] > box[3] + 8 ||
        box[1] > p[3] + 8) {
      i++;
      continue;
    }
    include(box, p);
    --d->count;
    if (i != d->count) {
      memcpy(d->pieces[i], d->pieces[d->count], sizeof box);
    }
    i = 0;
  }
  if (d->count == GPU_REPAIR_LIMIT) {
    d->count = -1;
  } else {
    memcpy(d->pieces[d->count++], box, sizeof box);
  }
}

static int changes(GpuRenderer *r, const GpuScene *s, unsigned fbo, int w, int h,
                   Damage *damage) {
  float *area = damage->bounds;
  area[0] = area[1] = INFINITY;
  area[2] = area[3] = -INFINITY;
  float span[2];
  gpu_scene_span(s, span);
  if (!r->previous_valid || r->previous_target != fbo || r->previous_w != w ||
      r->previous_h != h || memcmp(r->previous_span, span, sizeof span) ||
      memcmp(r->previous_gamma, s->capture.text_gamma, sizeof r->previous_gamma) ||
      memcmp(r->previous_background, s->background, sizeof s->background)) {
    return 0;
  }
  size_t n = r->next_count, m = r->previous_count;
  /* Motion and fades update the captured quads in place. Their paint order
   * cannot change until a new capture, even if we skipped animation frames.
   * Scene addresses can be recycled, so compare the original capture IDs. */
  if (s->capture_id && s->capture_id == r->previous_capture) {
    /* Merge by vertex offset. Rows may enter or leave the clip independently. */
    size_t i = 0, j = 0;
    while (i < n || j < m) {
      if (j == m || (i < n && r->next[i].first < r->previous[j].first)) {
        mark_damage(damage, r->next[i++].bounds);
      } else if (i == n || r->previous[j].first < r->next[i].first) {
        mark_damage(damage, r->previous[j++].bounds);
      } else {
        if (r->next[i].key != r->previous[j].key) {
          mark_damage(damage, r->previous[j].bounds);
          mark_damage(damage, r->next[i].bounds);
        }
        i++;
        j++;
      }
    }
    return 1;
  }
  /* Identical ends cannot cross any paint-order change in the middle.
   * Peel them before indexing, even when insertion or deletion
   * shifts every index in the suffix. */
  size_t first = 0;
  while (first < n && first < m && r->next[first].key == r->previous[first].key) {
    first++;
  }
  while (n > first && m > first && r->next[n - 1].key == r->previous[m - 1].key) {
    n--;
    m--;
  }
  n -= first;
  m -= first;
  if (!n || !m || (n == 1 && m == 1)) {
    for (size_t i = 0; i < n; i++) {
      mark_damage(damage, r->next[first + i].bounds);
    }
    for (size_t i = 0; i < m; i++) {
      mark_damage(damage, r->previous[first + i].bounds);
    }
    return 1;
  }
  /* Link the old quads in paint order, so repeated keys pair with their
   * earliest remaining occurrence. Each match leaves the chain once. */
  size_t buckets = 1;
  while (buckets < m) {
    buckets *= 2;
  }
  if (m + buckets > r->match_capacity) {
    size_t *grown = realloc(r->match, (m + buckets) * sizeof *grown);
    if (!grown) {
      return 0;
    }
    r->match = grown;
    r->match_capacity = m + buckets;
  }
  size_t *heads = r->match, *links = heads + buckets;
  memset(heads, 0, buckets * sizeof *heads);
  const VisibleQuad *old = r->previous + first;
  for (size_t i = m; i-- > 0;) {
    size_t slot = damage_bucket(old[i].key, buckets - 1);
    links[i] = heads[slot];
    heads[slot] = i + 1;
  }
  /* Repeated artwork can put many copies of one key in the path of a
   * different key. Bound collision work by the size of the changed ranges. */
  size_t latest = 0, probes = 4 * (m + n);
  for (size_t i = 0; i < n; i++) {
    const VisibleQuad *q = &r->next[first + i];
    size_t *link = &heads[damage_bucket(q->key, buckets - 1)];
    while (*link && old[*link - 1].key != q->key) {
      if (!probes--) {
        return 0;
      }
      link = &links[*link - 1];
    }
    size_t found = *link;
    if (found) {
      *link = links[found - 1];
    }
    /* Inserted quads and those crossing an earlier match need repainting. */
    if (!found || found < latest) {
      mark_damage(damage, q->bounds);
    } else {
      latest = found;
    }
  }
  for (size_t i = 0; i < buckets; i++) {
    for (size_t at = heads[i]; at; at = links[at - 1]) {
      mark_damage(damage, old[at - 1].bounds);
    }
  }
  return 1;
}

static void remember(GpuRenderer *r, const GpuScene *s, unsigned fbo, int w, int h) {
  VisibleQuad *old = r->previous;
  size_t capacity = r->previous_capacity;
  r->previous = r->next;
  r->previous_capacity = r->next_capacity;
  r->previous_count = r->next_count;
  r->next = old;
  r->next_capacity = capacity;
  r->previous_capture = s->capture_id;
  r->previous_target = fbo;
  r->previous_w = w;
  r->previous_h = h;
  memcpy(r->previous_background, s->background, sizeof s->background);
  gpu_scene_span(s, r->previous_span);
  memcpy(r->previous_gamma, s->capture.text_gamma, sizeof r->previous_gamma);
  r->previous_valid = 1;
}

static void physical(const float *area, float sx, float sy, int w, int h, int *out) {
  memset(out, 0, 4 * sizeof *out);
  if (!(area[2] > area[0] && area[3] > area[1])) {
    return;
  }
  int x0 = (int)fmaxf(0, floorf(area[0] * sx) - 1);
  int y0 = (int)fmaxf(0, floorf(area[1] * sy) - 1);
  int x1 = (int)fminf(w, ceilf(area[2] * sx) + 1);
  int y1 = (int)fminf(h, ceilf(area[3] * sy) + 1);
  if (x1 > x0 && y1 > y0) {
    out[0] = x0;
    out[1] = h - y1;
    out[2] = x1 - x0;
    out[3] = y1 - y0;
  }
}

static uint64_t timing_now(void) {
  struct timespec time;
  if (clock_gettime(CLOCK_MONOTONIC, &time)) {
    return 0;
  }
  return (uint64_t)time.tv_sec * UINT64_C(1000000000) + (uint64_t)time.tv_nsec;
}

static int frame_timing(void) {
  static int timing = -1;
  if (timing < 0) {
    const char *value = getenv("ZIRAN_FRAME_TIMING");
    timing = value && !strcmp(value, "1");
  }
  return timing;
}

/* Multiple passes repeat batch traversal. Only split when the padded
 * pixel regions are disjoint and save at least three quarters of the fill. */
static int repair_rects(const Damage *d, float sx, float sy, int w, int h,
                        const int *whole, int *rects) {
  if (d->count < 2) {
    return 1;
  }
  double total = 0;
  for (int i = 0; i < d->count; i++) {
    int *a = rects + 4 * i;
    physical(d->pieces[i], sx, sy, w, h, a);
    if (!a[2] || !a[3]) {
      return 1;
    }
    total += (double)a[2] * a[3];
    for (int j = 0; j < i; j++) {
      const int *b = rects + 4 * j;
      if (a[0] < b[0] + b[2] && b[0] < a[0] + a[2] && a[1] < b[1] + b[3] &&
          b[1] < a[1] + a[3]) {
        return 1;
      }
    }
  }
  return total * 4 <= (double)whole[2] * whole[3] ? d->count : 1;
}

/* Keep an animating canvas writing to its own slot so it cannot evict
 * the two stationary neighbors. Batch order is only a replacement hint. */
static ThreeTarget *three_target(GpuRenderer *r, uint64_t serial, size_t batch, int w,
                                 int h) {
  ThreeTarget *oldest = r->three, *same = NULL;
  if (!serial || (int64_t)w * h > THREE_PIXELS) {
    return oldest;
  }
  for (int i = 0; i < THREE_TARGETS; i++) {
    ThreeTarget *t = &r->three[i];
    if (t->serial == serial && t->color.w == w && t->color.h == h) {
      return t;
    }
    if (t->used && t->batch == batch) {
      same = t;
    }
    if (t->used < oldest->used) {
      oldest = t;
    }
  }
  return same ? same : oldest;
}

/* Linear sampling halfway between the four original samples is the same
 * resolve as the 2:1 linear blit. For a rounded viewport height, interpolate
 * between two resolved rows using exactly the original texture coordinates. */
static int aligned_three(const GpuScene *s, const GpuBatch *b, float sx, float sy,
                         int w, int h) {
  const GpuVertex *v = s->vertices + b->first;
  float x = v->position[0] * sx, y = v->position[1] * sy;
  if (b->count != 6 || x != floorf(x) || y != floorf(y)) {
    return 0;
  }
  float extent = (v[5].position[1] - v[0].position[1]) * sy;
  if (ceilf(extent) != h) {
    return 0;
  }
  for (int i = 0; i < 6; i++) {
    if (v[i].position[0] * sx != x + v[i].uv[0] * w ||
        v[i].position[1] * sy != y + (1 - v[i].uv[1]) * extent) {
      return 0;
    }
  }
  return extent == h ? 1 : 2;
}

static const char *resolve_rows =
    "vec4 shade(vec2 uv,vec2 extent){float h=float(textureSize(image,0).y/2);"
    "float y=clamp(uv.y*h-.5,0.,h-1.);float row=floor(y);"
    "vec4 a=texture(image,vec2(uv.x,(row+.5)/h));"
    "vec4 b=texture(image,vec2(uv.x,(min(row+1.,h-1.)+.5)/h));"
    "return mix(a,b,y-row);}";

/* Keeps what TARGET shows for a layer that blends with it. */
static int keep_below(GpuRenderer *r, GLuint from, int w, int h) {
  if (target(r, &r->below, w, h, 0) < 0) {
    return -1;
  }
  glDisable(GL_SCISSOR_TEST);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, from);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, r->below.framebuffer);
  glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
  return 1;
}

/* Prepares the program that gives the layer of B its effect. */
static int filter_program(GpuRenderer *r, const GpuScene *s, const GpuBatch *b,
                          float scale, const Clipping *settled, const float *span) {
  if (!r->filter.program) {
    if (build_effect(r, &r->filter, gpu_effect_shader) < 0) {
      return -1;
    }
    r->filter_data = glGetUniformLocation(r->filter.program, "data[0]");
    use(r, &r->filter);
    glUniform1i(glGetUniformLocation(r->filter.program, "under"), 1);
  }
  const AppEffect *effect = b->effect;
  const float *box = s->vertices[b->first].box, *value = effect->value;
  int matrix = effect->kind == EFFECT_COLORS, blend = effect->kind == EFFECT_BLEND;
  float data[9][4] = {{(float)effect->kind, blend ? value[0] : 0,
                       fmaxf(0, log2f(fmaxf(1e-3f, b->sigma * scale * .5f)))},
                      {box[0] / span[0], 1 - (box[1] + box[3]) / span[1],
                       (box[0] + box[2]) / span[0], 1 - box[1] / span[1]},
                      {b->sigma / span[0], b->sigma / span[1], b->shift[0] / span[0],
                       -b->shift[1] / span[1]}};
  if (effect->kind == EFFECT_SHADOW) {
    memcpy(data[3], value + 3, sizeof data[3]);
  }
  for (int row = 0; matrix && row < 4; row++) {
    memcpy(data[4 + row], value + (size_t)row * 5, sizeof data[0]);
    data[8][row] = value[row * 5 + 4];
  }
  if (blend) {
    glActiveTexture(GL_TEXTURE1);
    glBindSampler(1, 0);
    glBindTexture(GL_TEXTURE_2D, r->below.texture);
    glActiveTexture(GL_TEXTURE0);
  }
  set_clips(r, b, settled, &r->filter);
  glUniform2f(r->filter.size, span[0], span[1]);
  glUniform4fv(r->filter_data, 9, data[0]);
  return 1;
}

static int draw_region(GpuRenderer *r, const GpuScene *s, unsigned fbo, int w, int h,
                       const float *span, float sx, float sy, int partial) {
  /* Include pixels added by outward rounding and the antialias margin. */
  float repair[4] = {
      (float)r->scissor[0] / sx, (float)(h - r->scissor[1] - r->scissor[3]) / sy,
      (float)(r->scissor[0] + r->scissor[2]) / sx, (float)(h - r->scissor[1]) / sy};
  r->scissoring = partial;
  state(r, s, fbo, w, h);
  glClearColor(s->background[0], s->background[1], s->background[2], s->background[3]);
  glClear(GL_COLOR_BUFFER_BIT);
  int depth = 0;
  int fill_ready = 0;
  GLuint current = fbo;
  size_t cursor = 0;
  for (size_t i = 0; i < s->batch_count; i++) {
    const GpuBatch *b = &s->batches[i];
    GLuint tex = 0;
    int samples = 0;
    if (b->kind == GPU_GROUP_BEGIN) {
      if (partial && !touches(b->bounds, repair)) {
        i = (size_t)b->end;
        continue;
      }
      if (depth == GPU_MAX_GROUPS) {
        return fail(r, "GPU group limit exceeded");
      }
      if (target(r, &r->layers[depth], w, h, 0) < 0) {
        return -1;
      }
      current = r->layers[depth++].framebuffer;
      state(r, s, current, w, h);
      /* A mipmap mixes in what is around the layer's own area. */
      float edge = b->sigma;
      float area[4] = {b->bounds[0] - edge, b->bounds[1] - edge, b->bounds[2] + edge,
                       b->bounds[3] + edge};
      if (partial) {
        area[0] = fmaxf(area[0], repair[0]);
        area[1] = fmaxf(area[1], repair[1]);
        area[2] = fminf(area[2], repair[2]);
        area[3] = fminf(area[3], repair[3]);
      }
      int rect[4];
      physical(area, sx, sy, w, h, rect);
      glEnable(GL_SCISSOR_TEST);
      glScissor(rect[0], rect[1], rect[2], rect[3]);
      glClearColor(0, 0, 0, 0);
      glClear(GL_COLOR_BUFFER_BIT);
      clip_to_damage(r);
      continue;
    }
    if (b->kind != GPU_GROUP_END && !touches(b->extent, repair) &&
        (partial ||
         (s->motion_count && b->kind == GPU_THREE && r->host.three_serial)) &&
        r->prepare_three != i + 1) {
      continue;
    }
    if (b->kind == GPU_GROUP_END) {
      if (!depth) {
        return fail(r, "GPU group mismatch");
      }
      tex = r->layers[--depth].texture;
      current = depth ? r->layers[depth - 1].framebuffer : fbo;
      if (b->effect && b->effect->kind == EFFECT_BLEND &&
          keep_below(r, current, w, h) < 0) {
        return -1;
      }
      state(r, s, current, w, h);
    } else if (b->kind == GPU_THREE) {
      if (!r->host.three) {
        return fail(r, "Three GPU callback unavailable");
      }
      float width = ceilf(b->width * (b->three_dpr ? b->three_dpr : sx));
      float height = ceilf(b->height * (b->three_dpr ? b->three_dpr : sy));
      if (width > r->three_limit || height > r->three_limit) {
        return fail(r, "Three sampling surface exceeds GPU limit");
      }
      int tw = (int)width, th = (int)height;
      uint64_t serial = r->host.three_serial ? r->host.three_serial(b->three) : 0;
      if (r->host.three_samples && !b->three_single_sample && !b->three_multisample &&
          !serial && tw <= r->limit / 2 && th <= r->limit / 2) {
        samples = aligned_three(s, b, sx, sy, tw, th);
      }
      if (samples) {
        tw *= 2;
        th *= 2;
      }
      ThreeTarget *slot = three_target(r, serial, i, tw, th);
      Target *color = &slot->color;
      slot->used = ++r->three_draws;
      slot->batch = i;
      if (!serial || slot->serial != serial || color->w != tw || color->h != th) {
        slot->serial = 0;
        /* A single-sample canvas draws directly into the cached texture. */
        int need_depth = samples || b->three_single_sample ||
                         (!r->host.three_serial && !b->three_multisample);
        if (target(r, color, tw, th, need_depth) < 0) {
          return -1;
        }
        glBindVertexArray(0);
        glUseProgram(0);
        r->current = NULL;
        glViewport(0, 0, tw, th);
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_TRUE);
        glStencilMask(~0u);
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
        int result = (samples ? r->host.three_samples : r->host.three)(
            r->host.user, b->three, color->framebuffer, tw, th);
        if (!result) {
          return fail(r, "Three GPU callback failed");
        }
        if (result == GPU_THREE_COMPLETE) {
          slot->serial = serial;
        }
        state(r, s, current, w, h);
      }
      if (r->prepare_three == i + 1) {
        continue;
      }
      tex = color->texture;
    }
    VertexRange range = vertex_range(r, b, &cursor);
    if (!range.count) {
      continue;
    }
    const Texture *texture =
        b->kind == GPU_DRAW && b->texture >= 0 ? &r->textures[b->texture] : NULL;
    if (texture && texture->state == TEXTURE_DEFERRED) {
      continue;
    }
    Clipping settled;
    settle_clips(s, b, sx, sy, w, h, &settled);
    if (settled.cut && !cut(r, &settled, h)) {
      continue;
    }
    const GpuImage *image = texture ? s->textures[b->texture].image : NULL;
    if (b->kind == GPU_GROUP_END && b->effect) {
      if (filter_program(r, s, b, sx, &settled, span) < 0) {
        return -1;
      }
      if (b->sigma > 0) {
        glBindTexture(GL_TEXTURE_2D, tex);
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
      }
      draw_tile(r, tex, NULL, range.first, range.count);
      if (b->sigma > 0) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      }
    } else if (samples == 2) {
      if (!r->rows.program && build_effect(r, &r->rows, resolve_rows) < 0) {
        return -1;
      }
      set_clips(r, b, &settled, &r->rows);
      glUniform2f(r->rows.size, span[0], span[1]);
      draw_tile(r, tex, NULL, range.first, range.count);
    } else if (image && image->fragment) {
      if (texture->tile_count) {
        return fail(r, "fragment lookup exceeds GPU texture limit");
      }
      if (effect_program(r, image->fragment->source) < 0) {
        return -1;
      }
      set_clips(r, b, &settled, &r->effect);
      glUniform2f(r->effect.size, span[0], span[1]);
      glUniform4fv(r->effect_params, 20, image->fragment->params[0]);
      draw_texture(r, s, range, texture);
    } else if (!settled.plain && !settled.count && b->translated_fill &&
               (!texture || !texture->tile_count)) {
      use(r, &r->fill);
      if (!fill_ready) {
        glUniform2f(r->fill.size, span[0], span[1]);
        glUniform2f(r->fill_pixel, 1 / sx, 1 / sy);
        fill_ready = 1;
      }
      glBindTexture(GL_TEXTURE_2D, texture ? texture->storage.whole : 0);
      glDrawArrays(GL_TRIANGLES, range.first, range.count);
    } else {
      set_clips(r, b, &settled, &r->general);
      if (texture) {
        draw_texture(r, s, range, texture);
      } else {
        draw_tile(r, tex, NULL, range.first, range.count);
      }
    }
    if (settled.cut) {
      clip_to_damage(r);
    }
  }
  r->scissoring = 0;
  glDisable(GL_SCISSOR_TEST);
  if (depth) {
    return fail(r, "GPU group unclosed");
  }
  return 1;
}

static int draw(GpuRenderer *r, const GpuScene *s, unsigned fbo, int force) {
  if (!r || !s) {
    return -1;
  }
  if (r->drawn_id && r->drawn_id == s->id && r->last_target == fbo && !force) {
    return 0;
  }
  r->error[0] = 0;
  r->drawn_id = 0;
  const GpuCapture *capture = &s->capture;
  int sized = capture->output_width > 0 && capture->output_height > 0;
  int w = r->output_w ? r->output_w : sized ? capture->output_width : s->width;
  int h = r->output_h ? r->output_h : sized ? capture->output_height : s->height;
  float span[2];
  gpu_scene_span(s, span);
  float sx = w / span[0], sy = h / span[1];
  if (!visible_quads(r, s, span, sx, sy)) {
    return fail(r, "GPU damage state allocation failed");
  }
  Damage delta = {0};
  float *changed = delta.bounds;
  int age = r->host.buffer_age ? r->host.buffer_age(r->host.user) : 0;
  /* A stretched box shows its contents elsewhere than they were drawn. */
  int partial = !force && !s->stretched && age > 0 && age - 1 <= r->history_count &&
                changes(r, s, fbo, w, h, &delta);
  /* Buffer age counts swaps. If the displayed scene is unchanged, leave
   * the back buffer and its repair history alone until the next real draw.
   * Advancing history here can lose damage still owed to an older buffer. */
  if (partial && !(changed[2] > changed[0] && changed[3] > changed[1])) {
    r->damaged = 0;
    remember(r, s, fbo, w, h);
    if (r->uploaded_id != s->id) {
      r->uploaded_id = 0;
    }
    r->drawn_id = s->id;
    r->last_target = fbo;
    return 0;
  }
  if (!partial) {
    changed[0] = changed[1] = 0;
    changed[2] = span[0];
    changed[3] = span[1];
    delta.count = -1;
  }
  Damage repair = delta;
  for (int k = 0; partial && k < age - 1; k++) {
    const Damage *old = &r->history[k];
    if (old->count < 0 || repair.count < 0) {
      include(repair.bounds, old->bounds);
      repair.count = -1;
    } else {
      for (int j = 0; j < old->count; j++) {
        mark_damage(&repair, old->pieces[j]);
      }
    }
  }
  memmove(r->history + 1, r->history, (HISTORY - 1) * sizeof *r->history);
  r->history[0] = delta;
  r->history_count = r->history_count < HISTORY ? r->history_count + 1 : HISTORY;
  r->damaged = partial;
  physical(changed, sx, sy, w, h, r->damage);
  int rects[4 * GPU_REPAIR_LIMIT];
  physical(repair.bounds, sx, sy, w, h, r->scissor);
  int passes = repair_rects(&repair, sx, sy, w, h, r->scissor, rects);
  /* A Three callback can have side effects. Invoke it only once. */
  if (passes > 1 && r->host.three) {
    for (size_t i = 0; i < s->batch_count; i++) {
      if (s->batches[i].kind == GPU_THREE) {
        passes = 1;
        break;
      }
    }
  }
  if (passes == 1) {
    memcpy(rects, r->scissor, sizeof r->scissor);
  }
  if (fbo == 0 && r->host.damage_region) {
    r->host.damage_region(r->host.user, r->scissor, rects, passes);
  }
  if (!r->uploaded_id || r->uploaded_id != s->id ||
      (fbo && (r->deferred_count || r->compact))) {
    uint64_t upload_started = frame_timing() ? timing_now() : 0;
    int defer = !fbo && !s->stretched;
    if (upload(r, s, w, h, defer) < 0) {
      r->uploaded_id = 0;
      r->previous_valid = r->history_count = 0;
      return -1;
    }
#if ZIRAN_ANDROID_FRAME_TIMING
    r->upload_times[GPU_VERTICES_READY] = timing_now();
#endif
    r->uploaded_id = s->id;
    if (upload_started) {
      fprintf(stderr, "ZX_UPLOAD\t%llu\t%zu\n",
              (unsigned long long)(timing_now() - upload_started), s->texture_count);
    }
  }
  for (int i = 0; i < passes; i++) {
    memcpy(r->scissor, rects + 4 * i, sizeof r->scissor);
    if (draw_region(r, s, fbo, w, h, span, sx, sy, partial) < 0) {
      return -1;
    }
  }
#if ZIRAN_ANDROID_FRAME_TIMING
  r->upload_times[GPU_REGIONS_DRAWN] = timing_now();
#endif
  if (CHECK_ERRORS && glGetError() != GL_NO_ERROR) {
    memset(r->stream_capacity, 0, sizeof r->stream_capacity);
    gpu_renderer_forget(r);
    return fail(r, "GPU scene submission failed");
  }
  remember(r, s, fbo, w, h);
  r->drawn_id = s->id;
  r->last_target = fbo;
  return 1;
}

int gpu_renderer_draw(GpuRenderer *r, const GpuScene *s, unsigned fbo, int force) {
  return draw(r, s, fbo, force);
}

/* Draws a scene nobody shows yet, offscreen: the shaders and uploads of the
 * page an app prepared then exist before anyone visits it, so its first real
 * picture starts without that work. */
int gpu_renderer_warm(GpuRenderer *r, const GpuScene *s) {
  if (!r || !s) {
    return -1;
  }
  if (r->drawn_id && r->drawn_id == s->id && !r->deferred_count && !r->compact) {
    return 0;
  }
  const GpuCapture *capture = &s->capture;
  int sized = capture->output_width > 0 && capture->output_height > 0;
  int w = r->output_w ? r->output_w : sized ? capture->output_width : s->width;
  int h = r->output_h ? r->output_h : sized ? capture->output_height : s->height;
  uint64_t started = frame_timing() ? timing_now() : 0;
  if (target(r, &r->warm, w, h, 0) < 0) {
    return -1;
  }
  int result = draw(r, s, r->warm.framebuffer, 1);
  target_free(&r->warm);
  if (started) {
    fprintf(stderr, "ZX_WARM\t%llu\t%d\n", (unsigned long long)(timing_now() - started),
            result);
  }
  return result;
}
