/* Compare a view that reuses and rebuilds its parts with one that is built
 * from scratch at every step: children, layout, clicks, accessibility tree. */
#include "../../src/zx/ui/internal.h"
#include "../../src/zx/events.h"
#include "../../src/accessibility.h"
#include "../../src/platform/x11/svg.h"
#include "../../src/ui/tree.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>

static double stamped;
static size_t computed, rows;
int __real_layout_flex_row(Bundle *, Node *, Style *, int, int, int, int, int,
                           unsigned long, float, int, int, int, int);

int __wrap_layout_flex_row(Bundle *b, Node *n, Style *style, int x, int y, int width,
                           int cw, int cy, unsigned long color, float size, int font,
                           int weight, int italic, int fixed_height) {
  rows++;
  return __real_layout_flex_row(b, n, style, x, y, width, cw, cy, color, size, font,
                                weight, italic, fixed_height);
}

void __real_css_compute(const CssNode *, Style *);

void __wrap_css_compute(const CssNode *element, Style *style) {
  computed++;
  __real_css_compute(element, style);
}

static ZxValue stamp(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  assert(n == 1);
  stamped = args[0].number;
  return zx_void();
}

static uint64_t bytes_hash(uint64_t h, const void *data, size_t n) {
  const unsigned char *s = data;
  for (size_t i = 0; i < n; i++) {
    h = (h ^ s[i]) * 1099511628211ULL;
  }
  return h;
}

static uint64_t number(uint64_t h, double value) {
  return bytes_hash(h, &value, sizeof value);
}

static uint64_t text(uint64_t h, const char *s) {
  return bytes_hash(h, s ? s : "", s ? strlen(s) + 1 : 1);
}

enum { CHILDREN, LAYOUT, CLICKS, ACCESSIBILITY, PARTS };

static void snapshot(ZxRuntime *r, uint64_t out[PARTS]) {
  Bundle *b = zx_ui.bundle;
  for (int i = 0; i < PARTS; i++) {
    out[i] = 1469598103934665603ULL;
  }
  int linked = b->nrootkids, scrolls = 0;
  for (const ScrollBox *s = b->scroll_boxes; s; s = s->next) {
    assert(s->index >= 0 && s->index < b->nnode && b->node[s->index].scroll == s);
    scrolls++;
    assert(scrolls <= b->nnode);
  }
  out[CHILDREN] =
      bytes_hash(out[CHILDREN], b->rootkids, b->nrootkids * sizeof(uint16_t));
  for (int i = 0; i < b->nnode; i++) {
    const Node *n = &b->node[i];
    linked += n->nkids;
    scrolls -= n->scroll != NULL;
    for (int j = 0; j < n->nkids; j++) {
      assert(b->node[n->kids[j]].parent == i && (!j || n->kids[j] > n->kids[j - 1]));
      out[CHILDREN] = number(out[CHILDREN], n->kids[j]);
    }
    out[CHILDREN] = number(text(out[CHILDREN], n->text), n->tag);
    out[LAYOUT] = number(out[LAYOUT], b->style[n->style_id].color);
    const int box[] = {n->parent, n->nkids, n->x, n->y, n->w, n->h};
    out[LAYOUT] = bytes_hash(out[LAYOUT], box, sizeof box);
  }
  assert(linked == b->nnode && scrolls == 0);
  for (int i = 0; i < b->scene.npaint; i++) {
    const AppPaint *paint = &b->scene.paint[i];
    out[LAYOUT] = number(out[LAYOUT], paint->kind);
    out[LAYOUT] = number(out[LAYOUT], paint->clipped);
    if (paint->clipped) {
      out[LAYOUT] = bytes_hash(out[LAYOUT], &paint->clip, sizeof paint->clip);
    }
    if (paint->kind == PaintRect) {
      const AppRect *rect = &b->scene.rect[paint->index];
      const int box[] = {rect->x, rect->y, rect->w, rect->h};
      out[LAYOUT] = bytes_hash(out[LAYOUT], box, sizeof box);
      out[LAYOUT] = number(out[LAYOUT], rect->color);
    }
    if (paint->kind == PaintText) {
      const AppText *line = &b->scene.text[paint->index];
      out[LAYOUT] = number(number(text(out[LAYOUT], line->text), line->x), line->y);
    }
  }
  out[CLICKS] = number(out[CLICKS], b->scene.nbutton);
  for (int i = 0; i < b->scene.nbutton; i++) {
    const AppButton *button = &b->scene.button[i];
    const int box[] = {button->x,    button->y,   button->w,    button->h,
                       button->kind, button->arg, button->event};
    out[CLICKS] = bytes_hash(out[CLICKS], box, sizeof box);
  }
  for (int i = 0; i < b->nnode; i++) {
    /* The first node with a handler is the step button itself. */
    if (b->node[i].event != 0xffff &&
        strcmp(zx_ui_node_string(&b->node[i], SEM_ID), "step")) {
      stamped = 0;
      zx_event_call(r, zx_ui.events.heap->items[b->node[i].event], zx_void());
      out[CLICKS] = number(number(out[CLICKS], i), stamped);
    }
  }
  assert(a11y_build(b) == 0);
  for (int i = 0; i < a11y_count(); i++) {
    const A11yNode *n = a11y_node(i);
    out[ACCESSIBILITY] = text(text(out[ACCESSIBILITY], n->role), n->name);
    const int box[] = {n->parent, n->source, n->nkids, n->x, n->y, n->w, n->h};
    out[ACCESSIBILITY] = bytes_hash(out[ACCESSIBILITY], box, sizeof box);
    out[ACCESSIBILITY] =
        bytes_hash(out[ACCESSIBILITY], n->kids, n->nkids * sizeof *n->kids);
  }
}

