#ifndef ZIRAN_GPU_SCENE_H
#define ZIRAN_GPU_SCENE_H
#include "../../app.h"
#include "../../ui/radial_gauge.h"
#include <stdint.h>
typedef struct GpuScene GpuScene;
typedef struct GpuBuilder GpuBuilder;
typedef struct GpuImage GpuImage;

/* What the pixels mean. GPU_MASK is one coverage byte. The two text kinds hold four
 * bytes: coverage for a pixel's red, green and blue stripe, and an unused one. Gray
 * text repeats one coverage in all three. */
enum { GPU_COLOR, GPU_MASK, GPU_TEXT_GRAY, GPU_TEXT_SUBPIXEL };

typedef struct {
  const unsigned char *pixels;
  int width, height;
  size_t stride;
  int mask;
} GpuPixels;

typedef struct {
  void *user;
  int (*text)(void *, GpuBuilder *, const AppText *);
  int (*image)(void *, GpuBuilder *, const AppImage *);
  int (*box)(void *, GpuBuilder *, const AppRect *);
  int (*button)(void *, GpuBuilder *, const AppButton *);
  int (*editor)(void *, GpuBuilder *, const AppEditor *);
  void *(*retain_three)(void *, const AppImage *);
  void (*release_three)(void *, void *);
  float scale;
  /* The target's size in device pixels, for hosts whose window need not be a whole
   * number of layout units; zero takes the scene's size or the renderer's viewport. */
  int output_width, output_height;
  /* Factors of the text kinds' gamma correction; zeros leave coverage as it is. */
  float text_gamma[4];
  int picture; /* Capture only the detached layer. */
} GpuCapture;

GpuScene *gpu_scene_capture(const App *, const GpuCapture *, char *, size_t);
void gpu_scene_destroy(GpuScene *);
int gpu_scene_width(const GpuScene *);
int gpu_scene_height(const GpuScene *);

/* What the window knows of a finger before the program does. */
typedef struct {
  int gesture, released;
  float x, y; /* in pixels of the display */
  double time;
  float speed_x, speed_y; /* of the contents when it let go, in pixels a second */
  int slowest;            /* a glide is faster than this */
  double stopped;         /* when the next finger came, or 0 */
} GpuFinger;

/* Values stopped while the scene of that change is still to come. Views they drive
 * go no further than the time of the stop. */
typedef struct {
  uint64_t owners;
  double time[APP_GLIDE_OWNER + 1];
  GpuFinger finger[2]; /* the last one and the one before */
} GpuHold;

void gpu_hold_add(GpuHold *, int owner, double time);
/* The moment SCENE shows, and when its last moving view comes to rest, or 0. */
double gpu_scene_time(const GpuScene *);
/* The pixels that the renderer draws for the scene. */
void gpu_scene_output(const GpuScene *, int *width, int *height);
double gpu_scene_moves_until(const GpuScene *, const GpuHold *);
/* A live gesture has newer input or a delayed drag awaiting display. */
int gpu_scene_has_input(const GpuScene *, const GpuHold *, double shown);
/* Earliest time after which a frame may change, or infinity at rest. */
double gpu_scene_next_change(const GpuScene *, const GpuHold *, double shown);
/* Put the moving views where they belong at TIME. Returns whether that changed the
 * picture. Only for the thread that owns SCENE. */
int gpu_scene_move(GpuScene *, double time, const GpuHold *);
size_t gpu_scene_vertex_count(const GpuScene *);
size_t gpu_scene_batch_count(const GpuScene *);
/* A single-colour rounded box whose smoothed edge is drawn in full. */
int gpu_builder_round_fill(GpuBuilder *, float, float, float, float, float,
                           unsigned long);
/* The gauge's circle, ring and marks as shapes; its counter is text. */
int gpu_builder_gauge(GpuBuilder *, const RadialGauge *, float, float, float, float);
int gpu_builder_rect(GpuBuilder *, float, float, float, float, float, float,
                     unsigned long, unsigned long);
int gpu_builder_texture(GpuBuilder *, const GpuPixels *, float, float, float, float,
                        float, uint32_t);
int gpu_builder_texture_uv(GpuBuilder *, const GpuPixels *, float, float, float, float,
                           float, uint32_t, float, float, float, float);
