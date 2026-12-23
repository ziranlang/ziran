#include "../../src/zx/ui/internal.h"
#include "../../src/platform/gpu/scene.h"
#include "../../src/ui/tree.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Node *node(const char *id) {
  int index = ui_node_find(zx_ui.bundle, id);
  assert(index >= 0);
  return &zx_ui.bundle->node[index];
}

static int shown_labels;

static int body_text(void *user, GpuBuilder *b, const AppText *t) {
  (void)b;
  const App *scene = user;
  const AppPaint *paint = NULL;
  for (int i = 0; i < scene->npaint && !paint; i++) {
    if (scene->paint[i].kind == PaintText && &scene->text[scene->paint[i].index] == t) {
      paint = &scene->paint[i];
    }
  }
  assert(paint);
  if (strncmp(t->text, "Setting ", 8) || strchr(t->text + 8, ' ')) {
    return 1;
  }
  AppClip seen = {t->x, t->y, 200, t->size};
  if (paint->clipped) {
    seen = app_clip_intersect(paint->clip, seen);
  }
  if (paint->shape_count) {
    AppClip shape = {paint->shape.x, paint->shape.y, paint->shape.w, paint->shape.h};
    seen = app_clip_intersect(shape, seen);
  }
  shown_labels += seen.w > 0 && seen.h > 0;
  return 1;
}

static int no_image(void *user, GpuBuilder *b, const AppImage *item) {
  (void)user;
  (void)b;
  (void)item;
  return 1;
}

static int no_box(void *user, GpuBuilder *b, const AppRect *item) {
  (void)user;
  (void)b;
  (void)item;
  return 1;
}

static int no_button(void *user, GpuBuilder *b, const AppButton *item) {
  (void)user;
  (void)b;
  (void)item;
  return 1;
}

static int no_editor(void *user, GpuBuilder *b, const AppEditor *item) {
  (void)user;
  (void)b;
  (void)item;
  return 1;
}

/* Count body labels that the GPU capture draws inside their clips. */
static int captured_body_labels(void) {
  App *scene = &zx_ui.bundle->scene;
  GpuCapture capture = {.user = scene,
                        .text = body_text,
                        .image = no_image,
                        .box = no_box,
                        .button = no_button,
                        .editor = no_editor};
  char error[256];
  shown_labels = 0;
  GpuScene *frame = gpu_scene_capture(scene, &capture, error, sizeof error);
  assert(frame);
  gpu_scene_destroy(frame);
  return shown_labels;
}

static void dialog_scroll(void) {
  ScrollBox *box = node("body")->scroll;
  assert(box && box->max_y > 700);
  int labels = captured_body_labels();
  assert(labels > 0);
  double time = 1000;
  for (int swipe = 0; swipe < 3; swipe++) {
    zx_ui_pointer_down(200, 450, "touch");
    zx_ui_frame(time += 16);
    for (int step = 0; step < 10; step++) {
      zx_ui_scroll_delta(0, 33);
      zx_ui_frame(time += 16);
    }
    zx_ui_pointer_up(200, 120, 0);
    zx_ui_frame(time += 16);
    int shown = captured_body_labels();
    fprintf(stderr, "swipe %d: body y %d of %d, %d labels drawn\n", swipe + 1, box->y,
            box->max_y, shown);
    assert(box->y > 0 && shown > 0);
  }
  assert(node("title")->y >= 0 && node("actions")->h > 0);
}

/* Scroll with the wheel, then compare the moved picture with a full layout. */
static void field_scroll(const char *id, int moves) {
  const AppEditor *editor = &zx_ui.bundle->scene.editor;
  if (moves >= 0) {
    zx_ui_input_focus(ui_node_find(zx_ui.bundle, id));
    zx_ui_update();
    assert(editor->visible && editor->y == node(id)->y);
  }
  int editor_y = editor->y, below_y = node("below")->y;
  unsigned long updates = zx_ui_update_count();
  zx_ui_scroll_delta(0, 40);
  zx_ui_scroll_delta(0, 30);
  assert(zx_ui_update_count() == updates);
  assert(node("below")->y == below_y - 70);
  if (moves >= 0) {
    assert(editor->y == editor_y - 70 * moves && editor->y == node(id)->y);
  }
  AppEditor kept = *editor;
  zx_ui_update();
  assert(node("below")->y == below_y - 70);
  assert(editor->visible == kept.visible && editor->y == kept.y && editor->x == kept.x);
  assert(!kept.visible || !memcmp(&editor->clip, &kept.clip, sizeof kept.clip));
  zx_ui_scroll_delta(0, -70);
  assert(node("below")->y == below_y && editor->y == editor_y);
}

