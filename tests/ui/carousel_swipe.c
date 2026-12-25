/* Headless carousel measurement: real swipe releases against the real Material
 * carousel, dispatched straight to the pointer callbacks of its stage, with the
 * one tree refresh that each release requires timed as it executes. Wall clock
 * and thread CPU, in fractional ms. No window, so this is pointer callback and
 * tree timing only: it excludes layout, GPU and animation. */
#include "../../src/zx/ui/internal.h"
#include "../../src/zx/styles.h"
#include "../../src/zx/events.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void zx_view_prepare(ZxRuntime *);

static Node *node(const char *id) {
  int index = ui_node_find(zx_ui.bundle, id);
  assert(index >= 0);
  return &zx_ui.bundle->node[index];
}

static int row_styles;
void __real_css_compute(const CssNode *, Style *);

void __wrap_css_compute(const CssNode *element, Style *style) {
  if (element->id && !strcmp(element->id, "recovered")) {
    row_styles++;
  }
  __real_css_compute(element, style);
}

static int stamped = -1;

static ZxValue stamp(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r, (void)self;
  assert(n == 1);
  stamped = (int)args[0].number;
  return zx_void();
}

static double monotonic_ms(void) {
  struct timespec now;
  assert(!clock_gettime(CLOCK_MONOTONIC, &now));
  return (double)now.tv_sec * 1e3 + now.tv_nsec / 1e6;
}

static double cpu_ms(void) {
  struct timespec now;
  assert(!clock_gettime(CLOCK_THREAD_CPUTIME_ID, &now));
  return (double)now.tv_sec * 1e3 + now.tv_nsec / 1e6;
}

/* A touch at X, Y, as the pointer callbacks read them. */
static ZxValue touch(ZxRuntime *r, double x, double y) {
  ZxValue event = zx_object(r, NULL, NULL, 0);
  zx_set(r, event, zx_utf8(r, "clientX"), zx_number(x));
  zx_set(r, event, zx_utf8(r, "clientY"), zx_number(y));
  zx_set(r, event, zx_utf8(r, "pointerType"), zx_utf8(r, "touch"));
  zx_set(r, event, zx_utf8(r, "button"), zx_number(0));
  return event;
}

static void send(ZxRuntime *r, Node *stage, int which, ZxValue event) {
  zx_event_call(r, zx_ui.events.heap->items[stage->pointer_event[which]], event);
}

/* One swipe release to the left: down and move first, then the timed release,
 * which runs the pointer callback and the one tree refresh that it requires. */
static void swipe(ZxRuntime *r, int page, double *wall, double *cpu) {
  Node *stage = node("measure-stage");
  double x = (double)stage->x + stage->w / 2, y = (double)stage->y + stage->h / 2;
  send(r, stage, 0, touch(r, x, y));
  send(r, stage, 1, touch(r, x - 30, y));
  *wall = monotonic_ms();
  double processor = cpu_ms();
  send(r, stage, 2, touch(r, x - 80, y));
  zx_ui_tree_refresh();
  *cpu = cpu_ms() - processor;
  *wall = monotonic_ms() - *wall;
  assert(stamped == page); /* the release chose exactly this page */
  char id[16];
  snprintf(id, sizeof id, "mark-%d", page);
  assert(strstr(node(id)->text, "shown")); /* and it shows it */
  snprintf(id, sizeof id, "mark-%d", (page + 4) % 5);
  assert(strstr(node(id)->text, "waiting")); /* the slide before it waits */
}

int main(int argc, char **argv) {
  assert(argc == 2);
  FILE *f = fopen(argv[1], "rb");
  assert(f);
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  rewind(f);
  unsigned char *bytes = malloc((size_t)n);
  assert(fread(bytes, 1, (size_t)n, f) == (size_t)n);
  fclose(f);
  ZxRuntime r = {0};
  zx_load(&r, bytes, (size_t)n);
  zx_view_prepare(&r);
  zx_register_native(&r, "test.stamp", stamp);
  zx_start(&r);
  css_reset();
  css_add_text("#measure-stage > div:last-child { color: #123456 }");
  zx_ui.runtime = &r;
  zx_ui.bundle = calloc(1, sizeof *zx_ui.bundle);
  assert(zx_ui.bundle);
  zx_ui_tree_refresh();
  /* The frame after startup joins the neighbours, as for a user who swipes
   * after the carousel has settled in. */
  assert(zx_frames_call(&zx_ui.frames, zx_ui.bundle, &r, zx_ui.events, 16) ==
         ZX_FRAME_REBUILD);
  zx_ui_tree_refresh();
  assert(node("mark-0") && node("mark-1") && node("mark-4"));
  int builds = atoi(node("label")->text);
  assert(builds > 0);
  double wall[4], cpu[4];
  for (int page = 1; page <= 4; page++) {
    swipe(&r, page, &wall[page - 1], &cpu[page - 1]);
    assert(atoi(node("label")->text) == builds);
    int found = 0;
    for (size_t i = 0; i < zx_ui.frames.count; i++) {
      ZxUiFrame frame = zx_ui.frames.items[i];
      if (frame.node == node("art")->arg) {
        zx_event_call(&r, zx_ui.events.heap->items[frame.event], zx_number(page));
        assert(stamped == 100 + page);
        found++;
      }
    }
    assert(found == 1);
  }
  int shell = node("shell")->arg;
  zx_ui.pointer.state[shell] = CSS_FOCUS_WITHIN;
  zx_ui_tree_refresh();
  assert(node("shell")->control_state & CSS_FOCUS_WITHIN);
  assert(atoi(node("label")->text) == builds);
  zx_ui.pointer.state[shell] = 0;
  assert(zx_ui_tree_restyle(0) == ZX_RESTYLE_SAME);
  zx_ui_tree_refresh();
  assert(atoi(node("label")->text) == builds);
  css_add_text("#shell:focus-within #label {color:#246813}");
  zx_ui_tree_refresh();
  zx_ui.pointer.state[shell] = CSS_FOCUS_WITHIN;
  assert(zx_ui_tree_restyle(0) == ZX_RESTYLE_CHANGED);
  assert(zx_ui.bundle->style[node("label")->style_id].color == 0x246813);
  zx_ui.pointer.state[shell] = 0;
  row_styles = 0;
  zx_ui_tree_refresh();
  assert(row_styles > 0);
  row_styles = 0;
  zx_ui_tree_refresh();
  assert(row_styles == 0);
  builds = atoi(node("label")->text);
  css_add_text("#label { color: #345678 }");
  zx_ui_tree_refresh();
  assert(atoi(node("label")->text) > builds);
  assert(zx_ui.bundle->style[node("label")->style_id].color == 0x345678);
  printf("carousel swipes, pointer callback and tree timing, fractional ms, "
         "excluding layout, GPU and animation: first release %.3f wall, "
         "%.3f CPU; later releases %.3f/%.3f/%.3f wall, %.3f/%.3f/%.3f CPU\n",
         wall[0], cpu[0], wall[1], wall[2], wall[3], cpu[1], cpu[2], cpu[3]);
  zx_ui_tree_clear();
  zx_css_storage_clear(1);
  free(zx_ui.bundle);
  zx_ui.bundle = NULL;
  zx_dispose(&r);
  free(bytes);
  puts("Carousel swipes: the first release and the later ones timed apart, "
       "each page and its neighbours checked");
  return 0;
}
