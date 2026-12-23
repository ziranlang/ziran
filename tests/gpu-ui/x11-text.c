#include "platform/x11/gpu_text.h"
#include "platform/gpu/internal.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static X11TextFont *font;
static float scale = 1;

static int text(void *user, GpuBuilder *builder, const AppText *run) {
  (void)user;
  return x11_gpu_text(builder, font, run, scale);
}

/* At 200 % the wide line is more than one image can hold. Its two halves together are
 * as wide as the line, and the masks have twice the pixels for the same place. */
static void check_enlarged(App *app, int height) {
  char error[256];
  AppText *line = &app->text[0];
  int width = x11_text_width(font, line->text, strlen(line->text), 0);
  app->w = line->clip_w = line->x + width + 9;
  scale = 2;
  const GpuCapture capture = {.text = text,
                              .scale = scale,
                              .output_width = 2 * app->w,
                              .output_height = 2 * app->h};
  GpuScene *scene = gpu_scene_capture(app, &capture, error, sizeof error);
  assert(scene);
  int masks = 0, tallest = 0;
  for (size_t i = 0; i < scene->texture_count; i++) {
    const GpuTexture *texture = &scene->textures[i];
    assert(texture->image && texture->image->mask && texture->width <= 16384);
    masks++;
    tallest = texture->height > tallest ? texture->height : tallest;
  }
  float right = 0;
  for (size_t i = 0; i < scene->vertex_count; i++) {
    right = fmaxf(right, scene->vertices[i].position[0]);
  }
  assert(masks == 3 && fabsf(right - (float)(line->x + width)) < 3);
  assert(tallest > 2 * height - 6 && tallest < 2 * height + 6);
  gpu_scene_destroy(scene);
}

int main(void) {
  font = x11_text_font_open("sans-serif", 18, 400, 0);
  App *app = calloc(1, sizeof *app);
  assert(app && font);
  app->w = 2400;
  app->h = 160;
  char value[512];
  memset(value, 'W', sizeof value - 1);
  value[sizeof value - 1] = 0;
  app->ntext = app->npaint = 2;
  app->text[0] = (AppText){.text = value,
                           .x = 5,
                           .y = 10,
                           .size = 18,
                           .color = 0x234567,
                           .clip_x = 0,
                           .clip_y = 0,
                           .clip_w = 2200,
                           .clip_h = 100};
  char descenders[] = "gjpqy";
  app->text[1] =
      (AppText){.text = descenders, .x = 5, .y = 60, .size = 18, .color = 0x234567};
  app->paint[0] = (AppPaint){.kind = PaintText};
  app->paint[1] = (AppPaint){.kind = PaintText, .index = 1};
  assert(x11_text_width(font, "W", 1, 0) > 0);
  const GpuCapture *capture = &(GpuCapture){.text = text};
  char error[256];
  GpuScene *scene = gpu_scene_capture(app, capture, error, sizeof error);
  if (!scene) {
    fprintf(stderr, "%s\n", error);
  }
  assert(scene);
  assert(scene->texture_count >= 1);
  assert(scene->vertex_count >= 12);
  int coverage = 0;
  for (size_t i = 0; i < scene->texture_count; ++i) {
    GpuTexture *texture = &scene->textures[i];
    const unsigned char *pixels =
        texture->image ? texture->image->pixels : texture->pixels;
    assert(texture->image ? texture->image->mask : texture->mask);
    assert(pixels);
    for (size_t j = 0; j < (size_t)texture->width * texture->height; ++j) {
      coverage |= pixels[j];
    }
  }
  assert(coverage);
  for (size_t i = 0; i < scene->vertex_count; ++i) {
    assert(scene->vertices[i].position[0] >= 0);
    assert(scene->vertices[i].position[0] <= 2200);
  }
  float top = 1e9f, bottom = -1e9f;
  for (size_t i = 0; i < scene->vertex_count; ++i) {
    if (scene->vertices[i].position[1] >= 55) {
      top = fminf(top, scene->vertices[i].position[1]);
      bottom = fmaxf(bottom, scene->vertices[i].position[1]);
    }
  }
  assert(bottom - top >= 16);
  GpuScene *again = gpu_scene_capture(app, capture, error, sizeof error);
  assert(again && again->texture_count == scene->texture_count &&
         again->vertex_count == scene->vertex_count);
  for (size_t i = 0; i < scene->texture_count; ++i) {
    GpuTexture *a = &scene->textures[i], *b = &again->textures[i];
    assert(a->image && a->image == b->image && !b->pixels);
  }
  int height = 0;
  for (size_t i = 0; i < scene->texture_count; i++) {
    height = scene->textures[i].height > height ? scene->textures[i].height : height;
  }
  check_enlarged(app, height);
  gpu_scene_destroy(again);
  memset(value, 0, sizeof value);
  free(app);
  assert(scene->textures[0].image && scene->textures[0].image->pixels);
  gpu_scene_destroy(scene);
  x11_gpu_text_close();
  x11_text_font_close(font);
  puts("Pango shaped-run atlas ownership and clipping passed");
}
