/* No platform window: exercise the real shared tree/layout and frame adapter. */
#include "../../src/zx/ui/internal.h"
#include "../../src/zx/styles.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
void zx_view_prepare(ZxRuntime *);

static ZxValue collect(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)self;
  assert(count == 1);
  zx_collect(r);
  return args[0];
}

static Node *node(const char *id) {
  int i = ui_node_find(zx_ui.bundle, id);
  assert(i >= 0);
  return &zx_ui.bundle->node[i];
}

int main(int argc, char **argv) {
  assert(argc == 2);
  FILE *file = fopen(argv[1], "rb");
  assert(file);
  fseek(file, 0, SEEK_END);
  long size = ftell(file);
  rewind(file);
  unsigned char *bytes = malloc((size_t)size);
  assert(fread(bytes, 1, (size_t)size, file) == (size_t)size);
  fclose(file);
  ZxRuntime r = {0};
  zx_load(&r, bytes, (size_t)size);
  zx_view_prepare(&r);
  zx_register_native(&r, "test.collect", collect);
  zx_start(&r);
  zx_ui.runtime = &r;
  zx_ui.bundle = calloc(1, sizeof *zx_ui.bundle);
  css_reset();
  zx_ui_tree_refresh();
  Bundle *b = zx_ui.bundle;
  bundle_layout_all(b);
  assert(b->scene.nimage == 1);
  int x = b->scene.image[0].x, y = b->scene.image[0].y;
  size_t events = zx_ui.events.heap->length;
  for (int i = 1; i <= 120; i++) {
    assert(zx_frames_call(&zx_ui.frames, b, &r, zx_ui.events, i) == ZX_FRAME_LAYOUT);
    char expected[64];
    snprintf(expected, sizeof expected, "Frame %d exact", i);
    assert(!strcmp(node("row")->text, expected));
    assert(node("image")->image.frame_x == i / 8.f);
    assert(node("image")->image.frame_y == i / 16.f);
    assert(b->scene.image[0].x == x + (int)roundf(i / 8.f));
    assert(b->scene.image[0].y == y + (int)roundf(i / 16.f));
    assert(zx_ui.events.heap->length == events);
    bundle_layout_all(b);
    assert(b->scene.nimage == 1);
  }
  assert(zx_frames_call(&zx_ui.frames, b, &r, zx_ui.events, 900) == ZX_FRAME_IDLE);
  assert(zx_frames_call(&zx_ui.frames, b, &r, zx_ui.events, 901) == ZX_FRAME_REBUILD);
  puts("Legacy image/text frames: embedded PNG layout, exact fractional offsets, "
       "nativeMemo "
       "textRow patches, mixed layout/paint, false/true and forced GC passed120frames");
  zx_ui_tree_clear();
  zx_css_storage_clear(1);
  free(b);
  zx_ui.bundle = NULL;
  zx_frames_dispose(&zx_ui.frames);
  css_reset();
  zx_dispose(&r);
  free(bytes);
}