static ZxValue handler(const char *id, int frame) {
  int at = ui_node_find(zx_ui.bundle, id);
  assert(at >= 0);
  if (!frame) {
    return zx_ui.events.heap->items[zx_ui.bundle->node[at].event];
  }
  assert(zx_ui.frames.count == 1 && zx_ui.frames.items[0].node == at);
  return zx_ui.events.heap->items[zx_ui.frames.items[0].event];
}

int main(int argc, char **argv) {
  assert(argc == 5);
  int record = !strcmp(argv[3], "record"), loop = !strcmp(argv[3], "loop"),
      steps = atoi(argv[4]);
  FILE *reference = fopen(argv[2], record ? "wb" : "rb"), *file = fopen(argv[1], "rb");
  assert(reference && file);
  fseek(file, 0, SEEK_END);
  long size = ftell(file);
  rewind(file);
  unsigned char *bytes = malloc((size_t)size);
  assert(fread(bytes, 1, (size_t)size, file) == (size_t)size);
  fclose(file);
  ZxRuntime r = {0};
  zx_load(&r, bytes, (size_t)size);
  zx_register_native(&r, "test.stamp", stamp);
  x11_svg_prepare();
  zx_start(&r);
  zx_ui_open(&r);
  int in_place = 0, most = 0;
  for (int i = 1; i <= steps; i++) {
    if (i % 4 == 0) {
      /* A pointer pass on the roots can leave every row unchanged. The
       * next window must still reuse verified descendants across slots. */
      if (!record && ui_node_find(zx_ui.bundle, "sliding") >= 0) {
        Bundle *b = zx_ui.bundle;
        for (int hover = 1; hover >= 0; hover--) {
          for (int j = 0; j < b->nrootkids; j++) {
            zx_ui.pointer.state[b->rootkids[j]] = hover ? CSS_HOVER : 0;
          }
          zx_ui_tree_restyle(1);
        }
      }
      zx_event_call(&r, handler("step", 0), zx_void());
      if (record) {
        zx_ui_tree_clear();
      }
      zx_ui_update();
    }
    if (record) {
      zx_event_call(&r, handler("live", 1), zx_number(i));
      zx_ui_tree_clear();
      zx_ui_update();
    } else {
      int result = zx_frames_call(&zx_ui.frames, zx_ui.bundle, &r, zx_ui.events, i);
      in_place += result == ZX_FRAME_LAYOUT;
      zx_ui_update_frame(i, result != ZX_FRAME_LAYOUT);
    }
    most = zx_ui.bundle->nnode > most ? zx_ui.bundle->nnode : most;
    if (loop) {
      if (i == steps / 10 || i == steps) {
        struct rusage usage;
        assert(getrusage(RUSAGE_SELF, &usage) == 0);
        printf("after %d rebuilds: %ld KiB at most\n", i, usage.ru_maxrss);
      }
      continue;
    }
    uint64_t now[PARTS], expected[PARTS];
    snapshot(&r, now);
    if (record) {
      assert(fwrite(now, sizeof now, 1, reference) == 1);
      continue;
    }
    assert(fread(expected, sizeof expected, 1, reference) == 1);
    for (int part = 0; part < PARTS; part++) {
      if (now[part] != expected[part]) {
        static const char *names[] = {"children", "layout", "clicks", "accessibility"};
        fprintf(stderr, "step %d: %s differ from a new view\n", i, names[part]);
        return 1;
      }
    }
  }
  fclose(reference);
  printf("%s: %d steps, at most %d elements, %d in place, %zu styles computed\n",
         record ? "from scratch" : "reused", steps, most, in_place, computed);
  printf("%zu flex rows laid out\n", rows);
  assert(record || in_place > steps / 20);
  zx_ui_close();
  zx_dispose(&r);
  free(bytes);
  return 0;
}
