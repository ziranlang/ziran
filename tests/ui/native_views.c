#include "../../src/zx/ui/native_views.h"
#include "../../src/platform/x11/svg.h"
#include "../../src/ui/tree.h"
#include <assert.h>

static void check(int scroll) {
  Bundle *bundle = zx_ui.bundle;
  int at = native_view_next(bundle, -1);
  assert(at >= 0 && native_view_next(bundle, at) == -1);
  assert(!strcmp(native_view_name(bundle, at), "CameraService/1/42"));
  int port = ui_node_find(bundle, "viewport");
  assert(port >= 0);
  Node *view = &bundle->node[at], *parent = &bundle->node[port];
  assert(view->w == parent->w && view->h == 220);
  assert(view->y == parent->y + 40 - scroll);
  AppClip clip = native_view_clip(bundle, at);
  assert(clip.y == (scroll ? parent->y : view->y));
  assert(clip.h == (scroll ? 140 : 100));
  char geometry[512];
  native_view_place(bundle, at, geometry, sizeof geometry);
  assert(*geometry);
  char *cover = native_view_cover(bundle, at);
  assert(!*cover);
  free(cover);
}

int main(int argc, char **argv) {
  assert(argc == 2);
  FILE *file = fopen(argv[1], "rb");
  assert(file && !fseek(file, 0, SEEK_END));
  long size = ftell(file);
  assert(size > 0);
  rewind(file);
  unsigned char *bytes = malloc(size);
  assert(bytes && fread(bytes, 1, size, file) == (size_t)size);
  fclose(file);
  ZxRuntime runtime = {0};
  zx_load(&runtime, bytes, size);
  x11_svg_prepare();
  zx_ui_prepare(&runtime);
  zx_start(&runtime);
  zx_ui_open(&runtime);
  zx_ui_resize(390, 844);
  zx_ui_frame(1000);
  check(0);
  assert(zx_ui_scroll_element_by(&runtime, "viewport", 90));
  zx_ui_update();
  zx_ui_frame(1016);
  check(90);
  int index = ui_node_find(zx_ui.bundle, "remove");
  assert(index >= 0);
  Node *button = &zx_ui.bundle->node[index];
  int x = button->x + button->w / 2, y = button->y + button->h / 2;
  zx_ui_pointer_down(x, y, "mouse");
  zx_ui_pointer_tap(x, y);
  zx_ui_update();
  assert(native_view_next(zx_ui.bundle, -1) == -1);
  zx_ui_close();
  zx_dispose(&runtime);
  free(bytes);
  puts("Native view placement passed");
}
