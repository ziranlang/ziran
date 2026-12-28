#include "../../src/zx/ui/internal.h"
#include "../../src/ui/scene3d_internal.h"
#include "../../src/runtime/threading.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>

static unsigned collections;
void zx_view_prepare(ZxRuntime *);
static int count_allocations;
static size_t allocation_requests, allocation_bytes;

void *__real_malloc(size_t);
void *__real_calloc(size_t, size_t);
void *__real_realloc(void *, size_t);

void *__wrap_malloc(size_t size) {
  if (count_allocations) {
    allocation_requests++;
    allocation_bytes += size;
  }
  return __real_malloc(size);
}

void *__wrap_calloc(size_t count, size_t size) {
  if (count_allocations) {
    allocation_requests++;
    allocation_bytes += count * size;
  }
  return __real_calloc(count, size);
}

void *__wrap_realloc(void *pointer, size_t size) {
  if (count_allocations) {
    allocation_requests++;
    allocation_bytes += size;
  }
  return __real_realloc(pointer, size);
}

/* The window draws on its own thread. Keep that thread's queue so a pixel read
   can wait for the frames submitted before it. */
static ZxExecutor *render_thread;
ZxExecutor *__real_zx_executor_create(const ZxExecutorConfig *);

ZxExecutor *__wrap_zx_executor_create(const ZxExecutorConfig *config) {
  ZxExecutor *executor = __real_zx_executor_create(config);
  if (config->name && !strcmp(config->name, "zx-render")) {
    render_thread = executor;
  }
  return executor;
}

static void frames_presented(void *payload) {
  *(int *)payload = 1;
}

static ZxValue collect(ZxRuntime *runtime, ZxValue self, const ZxValue *args,
                       size_t count) {
  (void)self;
  assert(count == 1);
  zx_collect(runtime);
  collections++;
  return args[0];
}

static int index_of(const char *id) {
  int index = ui_node_find(zx_ui.bundle, id);
  assert(index >= 0);
  return index;
}

static Scene3d *scene(void) {
  return &zx_ui.bundle->node[index_of("scene")].scene3d->scene;
}

static const char *window_title = "Retained Three regression";

static uint64_t pixels(void) {
  int presented = 0;
  assert(render_thread);
  assert(!zx_executor_call(render_thread, frames_presented, &presented) && presented);
  Display *display = XOpenDisplay(NULL);
  assert(display);
  Window root, parent, *children = NULL, target = 0;
  unsigned count;
  assert(XQueryTree(display, DefaultRootWindow(display), &root, &parent, &children,
                    &count));
  for (unsigned i = 0; i < count; i++) {
    char *title = NULL;
    if (XFetchName(display, children[i], &title) && title) {
      if (!strcmp(title, window_title)) {
        target = children[i];
      }
      XFree(title);
    }
  }
  XFree(children);
  assert(target);
  XWindowAttributes attrs;
  assert(XGetWindowAttributes(display, target, &attrs));
  XImage *image =
      XGetImage(display, target, 0, 0, attrs.width, attrs.height, AllPlanes, ZPixmap);
  assert(image);
  uint64_t hash = 1469598103934665603ULL;
  for (int y = 0; y < attrs.height; y++) {
    for (int x = 0; x < attrs.width; x++) {
      hash = (hash ^ XGetPixel(image, x, y)) * 1099511628211ULL;
    }
  }
  XDestroyImage(image);
  XCloseDisplay(display);
  return hash;
}

