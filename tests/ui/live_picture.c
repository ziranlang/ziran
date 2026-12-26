/* A new picture in a box of a fixed size is painted without another layout. */
#include "../../src/ui/layout/images.h"
#include "../../src/zx/heap.h"
#include "../../src/zx/ui/internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void zx_view_prepare(ZxRuntime *);
static int first, taken, extent = 20;
static const char *changing = "";

int __wrap_platform_apply(const App *scene) {
  (void)scene;
  return 0;
}

void __wrap_platform_redraw(const App *scene) {
  (void)scene;
}

static int load(void *host, int id, const unsigned char **bytes, size_t *length,
                const char **mime, int *edge) {
  (void)host;
  (void)id;
  *bytes = (const unsigned char *)"x";
  *length = 1;
  *mime = "image/png";
  *edge = 0;
  return 1;
}

static int measure(const AppImage *image, int *width, int *height) {
  (void)image;
  *width = extent;
  *height = extent / 2;
  return 0;
}

/* The picture that changes has a new handle each time, the others keep theirs. */
static ZxValue picture(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)self;
  assert(count == 1);
  char *name = zx_to_utf8(r, args[0]);
  int id = first + (!strcmp(name, changing) ? 10 + taken++ : *name == 'n');
  free(name);
  ZxValue keys[] = {zx_utf8(r, "__ziranImage"), zx_utf8(r, "mime")};
  ZxValue values[] = {zx_number(id), zx_utf8(r, "image/png")};
  return zx_object(r, keys, values, 2);
}

static int step(const char *name, int size) {
  changing = name;
  extent = size;
  int result = zx_frames_call(&zx_ui.frames, zx_ui.bundle, zx_ui.runtime, zx_ui.events,
                              zx_frame_clock());
  if (result == ZX_FRAME_LAYOUT) {
    zx_ui_update_frame(zx_frame_clock(), 0);
  }
  changing = "";
  return result;
}

static const Node *node(const char *id) {
  return &zx_ui.bundle->node[ui_node_find(zx_ui.bundle, id)];
}

int main(int argc, char **argv) {
  assert(argc == 2);
  FILE *file = fopen(argv[1], "rb");
  assert(file);
  fseek(file, 0, SEEK_END);
  long length = ftell(file);
  rewind(file);
  unsigned char *bytes = malloc((size_t)length);
  assert(bytes && fread(bytes, 1, (size_t)length, file) == (size_t)length);
  fclose(file);
  ZxRuntime runtime = {0};
  zx_load(&runtime, bytes, (size_t)length);
  zx_view_prepare(&runtime);
  zx_register_native(&runtime, "test.picture", picture);
  first = zx_image_provider(&runtime, load, NULL, &runtime) + 1;
  layout_image_measure_host(measure);
  zx_start(&runtime);
  css_reset();
  zx_ui.runtime = &runtime;
  zx_ui.bundle = calloc(1, sizeof *zx_ui.bundle);
  assert(zx_ui.bundle);
  zx_ui_update();
  step("", 20);

  assert(node("placed")->w == 150 && node("placed")->h == 150);
  assert(step("placed", 44) == ZX_FRAME_PAINT);
  assert(node("placed")->w == 150 && node("placed")->h == 150);
  assert(step("pixels", 60) == ZX_FRAME_PAINT);
  assert(node("pixels")->w == 40 && node("pixels")->h == 30);
  assert(step("natural", 80) == ZX_FRAME_LAYOUT);
  assert(node("natural")->w == 80 && node("natural")->h == 40);
  assert(step("", 80) == ZX_FRAME_IDLE || step("", 80) == ZX_FRAME_IDLE);

  /* A service can supply new dimensions without a new handle. Keep the
   * compiled child style, but never replay a stale layout or paint list. */
  zx_ui_tree_refresh(); /* Settle the initial viewport CSS revision. */
  const char *style = zx_ui_css_node(node("thumbnail")->arg)->inline_style;
  assert(style && *style);
  extent = 64;
  zx_ui_tree_refresh();
  assert(zx_ui_css_node(node("thumbnail")->arg)->inline_style == style);
  assert(!node("row")->retained_end);
  zx_ui_update_frame(zx_frame_clock(), 0);
  assert(node("thumbnail")->w == 64 && node("thumbnail")->h == 32);
  assert(node("thumbnail")->image.resource == -first);

  puts("live pictures: a fixed box is only painted, a natural one laid out");
  return 0;
}
