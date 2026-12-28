/* A page built ahead reaches the host's caches but never the window, and whatever the
 * window holds, such as a focus or a scroll offset, keeps it from being built. */
#include "../../src/zx/ui/internal.h"
#include "../../src/zx/heap.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void zx_view_prepare(ZxRuntime *);
static char log_text[1024];
static int applied, prepared, touches, waiting;

static int scene_shows(const App *scene, const char *text) {
  for (int i = 0; i < scene->ntext; i++) {
    if (scene->text[i].text && !strcmp(scene->text[i].text, text)) {
      return 1;
    }
  }
  return 0;
}

int __wrap_platform_apply(const App *scene) {
  assert(!scene_shows(scene, "Second page") && scene_shows(scene, "Fading"));
  applied++;
  return 0;
}

void __wrap_platform_redraw(const App *scene) {
  assert(!scene_shows(scene, "Second page"));
}

/* A touch arrives while the second page is half built. */
static int input_waiting(void) {
  return waiting;
}

static void page_prepared(const App *scene) {
  assert(scene_shows(scene, "Second page") && !scene_shows(scene, "Fading"));
  prepared++;
}

static ZxValue calls(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)self;
  assert(count == 1);
  char *name = zx_to_utf8(r, args[0]);
  strcat(strcat(log_text, name), " ");
  waiting = touches && !strcmp(name, "half");
  free(name);
  return zx_void();
}

/* Asks for a focus as the window does. */
static void ask_focus(ZxRuntime *r, const char *id, int caret, int has_caret) {
  (void)r;
  (void)caret;
  (void)has_caret;
  free(zx_ui.pending_focus);
  zx_ui.pending_focus = strdup(id);
}

static int find(const char *id) {
  return ui_node_find(zx_ui.bundle, id);
}

static void click(const char *id) {
  const Node *node = &zx_ui.bundle->node[find(id)];
  zx_ui_press(node->x + 2, node->y + 2, "mouse");
  zx_ui_pointer_up(node->x + 2, node->y + 2, 0);
}

static int count(const char *name) {
  int found = 0;
  for (const char *at = log_text; (at = strstr(at, name)); at++) {
    found++;
  }
  return found;
}