int main(int argc, char **argv) {
  assert(argc == 2 || argc == 3);
  FILE *file = fopen(argv[1], "rb");
  assert(file);
  fseek(file, 0, SEEK_END);
  long size = ftell(file);
  rewind(file);
  unsigned char *bytes = malloc((size_t)size);
  assert(bytes && fread(bytes, 1, (size_t)size, file) == (size_t)size);
  fclose(file);
  ZxRuntime runtime = {0};
  zx_load(&runtime, bytes, (size_t)size);
  zx_view_prepare(&runtime);
  zx_register_native(&runtime, "test.collect", collect);
  zx_start(&runtime);
  zx_ui_open(&runtime);
  Bundle *bundle = zx_ui.bundle;
  if (argc == 3) {
    window_title = "Three";
    uint64_t initial = pixels();
    unsigned long initial_updates = zx_ui_update_count();
    for (int i = 1; i <= 12; i++) {
      assert(zx_ui_frame(i * 50) == ZX_UI_CHANGED);
    }
    assert(zx_ui_update_count() == initial_updates + 12);
    assert(pixels() != initial);
    int root = -1;
    for (int i = 0; i < bundle->nnode; i++) {
      if (scene3d_is_root(bundle->node[i].scene3d)) {
        root = i;
        break;
      }
    }
    assert(root >= 0 && bundle->node[root].scene3d->scene.draw_count == 4);
    int mesh = bundle->node[root].scene3d->scene.draws[0].node;
    int hit_x = -1, hit_y = -1;
    Node *canvas = &bundle->node[root];
    for (int y = canvas->y; hit_x < 0 && y < canvas->y + canvas->h; y += 5) {
      for (int x = canvas->x; x < canvas->x + canvas->w; x += 5) {
        if (scene3d_hit(bundle, mesh, x, y)) {
          hit_x = x;
          hit_y = y;
          break;
        }
      }
    }
    assert(hit_x >= 0);
    zx_ui_click(hit_x, hit_y);
    int found = 0;
    for (int i = 0; i < bundle->nnode; i++) {
      if (bundle->node[i].text && strstr(bundle->node[i].text, "clicks: 1")) {
        found = 1;
      }
    }
    assert(found);
    puts("Existing Three example: animation pixels, four textured/lit draws, "
         "picking and click counter passed with legacy frame behavior");
    zx_ui_close();
    zx_dispose(&runtime);
    free(bytes);
    return 0;
  }
  unsigned long updates = zx_ui_update_count();
  int images = bundle->scene.nimage, paints = bundle->scene.npaint;
  const Scene3dGeometry *geometry = scene()->draws[0].geometry;
  const float *positions = geometry->positions;
  uint64_t before_pixels = pixels(), before_frame = scene3d_frame_hash(scene());
  size_t before_allocations = runtime.allocation_bytes;
  unsigned before_gc = collections;
  for (int i = 1; i <= 120; i++) {
    count_allocations = 1;
    assert(zx_ui_frame(i) == ZX_UI_PIXELS);
    count_allocations = 0;
    assert(zx_ui_update_count() == updates);
    assert(scene()->draws[0].geometry == geometry);
    assert(scene()->draws[0].geometry->positions == positions);
    assert(bundle->scene.nimage == images && bundle->scene.npaint == paints);
    assert(bundle->scene.nbutton == 1);
  }
  assert(collections >= before_gc + 240);
  printf("Retained Three allocator diagnostic: %.2f requests/frame, %.2f "
         "requested bytes/frame (wrapped native call sites, forced GC + paint; "
         "excludes dynamic libraries)\n",
         allocation_requests / 120.0, allocation_bytes / 120.0);
  assert(scene3d_frame_hash(scene()) != before_frame);
  assert(pixels() != before_pixels);
  assert(zx_ui_frame(200) == ZX_UI_PIXELS);
  uint64_t blue_pixels = pixels();
  assert(blue_pixels != before_pixels);
  int cube = index_of("cube");
  Node *canvas = &bundle->node[index_of("scene")];
  assert(scene3d_hit(bundle, cube, canvas->x + 100, canvas->y + 100));
  /* While hidden only the camera getter collects. The child material and
   * transform must resume together at the new time without a rebuild. */
  before_gc = collections;
  assert(zx_ui_frame(300) == ZX_UI_PIXELS);
  assert(!scene3d_hit(bundle, cube, canvas->x + 100, canvas->y + 100));
  assert(zx_ui_frame(400) == ZX_UI_UNCHANGED);
  assert(collections == before_gc + 2);
  assert(zx_ui_frame(500) == ZX_UI_PIXELS);
  assert(collections == before_gc + 4);
  assert(!scene3d_hit(bundle, cube, canvas->x + 100, canvas->y + 100));
  assert(scene3d_hit(bundle, cube, canvas->x + 175, canvas->y + 100));
  assert(zx_ui_frame(600) == ZX_UI_PIXELS);
  assert(zx_ui_frame(600) == ZX_UI_UNCHANGED);
  assert(zx_ui_update_count() == updates);
  assert(zx_ui_frame(1000) == ZX_UI_CHANGED);
  assert(zx_ui_update_count() > updates);
  assert(strstr(bundle->node[index_of("label")].text, "1"));
  updates = zx_ui_update_count();
  assert(zx_ui_frame(1100) == ZX_UI_CHANGED);
  assert(zx_ui_update_count() > updates);
  assert(bundle->node[index_of("scene")].w == 220);
  updates = zx_ui_update_count();
  assert(zx_ui_frame(1200) == ZX_UI_CHANGED);
  assert(zx_ui_update_count() > updates && scene()->light_count == 1);
  updates = zx_ui_update_count();
  assert(zx_ui_frame(1300) == ZX_UI_CHANGED);
  assert(zx_ui_update_count() > updates);
  const SemAttr *label =
      ui_node_attribute(&bundle->node[index_of("cube")], SEM_ARIA_LABEL);
  assert(label && !strcmp(label->str, "Moved cube"));
  assert(zx_ui_frame(1400) == ZX_UI_UNCHANGED);
  updates = zx_ui_update_count();
  canvas = &bundle->node[index_of("scene")];
  zx_ui_click(canvas->x + canvas->w / 2, canvas->y + canvas->h / 2);
  assert(zx_ui_update_count() > updates);
  assert(strstr(bundle->node[index_of("label")].text, "2"));
  updates = zx_ui_update_count();
  assert(zx_ui_frame(1400) == ZX_UI_UNCHANGED);
  assert(zx_ui_update_count() == updates);
  assert(strstr(bundle->node[index_of("label")].text, "2"));
  printf("Retained Three: 120 frames, no app rebuild, geometry reused, live pixels, "
         "picking, CSS/topology/ARIA invalidation, input survives idle frames, "
         "%u forced collections; "
         "VM allocation counter=%zu (start=%zu)\n",
         collections, runtime.allocation_bytes, before_allocations);
  zx_ui_close();
  zx_dispose(&runtime);
  free(bytes);
}
