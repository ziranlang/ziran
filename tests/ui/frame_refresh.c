/* Real shared input/tree/layout; presentation is counted without a display. */
#include "../../src/zx/ui/internal.h"
#include "../../src/zx/styles.h"
#include "../../src/zx/heap.h"
#include "../../src/ui/layout/internal.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void zx_view_prepare(ZxRuntime *);
static unsigned roots, presentations;
static unsigned transitions, stable_styles, resized_styles;

static unsigned fixed_minima, shrink_minima;
int __real_layout_text_minimum(const Node *, const Style *, TextFont);

int __wrap_layout_text_minimum(const Node *n, const Style *s, TextFont face) {
  if (n->text && !strcmp(n->text, "Fixed minimum probe")) {
    fixed_minima++;
  }
  if (n->text && !strcmp(n->text, "S")) {
    shrink_minima++;
  }
  return __real_layout_text_minimum(n, s, face);
}

void __real_css_compute(const CssNode *, Style *);

void __wrap_css_compute(const CssNode *css, Style *style) {
  if (css->id && !strcmp(css->id, "stable")) {
    stable_styles++;
  }
  if (css->id && !strcmp(css->id, "resized")) {
    resized_styles++;
  }
  __real_css_compute(css, style);
}

static double delays[] = {-1, -1};
static int replace_callback;

static ZxValue replacement(ZxRuntime *r, ZxValue self, const ZxValue *args,
                           size_t count) {
  (void)r;
  (void)self;
  (void)args;
  assert(count == 1);
  return zx_boolean(0);
}

static ZxValue transition_update(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                 size_t count) {
  (void)r;
  (void)self;
  assert(count == 2 && args[1].type == ZX_ARRAY && args[1].heap->length == 1);
  transitions++;
  return zx_void();
}

static ZxValue transition_count(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                size_t count) {
  (void)r;
  (void)self;
  (void)args;
  assert(!count);
  return zx_number(transitions);
}

int __wrap_platform_apply(const App *scene) {
  assert(scene->w == 400 && scene->h == 300);
  return 0;
}

void __wrap_platform_redraw(const App *scene) {
  (void)scene;
  presentations++;
}

static int probe_width;

static ZxValue probe(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)r;
  (void)self;
  (void)args;
  (void)count;
  return zx_number(probe_width);
}

static ZxValue measured_width(ZxRuntime *r, ZxValue self, const ZxValue *args,
                              size_t count) {
  (void)r;
  (void)self;
  (void)args;
  assert(!count);
  UiBox box;
  return zx_number(ui_bounds_read(&zx_ui.measurements, "width-probe", &box) ? box.width
                                                                            : 1);
}

static ZxValue root(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)self;
  (void)args;
  assert(!count);
  roots++;
  UiBox box;
  int measured = ui_bounds_read(&zx_ui.measurements, "stable", &box);
  zx_ui_transition_watch(0, zx_native_closure(r, transition_update, NULL, 0),
                         zx_void());
  return zx_number(measured ? box.width : 0);
}

static ZxValue delay(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)r;
  (void)self;
  assert(count == 1 && args[0].type == ZX_NUMBER);
  int index = (int)args[0].number;
  assert(index >= 0 && index < 2);
  if (index == 1 && replace_callback) {
    replace_callback = 0;
    int player = ui_node_find(zx_ui.bundle, "player");
    int replaced = 0;
    for (size_t i = 0; i < zx_ui.frames.count; i++) {
      if (zx_ui.frames.items[i].node == player) {
        zx_set(r, zx_ui.events, zx_number(zx_ui.frames.items[i].event),
               zx_native_closure(r, replacement, NULL, 0));
        replaced = 1;
      }
    }
    assert(replaced);
  }
  return zx_number(delays[index]);
}

static Node *node(const char *id) {
  int index = ui_node_find(zx_ui.bundle, id);
  assert(index >= 0);
  return &zx_ui.bundle->node[index];
}