int gpu_builder_glyph(GpuBuilder *, const GpuPixels *, float, float, unsigned long);
int gpu_builder_push(GpuBuilder *, const float *transform, const AppClip *clip);
void gpu_builder_pop(GpuBuilder *);
GpuImage *gpu_image_create(const GpuPixels *);
/* Without a copy: PIXELS came from malloc, has no gaps and now belongs to the image. */
GpuImage *gpu_image_take(unsigned char *pixels, int width, int height, int mask);
void gpu_image_retain(GpuImage *);
void gpu_image_release(GpuImage *);
/* The host can make this image again and never reads its pixels itself. They are freed
 * once the GPU has them, and the texture stays as long as anyone holds the image. */
void gpu_image_renewable(GpuImage *);
/* Whether the image can still be drawn. One whose texture went with its context can't
 * and has to be made again. */
int gpu_image_usable(const GpuImage *);
int gpu_scene_usable(const GpuScene *);
/* How many pixels of a picture of W by H can become one, across and down, while SOURCE,
 * whose box is in display pixels, shows all the display can. */
int gpu_picture_reduction(const AppImage *source, int w, int h);
int gpu_image_width(const GpuImage *);
int gpu_image_height(const GpuImage *);
/* Images appear from the moment FROM to TO, by the clock of the scenes, while the scene
 * of NOW is shown. Zeros end that. */
void gpu_builder_fade(GpuBuilder *, double now, double from, double to);
int gpu_builder_image(GpuBuilder *, GpuImage *, float x, float y, float w, float h,
                      float radius, uint32_t tint, float u0, float v0, float u1,
                      float v1);
int gpu_builder_glyph_image(GpuBuilder *, GpuImage *mask, float x, float y, float w,
                            float h, unsigned long color, float u0, float v0, float u1,
                            float v1);
/* How far a box lies outside what can be seen, in windows; 0 for one in sight. Views
 * that the renderer moves by itself may come into sight without a new scene. */
float gpu_builder_distance(const GpuBuilder *, float x, float y, float w, float h);
int gpu_builder_moving(const GpuBuilder *);
/* The gliding contents whose paints are captured, or NULL. */
const AppSlide *gpu_builder_slide(const GpuBuilder *);
/* How much the views around the next command enlarge it. */
float gpu_builder_scale(const GpuBuilder *);
/* Moves a point onto whole device pixels. Returns 0 and leaves it alone where the
 * transform does more than shift, since no pixel grid applies there. */
int gpu_builder_align(const GpuBuilder *, float *x, float *y);
/* Moves a box's edges onto whole device pixels, like the scene's own boxes, and gives
 * its size there. A box that can't be moved keeps its place and gets whole pixels. */
void gpu_builder_snap(const GpuBuilder *, float box[4], int *width, int *height);
/* A thin rectangle, such as an underline, caret or hairline border: it starts
 * on a whole device pixel and is a whole number of them thick, at least one. */
int gpu_builder_line(GpuBuilder *, float x, float y, float w, float h,
                     unsigned long color);
/* The part of a mask at X, Y inside the text's clip, in the mask's own pixels. Both
 * edges round like those of a filled rectangle, so text ends where its box does. */
int gpu_text_visible(const GpuImage *mask, const AppText *, float scale, float x,
                     float y, float part[4]);
/* The part of a line that brings its own colors, such as emoji, at the place of the
 * line's mask. Of the text's color it takes only the opacity. */
int gpu_builder_text_colors(GpuBuilder *, GpuImage *, unsigned long color, float x,
                            float y, float w, float h, float u0, float v0, float u1,
                            float v1);
/* The kind text needs here. Coverage per stripe blends correctly only onto an opaque
 * target and on whole pixels: layers with opacity, rotated or resized text and views
 * the renderer moves by itself get gray. */
int gpu_builder_text_kind(const GpuBuilder *);
/* Draws a mask of either text kind; contrast strengthens thin strokes. */
int gpu_builder_text_image(GpuBuilder *, GpuImage *mask, float x, float y, float w,
                           float h, unsigned long color, float contrast, float u0,
                           float v0, float u1, float v1);
#endif
