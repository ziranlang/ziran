/* Icons and desktop buttons stay on the GPU while they look the same, and only then. */
#include "platform/x11/gpu_capture.c"
#include "platform/gpu/internal.h"
#include <assert.h>
#include <stdio.h>

static int drawn;

static int paint(cairo_t *cr, const AppImage *image) {
  uint32_t color = image->svg->paths[0].fill;
  drawn++;
  cairo_set_source_rgb(cr, (color >> 16 & 255) / 255., (color >> 8 & 255) / 255.,
                       (color & 255) / 255.);
  cairo_rectangle(cr, 0, 0, image->svg->paths[0].points[1].x, image->h);
  cairo_fill(cr);
  return 1;
}

static int face(void *state, cairo_t *cr, int w, int h, AppAppearance appearance,
                unsigned long *foreground) {
  (void)w, (void)h, (void)appearance;
  drawn++;
  cairo_set_source_rgb(cr, *(double *)state, 0, 0);
  cairo_paint(cr);
  if (foreground) {
    *foreground = 0;
  }
  return 1;
}

/* Draws one icon beside one box and returns the pixel at COLUMN of the icon. */
static uint32_t show(App *app, SvgImage *svg, int size, int column, uint64_t *id,
                     int *face_red) {
  app->w = app->h = 600;
  app->nimage = app->nrect = 1;
  app->image[0] = (AppImage){.svg = svg, .x = 4, .y = 4, .w = size, .h = size};
  app->rect[0] =
      (AppRect){.x = 300, .y = 4, .w = 90, .h = 30, .appearance = {.kind = 1}};
  app->npaint = 2;
  app->paint[0] = (AppPaint){.kind = PaintImage};
  app->paint[1] = (AppPaint){.kind = PaintRect};
  GpuCapture capture = {.image = capture_image, .box = capture_box, .scale = 1};
  char error[128] = "";
  GpuScene *scene = gpu_scene_capture(app, &capture, error, sizeof error);
  if (!scene) {
    fprintf(stderr, "%s\n", error);
  }
  assert(scene && scene->texture_count == 2);
  const GpuTexture *icon = &scene->textures[0], *box = &scene->textures[1];
  const unsigned char *pixels = icon->image ? icon->image->pixels : icon->pixels;
  /* A big drawing sits on a page of its own size or behind the page's border. */
  uint32_t rgb =
      pixels[column * 4] << 16 | pixels[column * 4 + 1] << 8 | pixels[column * 4 + 2];
  *id = icon->image ? icon->image->id : 0;
  *face_red = box->image->pixels[0];
  gpu_scene_destroy(scene);
  return rgb;
}

int main(void) {
  App *app = calloc(1, sizeof *app);
  assert(app);
  double red = 1;
  host.svg = paint;
  host.appearance = face;
  host.appearance_state = &red;
  SvgPoint points[2] = {{0, 0, 0}, {8, 0, 0}};
  SvgPath path = {.points = points, .count = 2, .fill = 0xff112233};
  SvgImage svg = {&path, 1};
  uint64_t first, id;
  int box;
  assert(show(app, &svg, 24, 0, &first, &box) == 0x112233 && box == 255 && drawn == 2);
  /* The same content at another address: nothing is drawn again. */
  SvgPoint moved[2] = {{0, 0, 0}, {8, 0, 0}};
  SvgPath copy = path;
  copy.points = moved;
  SvgImage again = {&copy, 1};
  assert(show(app, &again, 24, 0, &id, &box) == 0x112233 && id == first && drawn == 2);
  /* Another color, shape or size in the same memory shows at once. */
  path.fill = 0xff445566;
  assert(show(app, &svg, 24, 0, &id, &box) == 0x445566 && id != first && drawn == 3);
  assert(show(app, &svg, 24, 12, &id, &box) == 0 && drawn == 3);
  points[1].x = 16;
  assert(show(app, &svg, 24, 12, &id, &box) == 0x445566 && drawn == 4);
  assert(show(app, &svg, 32, 0, &id, &box) == 0x445566 && drawn == 5);
  /* The first icon is still kept. */
  assert(show(app, &again, 24, 0, &id, &box) == 0x112233 && id == first && drawn == 5);
  /* A new theme draws the controls again. */
  red = 0;
  x11_gpu_controls_forget();
  show(app, &again, 24, 0, &id, &box);
  assert(box == 0 && drawn == 6);
  /* More icons than are kept: the oldest go, all show correctly. */
  for (int round = 0; round < 2; round++) {
    for (uint32_t i = 0; i < ICONS + 8; i++) {
      path.fill = 0xff000000 | (i + 1);
      assert(show(app, &svg, 24, 0, &id, &box) == i + 1);
    }
  }
  /* A drawing larger than an icon is drawn each time. */
  int before = drawn;
  show(app, &svg, ICON_EDGE + 1, 0, &id, &box);
  show(app, &svg, ICON_EDGE + 1, 0, &id, &box);
  assert(drawn == before + 2);
  for (size_t i = 0; i < ICONS; i++) {
    icon_drop(&icons.icon[i]);
  }
  x11_gpu_controls_forget();
  free(app);
  puts("x11 icons: PASS");
  return 0;
}