int main(int argc, char **argv) {
  assert(argc == 2);
  /* A clock phase can be ahead of a delayed caller or thousands of ticks old. */
  zx_ui_frame_interval(16);
  zx_ui_frame_phase(100);
  assert(zx_ui_display_frame(99, 16) == 116);
  assert(zx_ui_display_frame(100, 16) == 116);
  assert(zx_ui_display_frame(109, 16) == 132);
  assert(zx_ui_display_frame(16101, 16) == 16116);
  zx_ui_frame_interval(8);
  assert(zx_ui_display_frame(108, 8) == 116);
  zx_ui_frame_phase(INFINITY);
  assert(zx_ui_display_frame(98, 8) == 106);
  zx_ui_frame_interval(0);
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
  zx_register_native(&runtime, "test.root", root);
  zx_register_native(&runtime, "test.probe", probe);
  zx_register_native(&runtime, "test.width", measured_width);
  zx_register_native(&runtime, "test.delay", delay);
  zx_register_native(&runtime, "test.transitions", transition_count);
  zx_start(&runtime);
  css_reset();
  zx_ui.runtime = &runtime;
  zx_ui.viewport_w = 400;
  zx_ui.viewport_h = 300;
  zx_ui.bundle = calloc(1, sizeof *zx_ui.bundle);
  assert(zx_ui.bundle);
  zx_ui_update();

  /* The first pass measures the parent. Only the child changes on the
   * settling pass. The ordinary refresh below still runs every producer. */
  assert(roots == 2 && stable_styles == 1 && resized_styles == 2);
  assert(node("resized")->w == 90);
  fprintf(stderr, "exact-fit minima %u, shrinking minima %u, widths %d/%d\n",
          fixed_minima, shrink_minima, node("fixed-cell")->w, node("shrink-cell")->w);
  assert(shrink_minima && node("shrink-cell")->w == 70);
  assert(!fixed_minima && node("fixed-cell")->w == 90);
  unsigned before = roots;
  unsigned long updates = zx_ui_update_count();
  assert(zx_ui_frame(100) == ZX_UI_CHANGED);
  assert(roots == before + 1);
  assert(stable_styles == 2 && resized_styles == 3);
  assert(zx_ui_update_count() == updates + 1);

  /* A transition callback changes state after the first tree was published. */
  ZxValue names[] = {zx_utf8(&runtime, "forward")};
  ZxValue types = zx_array(&runtime, names, 1);
  size_t slot = zx_ui.events.heap->length;
  zx_set(&runtime, zx_ui.events, zx_number((double)slot), types);
  for (size_t i = 0; i < zx_ui.frames.count; i++) {
    zx_ui.frames.items[i].transition_types = (int)slot;
  }
  before = roots;
  assert(zx_ui_frame(101) == ZX_UI_CHANGED);
  assert(roots == before + 2);
  assert(!strcmp(node("transition")->text, "1"));

  /* An unrelated retained player update must not flush the native draft. */
  zx_ui_input_focus((int)(node("entry") - zx_ui.bundle->node));
  zx_ui_update();
  zx_ui_text_selection(zx_utf8(&runtime, "draft edited"), 4, 9);
  assert(zx_ui.editor_refresh_at > 0);
  double deadline = zx_ui.editor_refresh_at;
  before = roots;
  updates = zx_ui_update_count();
  assert(zx_ui_frame(16) == ZX_UI_CHANGED);
  assert(roots == before && zx_ui_update_count() == updates);
  assert(zx_ui.editor_refresh_at == deadline);
  assert(!strcmp(zx_ui.editor.value, "draft edited"));
  assert(zx_ui.editor.anchor == 4 && zx_ui.editor.cursor == 9);

  assert(!strcmp(node("clock")->text, "Time 16"));
  assert(!strcmp(zx_ui.bundle->scene.editor.text, "draft edited"));
  /* A real structural refresh still consumes the deadline and binds text. */
  zx_ui_update();
  assert(zx_ui.editor_refresh_at == 0);
  assert(!strcmp(zx_ui.editor.value, "draft edited"));
  assert(zx_ui.editor.anchor == 4 && zx_ui.editor.cursor == 9);

  /* All rendered callbacks must opt in. A hint alone never rebuilds. */
  delays[0] = 300;
  delays[1] = 100;
  double time = zx_frame_clock();
  before = roots;
  updates = zx_ui_update_count();
  assert(zx_ui_frame(time) == ZX_UI_UNCHANGED);
  assert(roots == before && zx_ui_update_count() == updates);
  assert(zx_frames_delay(&zx_ui.frames, zx_ui.bundle, time, 0) == 100);
  assert(zx_frames_delay(&zx_ui.frames, zx_ui.bundle, time + 100, 250) == 0);
  assert(zx_ui_frame_deadline_delay() > 0);
  assert(zx_ui_frame_deadline_delay() <= 100);

  /* Paused timers can extend their next sample, but not mask another clock. */
  delays[1] = 1000;
  assert(zx_ui_frame(time) == ZX_UI_UNCHANGED);
  assert(zx_frames_delay(&zx_ui.frames, zx_ui.bundle, time, 0) == 300);
  /* Updating a retained callback invalidates the previous callback's promise. */
  replace_callback = 1;
  assert(zx_ui_frame(time) == ZX_UI_UNCHANGED);
  assert(zx_ui_frame_deadline_delay() == 0);
  zx_ui_update();
  /* Resume or unknown animation cancels the previous deadline immediately. */
  delays[1] = -1;
  assert(zx_ui_frame(time) == ZX_UI_CHANGED);
  assert(zx_ui_frame_deadline_delay() == 0);

  /* A native input deadline caps even explicitly idle callbacks. */
  delays[1] = 1000;
  assert(zx_ui_frame(time) == ZX_UI_UNCHANGED);
  zx_ui_text_selection(zx_utf8(&runtime, "draft edited again"), 6, 12);
  assert(zx_ui.editor_refresh_at > 0);
  assert(zx_ui_frame_deadline_delay() >= 0);
  assert(zx_ui_frame_deadline_delay() <= 180);
  zx_ui.refresh_pending = 1;
  assert(zx_ui_frame_deadline_delay() == 0);
  zx_ui.refresh_pending = 0;
  zx_ui_update();
  assert(zx_ui_frame_deadline_delay() == 0); /* Fresh callbacks have no promise. */
  assert(!strcmp(zx_ui.editor.value, "draft edited again"));
  assert(zx_ui.editor.anchor == 6 && zx_ui.editor.cursor == 12);

  /* A cold, accurate estimate can build its dependent child immediately.
   * A resize or a stale remount must still settle before presentation. */
  before = roots;
  probe_width = 120;
  zx_ui_update();
  assert(roots == before + 1 && node("width-result")->w == 120);
  before = roots;
  probe_width = 155;
  zx_ui_update();
  assert(roots == before + 2 && node("width-result")->w == 155);
  probe_width = 0;
  zx_ui_update();
  UiBox missing;
  assert(!ui_bounds_read(&zx_ui.measurements, "width-probe", &missing));
  before = roots;
  probe_width = 155;
  zx_ui_update();
  assert(roots == before + 1 && node("width-result")->w == 155);
  ZxUiFrames empty = {0};
  assert(zx_frames_delay(&empty, zx_ui.bundle, time, 0) == -1);
  printf("frame refresh: one ordinary rebuild, transition state settled, "
         "retained player preserved draft/caret/deadline; explicit earliest "
         "deadline, unknown animation, input wake and callback reset passed; "
         "presentations=%u\n",
         presentations);
  free(zx_ui.focused_input);
  zx_ui.focused_input = NULL;
  text_input_dispose(&zx_ui.editor);
  zx_ui_tree_clear();
  zx_css_storage_clear(1);
  free(zx_ui.bundle);
  zx_ui.bundle = NULL;
  zx_frames_dispose(&zx_ui.frames);
  css_reset();
  zx_dispose(&runtime);
  free(bytes);
}
