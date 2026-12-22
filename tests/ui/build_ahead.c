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