/* One frame, LATER milliseconds from now; returns whether it built the page. */
static int frame(int later) {
  int before = prepared;
  *log_text = 0;
  zx_ui_frame(zx_frame_clock() + later);
  assert(find("home") >= 0 && find("second") < 0);
  if (prepared == before) {
    assert(!*log_text);
  } else {
    assert(count("show") == 1 && count("mount") == 2 && count("unmount") == 1 &&
           count("back") == 1 && count("half") && count("half") == count("rest"));
  }
  return prepared != before;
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
  zx_register_native(&runtime, "test.calls", calls);
  runtime.focus = ask_focus;
  zx_start(&runtime);
  css_reset();
  zx_ui.runtime = &runtime;
  zx_ui.bundle = calloc(1, sizeof *zx_ui.bundle);
  assert(zx_ui.bundle);
  zx_ui_update();
  assert(applied == 1);
  assert(!zx_ui_prepared && !*log_text);
  zx_ui_prepared = page_prepared;
  zx_ui_input_waiting = input_waiting;

  assert(frame(0) && applied == 2);
  assert(!zx_ui.focused_input && !zx_ui.pending_focus);

  zx_ui_input_focus(find("entry"));
  zx_ui_update();
  assert(!frame(0) && zx_ui.focused_input);
  zx_ui_input_focus(-1);
  zx_ui_update();
  assert(frame(0));

  int down = 40;
  assert(zx_ui_scroll_element_to(&runtime, "list", NULL, &down));
  zx_ui_update();
  assert(!frame(0) && zx_ui.bundle->node[find("list")].scroll->y == 40);
  down = 0;
  assert(zx_ui_scroll_element_to(&runtime, "list", NULL, &down));
  zx_ui_update();
  assert(frame(0));

  /* A touch in the middle: the page is left at once, and built again later. */
  touches = 1;
  *log_text = 0;
  int before = prepared;
  zx_ui_frame(zx_frame_clock());
  assert(prepared == before && count("half") == 1 && !count("rest"));
  assert(count("stopped") == 1 && !count("back") && count("unmount") == 1);
  assert(find("home") >= 0 && find("second") < 0 && !zx_ui.focused_input);
  touches = waiting = 0;
  assert(frame(0));

  /* A queued touch must prevent even the first call to show(). Intermittent
   * retained animation frames also leave no room for speculative layout. */
  waiting = 1;
  assert(!frame(0));
  waiting = 0;
  zx_ui.paint_at = zx_frame_clock();
  assert(!frame(100));
  assert(frame(1100));
  zx_ui.paint_at = 0;

  /* Cancellation cannot skip restoring the visible page. The same cost
   * fits a 60 Hz display but not a 120 Hz one. Layout alone cannot clear it. */
  zx_ui_frame_interval(1000.0 / 120);
  zx_ui.visible_rebuild_ms = 12;
  assert(!frame(1100));
  zx_ui_update_frame(zx_frame_clock(), 0);
  assert(zx_ui.visible_rebuild_ms == 12 && !frame(1100));
  zx_ui_frame_interval(1000.0 / 60);
  assert(frame(1100));
  assert(zx_ui.visible_rebuild_ms > 0 && zx_ui.visible_rebuild_ms != 12);
  zx_ui_frame_interval(0);

  /* Settle a retained page in the existing scrollport. Only the commit
   * rebuilds controls. Sampling the same offset again needs no capture. */
  int list = find("list");
  Node *stage = &zx_ui.bundle->node[list];
  stage->swipe_threshold = 40;
  assert(stage->scroll && stage->scroll->retained == SCROLL_PAN);
  zx_ui.pointer.capture = ui_capture_name(zx_ui.bundle, list);
  zx_ui.page = (PageGesture){
      .active = 1, .snapping = 1, .started = 100, .duration = 100, .to = 200};
  int prior = applied;
  assert(zx_ui_frame(100) == ZX_UI_UNCHANGED);
  assert(zx_ui_frame(150) == ZX_UI_PIXELS && stage->scroll->layout_x == 175);
  assert(zx_ui_frame(150.01) == ZX_UI_UNCHANGED && applied == prior + 1);
  assert(zx_ui_frame(200) == ZX_UI_PIXELS && stage->scroll->layout_x == 200);
  assert(zx_ui_frame(216) == ZX_UI_CHANGED && !zx_ui.page.active);
  assert(!zx_ui.pointer.capture && applied == prior + 3);

  /* With display finger coordinates, publish one held slide and one snap.
   * The lift can be farther along than the last delivered move. */
  list = find("list");
  stage = &zx_ui.bundle->node[list];
  stage->swipe_threshold = 40;
  assert(stage->scroll->slides && stage->w > 100);
  zx_ui.pointer_type = "touch";
  zx_ui.pointer.capture = ui_capture_name(zx_ui.bundle, list);
  zx_ui.pointer.down = 1;
  zx_ui.page =
      (PageGesture){.active = 1,
                    .x = 150,
                    .y = 30,
                    .follow = {.gesture = 42, .finger = 300, .density = 2, .way = 1}};
  prior = applied;
  for (int x = 149; x >= 80; x--) {
    zx_ui_pointer_move(x, 30);
  }
  const AppAhead *ahead = zx_ui.bundle->scene.ahead;
  assert(applied == prior + 1 && ahead && ahead->slides == 1);
  assert(ahead->slide->follow.gesture == 42 && ahead->slide->follow.least == -stage->w);
  zx_ui_pointer_up(50, 30, 0);
  assert(applied == prior + 2 && zx_ui.page.from == 100 && zx_ui.page.to == stage->w);
  double end = zx_ui.page.started + zx_ui.page.duration;
  const AppSlide *snap = zx_ui.bundle->scene.ahead->slide;
  assert(!snap->follow.gesture && snap->count > 1);
  assert(snap->pose[snap->count - 1].transform[4] == 100 - stage->w);
  assert(zx_ui_frame(end - 1) == ZX_UI_UNCHANGED && applied == prior + 2);
  assert(zx_ui_frame(end + 1) == ZX_UI_CHANGED && applied == prior + 3);
  assert(!zx_ui.pointer.capture && !zx_ui.page.active);

  /* A short native drag returns to the same page. The retained strip must
   * be recentered for hit testing without rebuilding the application. */
  list = find("list");
  stage = &zx_ui.bundle->node[list];
  stage->swipe_threshold = 40;
  zx_ui.pointer.capture = ui_capture_name(zx_ui.bundle, list);
  zx_ui.pointer.down = 1;
  zx_ui.page =
      (PageGesture){.active = 1,
                    .x = 150,
                    .y = 30,
                    .follow = {.gesture = 43, .finger = 300, .density = 2, .way = 1}};
  zx_ui_pointer_move(130, 30);
  zx_ui_pointer_up(125, 30, 0);
  assert(zx_ui.page.snapping && !zx_ui.page.to && stage->scroll->layout_x == 25);
  unsigned long revision = zx_ui_update_count();
  end = zx_ui.page.started + zx_ui.page.duration;
  assert(zx_ui_frame(end + 1) == ZX_UI_CHANGED);
  assert(!zx_ui.pointer.capture && !zx_ui.page.active);
  assert(zx_ui_update_count() == revision);
  assert(!stage->scroll->x && !stage->scroll->layout_x);
  assert(!zx_ui.bundle->scene.ahead || !zx_ui.bundle->scene.ahead->slides);

  /* Not within a second of a touch, nor under a dialog. */
  click("motion-button");
  assert(!frame(0) && !frame(500));
  click("motion-button");
  zx_ui_motion_sample(zx_frame_clock() + 5000);
  assert(frame(6000));
  click("dialog-button");
  assert(zx_ui.dialogs.count == 1 && !frame(8000) && zx_ui.dialogs.count == 1);

  puts("pages built ahead stay out of sight");
  return 0;
}