/* A place that only the layout of the same frame makes reachable. */
static void grow_checks(void) {
  zx_ui_frame(1000);
  assert(node("grow")->scroll->y == 700 && node("grow")->scroll->layout_y == 700);
  zx_ui_frame(2000);
  assert(node("grow")->scroll->y == 1100 && node("grow")->scroll->layout_y == 1100);
  zx_ui_frame(3000);
  assert(node("grow")->scroll->max_y == 1650 && node("grow")->scroll->y == 1650);
}

static void field_checks(void) {
  grow_checks();
  zx_ui.pointer.valid = 1;
  zx_ui.pointer.x = 10;
  zx_ui.pointer.y = node("box")->y + 10;
  field_scroll("outside", 0);
  field_scroll("inside", 1);
  /* Text that still waits for its rebuild asks for the layout. */
  zx_ui.editor_refresh_at = zx_frame_clock() + 180;
  unsigned long updates = zx_ui_update_count();
  zx_ui_scroll_delta(0, 40);
  assert(zx_ui_update_count() > updates);
  zx_ui_scroll_delta(0, -40);
  zx_ui_input_focus(-1);
  zx_ui_update();
  /* The keyboard alone changes nothing; an outline it paints does. */
  zx_ui.dialogs.keyboard = 1;
  zx_ui_update();
  assert(!zx_ui.dialogs.outlined);
  field_scroll(NULL, -1);
  ui_dialog_focus(&zx_ui.dialogs, zx_ui.bundle, ui_node_find(zx_ui.bundle, "press"), 1);
  zx_ui_update();
  assert(zx_ui.dialogs.outlined);
  updates = zx_ui_update_count();
  zx_ui_scroll_delta(0, 40);
  assert(zx_ui_update_count() > updates);
}

int main(int argc, char **argv) {
  assert(argc == 2 ||
         (argc == 3 && (!strcmp(argv[2], "dialog") || !strcmp(argv[2], "field"))));
  FILE *f = fopen(argv[1], "rb");
  assert(f);
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  rewind(f);
  unsigned char *bytes = malloc(n);
  assert(fread(bytes, 1, n, f) == (size_t)n);
  fclose(f);
  ZxRuntime runtime = {0};
  zx_load(&runtime, bytes, n);
  zx_start(&runtime);
  zx_ui_open(&runtime);
  if (argc == 3 && !strcmp(argv[2], "field")) {
    field_checks();
    zx_ui_close();
    zx_dispose(&runtime);
    free(bytes);
    puts("Native field scroll: a focused field moves with its box without a layout");
    return 0;
  }
  if (argc == 3) {
    dialog_scroll();
    zx_ui_close();
    zx_dispose(&runtime);
    free(bytes);
    puts("Native dialog scroll: touch swipes keep the retained dialog body in the GPU "
         "scene");
    return 0;
  }
  ScrollBox *box = node("scroll")->scroll;
  assert(box && box->max_y == 500);
  int first_y = node("first")->y;
  unsigned long updates = zx_ui_update_count();
  assert(zx_ui_frame(40) == ZX_UI_PIXELS);
  assert(zx_ui_update_count() == updates);
  assert(box->y == 40 && box->layout_y == 40);
  assert(node("first")->y == first_y - 40);
  assert(ui_node_contains(zx_ui.bundle, ui_node_find(zx_ui.bundle, "second"),
                          ui_pointer_hit(zx_ui.bundle, 10, 10)));
  assert(zx_ui_frame(40) == ZX_UI_UNCHANGED);
  assert(zx_ui_frame(999) == ZX_UI_PIXELS);
  assert(box->y == box->max_y);
  assert(zx_ui_frame(600) == ZX_UI_PIXELS);
  assert(box->y == 0);
  assert(zx_ui_frame(700) == ZX_UI_UNCHANGED);
  zx_ui.pointer.valid = 1;
  zx_ui.pointer.x = 10;
  zx_ui.pointer.y = 10;
  zx_ui_scroll_delta(0, 10);
  assert(box->y == 0 && zx_ui_update_count() == updates);
  zx_ui_scroll_delta(0, 40);
  assert(box->y == 40 && zx_ui_update_count() == updates);
  zx_ui_scroll_delta(0, 20);
  assert(zx_ui_update_count() > updates && node("scroll")->scroll->y == 40);
  updates = zx_ui_update_count();
  zx_ui_scroll_delta(0, 30);
  assert(zx_ui_update_count() > updates && node("scroll")->scroll->y == 70);
  updates = zx_ui_update_count();
  zx_ui.pointer.y = 110;
  zx_ui_scroll_delta(0, 40);
  assert(node("ordinary")->scroll->y == 40);
  assert(zx_ui_update_count() == updates);
  assert(zx_ui_frame(800) == ZX_UI_CHANGED);
  assert(zx_ui_update_count() > updates);
  zx_ui_close();
  zx_dispose(&runtime);
  free(bytes);
  puts("Native scroll frames: retained geometry, hit testing, clamping, idle wheel, "
       "legacy booleans and independent scroll passed");
}
