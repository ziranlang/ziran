#include "platform/x11/gpu_text.c"
#include "platform/x11/gpu_capture.h"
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

/* Emoji keep the colors of their font, alone and combined, and the letters around them
 * the color of the text. */
static void check_emoji(App *app, float enlarged) {
  char error[256], line[] = "A \360\237\230\200 "               /* a face */
                            "\360\237\207\265\360\237\207\276 " /* a flag */
                            "\360\237\221\215\360\237\217\275 " /* a skin tone */
                            "\360\237\221\251\342\200\215\360\237\232\200 B";
  char plain[] = "A \342\234\223 B";
  app->ntext = app->npaint = 2;
  app->paint[0] = (AppPaint){.kind = PaintText};
  app->paint[1] = (AppPaint){.kind = PaintText, .index = 1};
  app->w = 400;
  app->text[0] =
      (AppText){.text = line, .x = 5, .y = 10, .size = 18, .color = 0xd02020};
  app->text[1] = (AppText){.text = plain, .x = 5, .y = 60, .size = 18};
  assert(x11_text_colored(font, line, strlen(line), 0));
  assert(!x11_text_colored(font, plain, strlen(plain), 0));
  scale = enlarged;
  const GpuCapture capture = {.text = text,
                              .scale = scale,
                              .output_width = (int)(app->w * scale),
                              .output_height = (int)(app->h * scale)};
  GpuScene *scene = gpu_scene_capture(app, &capture, error, sizeof error);
  if (!scene) {
    fprintf(stderr, "%s\n", error);
  }
  assert(scene);
  int pictures = 0;
  for (size_t i = 0; i < scene->texture_count; i++) {
    const GpuTexture *texture = &scene->textures[i];
    if (texture->mask) {
      continue;
    }
    pictures++;
    const unsigned char *pixels = texture->image->pixels;
    int vivid = 0, first = texture->width, last = 0;
    for (int at = 0; at < texture->width * texture->height; at++) {
      const unsigned char *p = pixels + at * 4;
      assert(p[0] <= p[3] && p[1] <= p[3] && p[2] <= p[3]);
      vivid += p[3] == 255 && abs(p[0] - p[2]) > 60;
      if (p[3]) {
        int x = at % texture->width;
        first = x < first ? x : first;
        last = x > last ? x : last;
      }
    }
    int width = (int)(x11_text_width(font, line, strlen(line), 0) * scale);
    int letter = (int)(x11_text_width(font, "A", 1, 0) * scale);
    assert(vivid > 200 * scale * scale);
    assert(first >= letter && last <= width - letter / 2);
  }
  assert(pictures == 1);
  gpu_scene_destroy(scene);
}

static int color_emoji_installed(void) {
  FcPattern *pattern = FcNameParse((const FcChar8 *)":color=true:charset=1f600");
  FcObjectSet *objects = FcObjectSetBuild(FC_FAMILY, NULL);
  FcFontSet *found = FcFontList(NULL, pattern, objects);
  int installed = found && found->nfont > 0;
  FcFontSetDestroy(found);
  FcObjectSetDestroy(objects);
  FcPatternDestroy(pattern);
  return installed;
}

/* One label changes on every capture. Hold the original scene through cache
 * eviction and check that the unchanged label keeps its original mask. */
static void check_edits(App *app) {
  x11_gpu_text_close();
  scale = 1;
  char value[16], error[256];
  app->text[0].text = value;
  const GpuCapture capture = {.text = text};
  GpuScene *first = NULL;
  uint64_t stable = 0;
  for (int i = 0; i < 600; i++) {
    snprintf(value, sizeof value, "%d", 4001 + i);
    GpuScene *scene = x11_gpu_capture_scene(app, &capture, error, sizeof error);
    assert(scene && scene->texture_count == 1);
    if (!i) {
      first = scene;
    } else {
      gpu_scene_destroy(scene);
    }
    TextMask *label = text_raster(font, app->text[1].text, 0, 0, 1);
    assert(label && (!i || label->mask->id == stable));
    stable = label->mask->id;
  }
  size_t live = 0;
  for (int set = 0; set < TEXT_SETS; set++) {
    for (int way = 0; way < TEXT_WAYS; way++) {
      live += cache.entries[set][way].text != NULL;
    }
  }
  printf("600 edits: %zu cached runs, %zu pixel bytes\n", live, cache.bytes);
  fflush(stdout);
  assert(live > 1 && live <= 65);
  x11_gpu_text_close();
  assert(!cache.bytes && first->textures[0].image->pixels);
  gpu_scene_destroy(first);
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
  check_edits(app);
  free(app);
  assert(scene->textures[0].image && scene->textures[0].image->pixels);
  gpu_scene_destroy(scene);
  assert(x11_text_emoji_family("Noto Color Emoji"));
  assert(x11_text_emoji_family("Apple Color Emoji"));
  assert(!x11_text_emoji_family("Noto Sans") && !x11_text_emoji_family("sans-serif"));
  if (color_emoji_installed()) {
    App *colored = calloc(1, sizeof *colored);
    assert(colored);
    colored->h = 160;
    check_emoji(colored, 1);
    check_emoji(colored, 1.5f);
    free(colored);
  } else {
    puts("no colored emoji font is installed: emoji not checked");
  }
  x11_gpu_text_close();
  x11_text_font_close(font);
  pango_cairo_font_map_set_default(NULL);
  cairo_debug_reset_static_data();
  FcFini();
  puts("Pango shaped-run atlas ownership, clipping and emoji passed");
}
