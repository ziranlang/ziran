#include "../../src/zx/ui/internal.h"
#include "../../src/platform/gpu/internal.h"
#include "../../src/ui/tree.h"
#include "../../src/accessibility.h"
#include "../../src/ui/css/motion.h"
#include "../../src/ui/glide.h"
#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Node *node(const char *id) {
  int index = ui_node_find(zx_ui.bundle, id);
  assert(index >= 0);
  return &zx_ui.bundle->node[index];
}

/* Compare every retained ID against a new measurement without marking any
 * entry in the live cache as a render dependency. */
static void check_bounds(void) {
  UiBounds fresh = {0};
  UiBounds *live = &zx_ui.measurements;
  assert(!live->scroll);
  ui_bounds_commit(&fresh, zx_ui.bundle, 0);
  assert(fresh.count);
  for (size_t i = 0; i < fresh.count; i++) {
    UiMeasurement *expected = &fresh.items[i];
    size_t j = 0;
    while (j < live->count && strcmp(live->items[j].id, expected->id)) {
      j++;
    }
    assert(j < live->count && live->items[j].found);
    UiMeasurement *item = &live->items[j];
    assert(!memcmp(&item->box, &expected->box, sizeof item->box));
    assert(!memcmp(&item->details, &expected->details, sizeof item->details));
  }
  ui_bounds_dispose(&fresh);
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
  AppClip seen = {t->x, t->y, 200, (int)t->size};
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

static GpuScene *capture_frame(void) {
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
  return frame;
}

/* Count body labels that the GPU capture draws inside their clips. */
static int captured_body_labels(void) {
  gpu_scene_destroy(capture_frame());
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

/* A finger drags a box by one pixel and lets go of it at SPEED. Returns how long the
 * box glides, in ms, and lets it rest. */
static double let_go(const char *id, double speed) {
  const Node *n = node(id);
  zx_ui_pointer_down(n->x + 10, n->y + 40, "touch");
  zx_ui_pan(0, speed < 0 ? -1 : 1);
  double start = zx_frame_clock();
  zx_ui_pan_end(0, speed, 50, 1);
  zx_ui_pointer_up(n->x + 10, n->y + 40, 0);
  double time = start, moved = start;
  while (zx_ui_panning()) {
    assert(zx_ui_frame_delay(100) == 0);
    if (zx_ui_frame(time += 16) != ZX_UI_UNCHANGED) {
      moved = time;
    }
    assert(time < start + 10000);
  }
  return moved - start;
}

/* Contents at their end show light: while a finger pulls on, and when a glide runs into
 * the end. Nothing is laid out for it. */
static void glow_checks(void) {
  const AppGlow *light = zx_ui.bundle->scene.glow;
  const Node *n = node("list");
  ScrollBox *list = n->scroll;
  list->y = 0;
  zx_ui_update();
  let_go("list", 0);
  zx_ui_pointer_down(n->x + n->w / 4, n->y + 40, "touch");
  zx_ui_pan(0, -30);
  zx_ui_pan(0, -30);
  assert(!light[0].color && !light[1].color);
  zx_ui_edge_glow(2);
  unsigned long updates = zx_ui_update_count();
  double time = zx_frame_clock();
  for (int i = 0; i < 8; i++) {
    zx_ui_pan(0, -10);
    assert(zx_ui_frame_delay(100) == 0 && zx_ui_frame(time += 16) == ZX_UI_PIXELS);
  }
  assert(zx_ui_update_count() == updates && list->y == 0);
  assert((light[0].color & 0xffffff) == 0xf5f5f5 && light[0].color >> 24);
  assert(light[0].side == 0 && !light[1].color);
  assert(zx_ui_edge_active("list") && !zx_ui_edge_active("mirrored"));
  assert(light[0].reach > 0 && light[0].reach < 1 && light[0].shift < 0);
  float reach = light[0].reach;
  zx_ui_pan_end(0, 0, 50, 2);
  zx_ui_pointer_up(n->x + n->w / 4, n->y + 40, 0);
  assert(zx_ui_frame(time += 300) == ZX_UI_PIXELS && light[0].reach < reach);
  while (zx_ui_panning() && time < zx_frame_clock() + 5000) {
    zx_ui_frame(time += 16);
  }
  assert(!light[0].color && !zx_ui_panning());
  assert(!zx_ui_edge_active("list"));

  list->y = list->max_y - 20;
  zx_ui_update();
  n = node("list");
  zx_ui_pointer_down(n->x + 10, n->y + 40, "touch");
  zx_ui_pan(0, 1);
  zx_ui_pan_end(0, 5000, 50, 1);
  int seen = 0;
  for (time = zx_frame_clock(); zx_ui_panning(); time += 16) {
    zx_ui_frame(time);
    seen |= light[1].color && light[1].side == 2;
    assert(!light[0].color);
  }
  assert(seen && !light[1].color && list->y == list->max_y);
  zx_ui_edge_glow(0);
  zx_ui_pointer_up(n->x + 10, n->y + 40, 0);
}

static double settle(double time) {
  double end = time + 5000;
  while (zx_ui_panning() && time < end) {
    zx_ui_frame(time += 16);
  }
  assert(!zx_ui_panning() && !zx_ui.bundle->scene.stretch.amount);
  return time;
}

/* As on Android since 12: contents stretch at their end instead, a finger that comes
 * back takes that away first, and a touch holds it. */
static void stretch_checks(void) {
  const AppStretch *stretch = &zx_ui.bundle->scene.stretch;
  const Node *n = node("list");
  ScrollBox *list = n->scroll;
  list->y = 0;
  zx_ui_update();
  let_go("list", 0);
  int x = n->x + n->w / 4, y = n->y + 40;
  zx_ui_edge_glow(2);
  zx_ui_edge_stretch(1);
  zx_ui_pointer_down(x, y, "touch");
  double time = zx_frame_clock();
  for (int i = 0; i < 4; i++) {
    zx_ui_pan(0, -10);
    assert(zx_ui_frame(time += 16) == ZX_UI_PIXELS);
  }
  assert(zx_ui_edge_active("list") && !zx_ui_edge_active("inner"));
  float most = stretch->amount;
  assert(most > 0.005f && most < 0.032f && stretch->down &&
         stretch->from < stretch->to);
  assert(stretch->box.x == n->x && stretch->box.h == n->h && list->y == 0);
  assert(!zx_ui.bundle->scene.glow[0].color);
  /* Held still, it stays and nothing is drawn. */
  assert(zx_ui_frame(time += 500) == ZX_UI_UNCHANGED && stretch->amount == most);
  zx_ui_pan(0, 15);
  zx_ui_frame(time += 16);
  assert(list->y == 0 && stretch->amount > 0 && stretch->amount < most);
  zx_ui_pan(0, 40);
  zx_ui_frame(time += 16);
  assert(list->y == 15 && !stretch->amount);
  zx_ui_pan(0, -45);
  zx_ui_pan(0, -20);
  zx_ui_pan_end(0, 0, 50, 2);
  zx_ui_pointer_up(x, y, 0);
  /* Letting go looks at the real clock, which TIME ran ahead of. */
  time = zx_frame_clock();
  zx_ui_frame(time += 16);
  zx_ui_frame(time += 16);
  float before = stretch->amount;
  assert(before > 0 && list->y == 0);
  assert(zx_ui_pan_touch(x, y));
  zx_ui_frame(time += 100);
  assert(stretch->amount == before);
  zx_ui_pan_end(0, 0, 50, 2);
  time = settle(zx_frame_clock());

  /* Thrown on at the end it stretches farther first; thrown back it moves on. */
  zx_ui_pointer_down(x, y, "touch");
  zx_ui_pan(0, -20);
  zx_ui_frame(time += 16);
  before = stretch->amount;
  zx_ui_pan_end(0, -2000, 50, 2);
  zx_ui_pointer_up(x, y, 0);
  time = zx_frame_clock();
  zx_ui_frame(time += 16);
  assert(stretch->amount > before && list->y == 0);
  time = settle(time);
  zx_ui_pointer_down(x, y, "touch");
  zx_ui_pan(0, -10);
  zx_ui_pan_end(0, 1500, 50, 2);
  zx_ui_pointer_up(x, y, 0);
  time = zx_frame_clock();
  time = settle(time);
  assert(list->y > 50);

  /* A glide into the end. */
  list->y = list->max_y - 20;
  zx_ui_update();
  zx_ui_pointer_down(x, y, "touch");
  zx_ui_pan(0, 1);
  zx_ui_pan_end(0, 5000, 50, 1);
  zx_ui_pointer_up(x, y, 0);
  float least = 0;
  for (time = zx_frame_clock(); zx_ui_panning(); time += 16) {
    zx_ui_frame(time);
    least = fminf(least, stretch->amount);
    assert(stretch->amount <= 0);
  }
  assert(least < -0.02f && !stretch->amount && list->y == list->max_y);

  /* A phone without animations shows none. */
  zx_ui_motion_scale(0);
  zx_ui_pointer_down(x, y, "touch");
  zx_ui_pan(0, 10);
  zx_ui_frame(time += 16);
  assert(!stretch->amount);
  zx_ui_pan_end(0, 0, 50, 1);
  zx_ui_pointer_up(x, y, 0);
  zx_ui_motion_scale(1);
  settle(time);
  zx_ui_edge_stretch(0);
  zx_ui_edge_glow(0);
}

static unsigned scrollable(const char *id) {
  assert(a11y_build(zx_ui.bundle) >= 0);
  int source = ui_node_find(zx_ui.bundle, id);
  for (int i = 0; i < a11y_count(); i++) {
    if (a11y_node(i)->source == source) {
      return a11y_node(i)->flags &
             (A11Y_SCROLL_BACK | A11Y_SCROLL_ON | A11Y_SCROLL_DOWN);
    }
  }
  assert(!"not in the tree");
  return 0;
}

/* A screen reader finds what scrolls and turns it by one view. */
static void reader_checks(void) {
  ScrollBox *list = node("list")->scroll;
  int index = ui_node_find(zx_ui.bundle, "list");
  list->y = 0;
  zx_ui_update();
  assert(scrollable("list") == (A11Y_SCROLL_ON | A11Y_SCROLL_DOWN));
  assert(!scrollable("locked") && !scrollable("first"));
  assert(!zx_ui_scroll_view(index, -1) && zx_ui_scroll_view(index, 1));
  double time = zx_frame_clock();
  while (zx_ui_panning() && time < zx_frame_clock() + 5000) {
    zx_ui_frame(time += 16);
  }
  assert(list->y == 100);
  assert(scrollable("list") == (A11Y_SCROLL_BACK | A11Y_SCROLL_ON | A11Y_SCROLL_DOWN));
  list->y = list->max_y;
  zx_ui_update();
  assert(scrollable("list") == (A11Y_SCROLL_BACK | A11Y_SCROLL_DOWN));
}

/* A bar tells the place of a list while it moves, stays for 400 ms and fades. */
static void bar_checks(void) {
  const App *scene = &zx_ui.bundle->scene;
  assert(!scene->nbar);
  zx_ui_scrollbars(1, 0);
  const Node *n = node("list");
  ScrollBox *list = n->scroll;
  list->y = 0;
  zx_ui_update();
  assert(scene->nbar >= 6);
  double time = zx_frame_clock() + 3000;
  assert(zx_ui_frame(time) == ZX_UI_UNCHANGED);
  zx_ui_redraw();
  assert(!scene->nbar);

  /* The next times are earlier than that. */
  for (ScrollBox *box = zx_ui.scrolling.first; box; box = box->next) {
    box->bar_until = 0;
  }
  let_go("list", 1000);
  assert(scene->nbar == 1);
  const AppScrollbar *bar = scene->bar;
  float length = 100.f * 100 / (100 + list->max_y), start = bar->y - n->y;
  assert(bar->w == 4 && bar->x == n->x + n->w - 4 && bar->h == fmaxf(length, 8));
  assert(fabsf(start - (100 - bar->h) * list->y / list->max_y) < 0.01f);
  assert(bar->from == list->content.from.paint && bar->after == list->content.to.paint);
  assert(!bar->travel[0] &&
         fabsf(bar->travel[1] * list->max_y - (100 - bar->h)) < .01f);
  assert((bar->color & 0xffffff) == 0);

  unsigned long updates = zx_ui_update_count(), full = bar->color;
  time = list->bar_until;
  assert(bar->fade_from == time && bar->fade_to == time + 250);
  assert(zx_ui_frame(time - 1) == ZX_UI_UNCHANGED);
  assert(zx_ui_frame(time + 125) == ZX_UI_UNCHANGED);
  zx_ui_redraw();
  assert(scene->nbar == 1 && bar->color == full && bar->fade_from == time);
  assert(zx_ui_frame(time + 251) == ZX_UI_UNCHANGED);
  zx_ui_redraw();
  assert(!scene->nbar);
  assert(zx_ui_update_count() == updates);

  /* It stays while a finger pulls at the end, where nothing moves. */
  list->y = 0;
  zx_ui_update();
  for (ScrollBox *box = zx_ui.scrolling.first; box; box = box->next) {
    box->bar_until = 0;
  }
  zx_ui_edge_glow(1);
  n = node("list");
  zx_ui_pointer_down(n->x + 10, n->y + 40, "touch");
  zx_ui_pan(0, -10);
  zx_ui_pan(0, -10);
  assert(!list->y && list->bar_until > 0);
  assert(zx_ui_frame(zx_frame_clock()) == ZX_UI_PIXELS && scene->nbar == 1);
  zx_ui_pan_end(0, 0, 50, 1);
  zx_ui_pointer_up(n->x + 10, n->y + 40, 0);
  zx_ui_edge_glow(0);
  zx_ui_scrollbars(0, 0);
}

/* A detached row kept for focus cannot extend the continuous painted range. */
static void window_checks(void) {
  zx_ui_pan_reset();
  ScrollBox *box = node("windowed")->scroll;
  box->y = 450;
  zx_ui_update();
  assert(box->ready_from == 300 && box->ready_to == 600 && box->max_y == 1440);
  assert(!zx_ui_scroll_first(box, 1, 601) && !zx_ui_scroll_first(box, 1, 299));
  assert(box->y == 450 && box->layout_y == 450);
  for (int direction = -1; direction <= 1; direction += 2) {
    const Node *n = node("windowed");
    int x = n->x + 10, y = n->y + 40;
    zx_ui_pointer_down(x, y, "touch");
    zx_ui_pan_finger(7, x, y);
    int index = (int)(n - zx_ui.bundle->node);
    assert(zx_ui.pointer.state[index] & CSS_ACTIVE);
    zx_ui_pan(0, direction);
    /* A layout or refill during a drag must not press the moving rows again. */
    zx_ui_update_frame(zx_frame_clock(), 0);
    assert(!(zx_ui.pointer.state[index] & (CSS_HOVER | CSS_ACTIVE)));
    zx_ui_update();
    assert(!(zx_ui.pointer.state[index] & (CSS_HOVER | CSS_ACTIVE)));
    const AppSlide *slide;
    assert(zx_ui_pan_ahead(&slide) == 1);
    assert(slide->follow.least == 300 && slide->follow.most == 600);
    zx_ui.scene_time = zx_frame_clock();
    zx_ui_pan_seen(zx_ui.scene_time);
    unsigned long updates = zx_ui_update_count();
    zx_ui_pan_end(0, direction * 8000, 50, 1);
    /* The glide callback rebuilt the rows before the first animation tick. */
    assert(zx_ui_update_count() > updates);
    const AppAhead *ahead = zx_ui.bundle->scene.ahead;
    assert(ahead && ahead->slides == 1 && ahead->slide->follow.gesture == 7);
    zx_ui_update_frame(zx_frame_clock(), 0);
    assert(!(zx_ui.pointer.state[index] & (CSS_HOVER | CSS_ACTIVE)));
    zx_ui_pointer_up(x, y, 0);
    assert(zx_ui_pan_ahead(&slide) == 1);
    assert(!slide->follow.gesture);
    int end = box->y - (int)slide->pose[slide->count - 1].transform[5];
    assert(end == (direction < 0 ? 300 : 600));
    zx_ui_pan_reset();
  }
}

/* A busy UI can publish a glide several hundred milliseconds after its
 * frame time. The next second of motion should still be available. */
static void delayed_glide_check(void) {
  zx_ui_pan_reset();
  ScrollBox *list = node("list")->scroll;
  list->y = 0;
  zx_ui_update();
  const Node *n = node("list");
  int x = n->x + 10, y = n->y + 40;
  zx_ui_pointer_down(x, y, "touch");
  zx_ui_pan_finger(9, x, y);
  zx_ui_pan(0, 1);
  double released = zx_frame_clock() - 600;
  zx_ui_pan_seen(released);
  int origin = list->y;
  zx_ui_pan_end(0, 4000, 50, 1);
  zx_ui_pointer_up(x, y, 0);
  zx_ui_frame(released + 100);
  const AppSlide *slide;
  assert(zx_ui_pan_ahead(&slide) == 1);
  const AppPose *poses = slide->pose;
  assert(poses[0].time == released + 100 && poses[0].transform[5] == 0);
  double sample = poses[0].time + 1250;
  assert(poses[slide->count - 1].time >= sample);
  Glide expected;
  ui_glide_start(&expected, released, 1, GLIDE_FRICTION, origin, 4000, INT_MIN, INT_MAX,
                 0);
  assert(ui_glide_move(&expected, sample));
  AppPose at = app_motion_at(poses, slide->count, sample);
  assert(list->y - lroundf(at.transform[5]) == expected.place);
  zx_ui_pan_reset();
}

/* A 720px surface at 1.75px per point rounds to 411 points. A new capture
 * must not reinterpret the absolute pixel origin of an existing curve. */
static void glide_density_check(void) {
  zx_ui_pan_reset();
  ScrollBox *list = node("list")->scroll;
  list->y = 5000;
  zx_ui_update();
  const Node *n = node("list");
  int x = n->x + 10, y = n->y + 40;
  zx_ui_pan_density(1.75f);
  zx_ui_pointer_down(x, y, "touch");
  zx_ui_pan_finger(10, x, y);
  zx_ui_pan(0, 1);
  double released = zx_ui.scene_time;
  zx_ui_pan_seen(released);
  int origin = list->y;
  zx_ui_pan_end(0, 720, 50, 1.75);
  zx_ui_pointer_up(x, y, 0);
  zx_ui_pan_density(720.0f / 411);
  const AppSlide *slide;
  assert(zx_ui_pan_ahead(&slide) == 1);
  Glide expected;
  ui_glide_start(&expected, released, 1.75f, GLIDE_FRICTION, (int)lround(origin * 1.75),
                 720, INT_MIN, INT_MAX, 0);
  double time = slide->pose[1].time;
  assert(ui_glide_move(&expected, time));
  int position = (int)lround(expected.place / 1.75);
  assert(origin - lroundf(slide->pose[1].transform[5]) == position);
  zx_ui_frame(time);
  assert(list->y == position);
  zx_ui_pan_reset();
  zx_ui_pan_density(1);
}

static int caught_at(GpuScene *frame, double time) {
  GpuHold hold = {0};
  gpu_hold_add(&hold, APP_GLIDE_OWNER, time);
  gpu_scene_move(frame, time + 16, &hold);
  for (size_t i = 0; i < frame->motion_count; i++) {
    const GpuMotion *m = &frame->motions[i];
    if (m->axis == 5) {
      return m->offset - (int)lroundf(m->now.transform[5]);
    }
  }
  abort();
}

/* A press can catch two captures of the same glide while the UI handles it.
 * The second capture must not move the list under a stationary finger. */
static void catch_glide_check(void) {
  zx_ui_pan_reset();
  ScrollBox *list = node("list")->scroll;
  list->y = 5000;
  zx_ui_update();
  const Node *n = node("list");
  int x = n->x + 10, y = n->y + 40;
  zx_ui_pointer_down(x, y, "touch");
  zx_ui_pan_finger(11, x, y);
  zx_ui_pan(0, 1);
  double released = floor(zx_frame_clock());
  zx_ui_pan_seen(released);
  int origin = list->y;
  zx_ui_pan_end(0, 1200, 50, 1.75);
  zx_ui_pointer_up(x, y, 0);
  zx_ui_frame(released + 17);
  GpuScene *first = capture_frame();
  zx_ui_frame(released + 39);
  GpuScene *second = capture_frame();
  Glide expected;
  ui_glide_start(&expected, released, 1.75f, GLIDE_FRICTION, (int)lround(origin * 1.75),
                 1200, INT_MIN, INT_MAX, 0);
  for (int ms = 40; ms < 240; ms++) {
    double time = released + ms;
    assert(ui_glide_move(&expected, time));
    int a = caught_at(first, time), b = caught_at(second, time);
    assert(a == b && a == (int)lround(expected.place / 1.75));
  }
  gpu_scene_destroy(first);
  gpu_scene_destroy(second);
  zx_ui_pan_reset();
}

static void glide_checks(void) {
  /* android.widget.OverScroller at 160 pixels an inch: 2,000 pixels a second go
   * 647 pixels in 924 ms, 4,000 go 2,156 in 1,540. */
  ScrollBox *list = node("list")->scroll;
  /* Repeated pan input at the leading edge has no layout or paint cost. */
  zx_ui.pointer.valid = 1;
  zx_ui.pointer.x = node("list")->x + 10;
  zx_ui.pointer.y = node("list")->y + 10;
  unsigned long before = zx_ui_update_count();
  for (int run = 0; run < 5; run++) {
    double start = zx_frame_clock();
    for (int i = 0; i < 5000; i++) {
      assert(!zx_ui_pan_by(0, -1, list));
    }
    printf("5000 pans over %d nodes: %.3f ms\n", zx_ui.bundle->nnode,
           zx_frame_clock() - start);
  }
  assert(!list->y && zx_ui_update_count() == before);
  zx_ui.pointer.valid = 0;
  double time = let_go("list", 2000);
  assert(list->y == 648 && time >= 800 && time < 940);
  assert(zx_ui_frame(zx_frame_clock() + 5000) == ZX_UI_UNCHANGED);
  time = let_go("list", 4000);
  assert(list->y == 649 + 2156 && time >= 1400 && time < 1560);
  /* The end of the contents ends it. */
  time = let_go("list", -6000);
  assert(list->y == 0 && time < 1000);

  /* A touch holds the contents and is no press; without a glide it is one. */
  const Node *n = node("list");
  zx_ui_pointer_down(n->x + 10, n->y + 40, "touch");
  double start = zx_frame_clock();
  zx_ui_pan(0, 1);
  zx_ui_pan_end(0, 3000, 50, 1);
  zx_ui_pointer_up(n->x + 10, n->y + 40, 0);
  zx_ui_frame(start + 100);
  int place = list->y;
  zx_ui_pan_finger(18, 20.5f, 80.5f);
  assert(place > 0 && zx_ui_pan_touch(n->x + 10, n->y + 40));
  const AppAhead *caught = zx_ui.bundle->scene.ahead;
  assert(caught && caught->slides == 1 && caught->slide->follow.gesture == 18);
  assert(caught->slide->follow.finger == 80.5f &&
         caught->slide->follow.offset == place);
  zx_ui_pan_end(0, 0, 50, 1);
  zx_ui_frame(start + 200);
  assert(list->y == place && !zx_ui_panning());
  assert(!zx_ui_pan_touch(n->x + 10, n->y + 40));
  zx_ui_scroll_delta(0, 15);
  assert(list->y == place + 15);

  /* So does a place that the program asks for. */
  zx_ui_pan(0, 1);
  zx_ui_pan_end(0, 3000, 50, 1);
  int top = 40;
  assert(zx_ui_scroll_element_to(zx_ui.runtime, "list", NULL, &top));
  zx_ui_frame(zx_frame_clock() + 200);
  assert(list->y == 40 && !zx_ui_panning());

  /* A new drag outside a scrollable area cannot borrow the last list. */
  n = node("locked");
  int fixed_x = n->x + 10, fixed_y = n->y + 10;
  zx_ui_pointer_down(fixed_x, fixed_y, "touch");
  zx_ui_pan(0, -10);
  zx_ui_pan(0, -10);
  zx_ui_pan_end(0, -2000, 50, 1);
  zx_ui_pointer_up(fixed_x, fixed_y + 20, 0);
  assert(list->y == 40 && !zx_ui_panning());

  /* Contents upside down follow the finger; their offset runs the other way. */
  ScrollBox *mirrored = node("mirrored")->scroll;
  mirrored->y = 3000;
  zx_ui_update();
  let_go("mirrored", 2000);
  assert(mirrored->y == 3000 - 648);
  check_bounds();

  /* The inner box takes the glide and keeps it; at its end the outer one gets it. */
  ScrollBox *inner = node("inner")->scroll, *outer = node("outer")->scroll;
  let_go("inner", 4000);
  assert(inner->y == inner->max_y && inner->y > 0 && outer->y == 0);
  let_go("inner", 2000);
  assert(outer->y == 648);
  outer->y = 0;
  zx_ui_update();

  /* An element that holds the finger gives it to the list only when it says so and the
   * list moves that way. */
  assert(inner->y == inner->max_y);
  /* Android can coalesce the first moves until the finger is already
   * outside the inner viewport. A yielded drag belongs to the pressed list. */
  n = node("yields");
  int press_x = n->x + 10, press_y = n->y + 150;
  assert(zx_ui_touch_down_on_frame(press_x, press_y));
  /* Moving within touch slop and then yielding changes no bindings. */
  unsigned long generation = zx_ui.runtime->jsx_generation;
  zx_ui_pointer_move(press_x, press_y + 2);
  assert(zx_ui.runtime->jsx_generation == generation);
  assert(zx_ui_pointer_yield(press_x, press_y + 100, 0, 10));
  assert(zx_ui.runtime->jsx_generation == generation);
  zx_ui_pan(0, -90);
  assert(inner->y == inner->max_y - 90 && outer->y == 0);
  zx_ui_pan_end(0, 0, 10, 1);
  zx_ui_pointer_up(press_x, press_y + 100, 0);
  inner->y = inner->max_y;
  zx_ui_update();

  n = node("yields");
  assert(zx_ui_pointer_down(n->x + 10, n->y + 150, "touch"));
  assert(!zx_ui_pointer_yield(n->x + 40, n->y + 150, 30, 0));
  assert(zx_ui_pointer_yield(n->x + 10, n->y + 180, 0, 30));
  assert(!zx_ui.pointer.capture && !zx_ui_pointer_yield(n->x + 10, n->y + 180, 0, 30));
  zx_ui_scroll_delta(0, -300);
  assert(inner->y < inner->max_y);
  zx_ui_pointer_up(n->x + 10, n->y + 180, 0);
  inner->y = 0;
  zx_ui_update();
  n = node("keeps");
  assert(zx_ui_pointer_down(n->x + 10, n->y + 10, "touch"));
  assert(!zx_ui_pointer_yield(n->x + 10, n->y + 40, 0, 30));
  zx_ui_pointer_up(n->x + 10, n->y + 40, 0);

  /* A responder around a list captures presses between its buttons. The
   * pressed row is scrollable even though the responder itself is not. */
  n = node("wrapped");
  int x = n->x + 10, y = n->y + 40;
  assert(zx_ui_touch_down_on_frame(x, y));
  assert(zx_ui.pointer.capture && !strcmp(zx_ui.pointer.capture, "wrapper"));
  assert(!zx_ui_pointer_yield(x + 30, y, 30, 0));
  assert(zx_ui_pointer_yield(x, y - 20, 0, -20));
  zx_ui_pan(0, 20);
  assert(node("wrapped")->scroll->y == 20);
  zx_ui_pan_end(0, 0, 10, 1);
  zx_ui_pointer_up(x, y - 20, 0);
  /* A press in the wrapper below the list must stay outside it. */
  assert(zx_ui_touch_down_on_frame(x, y + 30));
  assert(!zx_ui_pointer_yield(x, y, 0, -30));
  zx_ui_pointer_up(x, y, 0);

  /* A swipe that starts on a slider scrolls the list and leaves the value. Sideways, or
   * with a tap, the finger moves the slider. */
  n = node("range");
  x = n->x + 150, y = n->y + 20;
  assert(zx_ui_touch_down_on_frame(x, y));
  zx_ui_pointer_move(x + 3, y - 6);
  assert(node("range")->range->value == 20);
  assert(zx_ui_pointer_yield(x + 3, y - 12, 3, -12));
  zx_ui_pan(0, 20);
  assert(node("settings")->scroll->y == 20 && node("range")->range->value == 20);
  zx_ui_pan_end(0, 0, 10, 1);
  zx_ui_pointer_up(x, y - 32, 0);
  assert(node("range")->range->value == 20);
  node("settings")->scroll->y = 0;
  zx_ui_update();
  assert(zx_ui_touch_down_on_frame(x, y));
  assert(!zx_ui_pointer_yield(x - 12, y - 3, -12, -3));
  zx_ui_pointer_move(x - 50, y - 3);
  assert(node("range")->range->value == 48);
  assert(!zx_ui_pointer_yield(x - 50, y - 90, 0, -90));
  zx_ui_pointer_up(x - 50, y - 90, 0);
  assert(node("range")->range->value == 48 && node("settings")->scroll->y == 0);
  assert(zx_ui_touch_down_on_frame(x, y));
  zx_ui_pointer_up(x, y, 0);
  assert(node("range")->range->value > 70);
  assert(zx_ui_pointer_down(x - 50, y, "mouse"));
  assert(node("range")->range->value == 48);
  zx_ui_pointer_up(x - 50, y, 0);

  glow_checks();
  stretch_checks();
  /* Pages turn by one in a quarter of a second; a slow lift goes back to the nearest.
   */
  ScrollBox *pages = node("pages")->scroll, *snaps = node("snaps")->scroll;
  puts("page");
  time = let_go("pages", 1000);
  assert(pages->y == 100 && time >= 240 && time <= 272);
  puts("back");
  let_go("pages", 0);
  assert(pages->y == 100);
  zx_ui_motion_scale(0);
  time = let_go("pages", 1000);
  assert(pages->y == 200 && time <= 16);
  zx_ui_motion_scale(1);
  puts("snap");
  let_go("snaps", 1000);
  assert(snaps->y == 210);
  fflush(stdout);
  let_go("snaps", -1000);
  assert(snaps->y == 0);

  /* Locked contents stay; contents that yield leave the finger to those around. */
  let_go("locked", 1000);
  assert(!node("locked")->scroll->y);
  let_go("yielding", 100);
  assert(!node("yielding")->scroll->y && node("around")->scroll->y > 0);

  /* The scene moves; nothing is laid out again for it. */
  unsigned long updates = zx_ui_update_count();
  let_go("list", 1000);
  assert(zx_ui_update_count() - updates <= 2);
  reader_checks();
  bar_checks();
  window_checks();
  delayed_glide_check();
  glide_density_check();
  catch_glide_check();
}

/* Speed in display pixels a second at which plain contents glide by WAY of them. */
static int speed_for(double way) {
  int least = 50, most = 30000;
  while (least < most) {
    int speed = (least + most) / 2;
    if (ui_glide_end(1.75, GLIDE_FRICTION, 0, speed, 0, INT_MAX, 0) < way) {
      least = speed + 1;
    } else {
      most = speed;
    }
  }
  return least;
}

/* glide/stock.txt has what stock React Native did on a phone of 1.75 pixels a point:
 * the view, how long the finger took for 300 points, where it let go, where the
 * contents came to rest and after how many milliseconds they last moved. */
static void stock_checks(const char *file) {
  enum { SWIPES = 5 };

  static const int swipes[SWIPES] = {1200, 600, 300, 120, 60};
  int speed[SWIPES] = {0}, count = 0, failed = 0, duration, moved;
  double from, to, furthest = 0, latest = 0;
  char name[16];
  FILE *in = fopen(file, "r");
  assert(in);
  /* That phone plays animations in half the time. Gliding is none. */
  zx_ui_motion_scale(0.5f);
  for (int pass = 0; pass < 2; pass++) {
    rewind(in);
    while (fscanf(in, "%15s %d %lf %lf %d", name, &duration, &from, &to, &moved) == 5) {
      int swipe = 0;
      while (swipe < SWIPES - 1 && swipes[swipe] != duration) {
        swipe++;
      }
      if (!pass) {
        if (!strcmp(name, "plain") && !speed[swipe]) {
          speed[swipe] = speed_for((to - from) * 1.75);
        }
        continue;
      }
      int across = !strcmp(name, "across");
      const Node *n = node(strcmp(name, "nested") ? name : "plain");
      ScrollBox *box = n->scroll;
      *(across ? &box->x : &box->y) = (int)lround(from) - 1;
      zx_ui_update();
      double start = zx_frame_clock(), time = start, last = start;
      zx_ui_pointer_down(n->x + 10, n->y + 40, "touch");
      zx_ui_pan(across, !across);
      zx_ui_pan_end(across ? speed[swipe] : 0, across ? 0 : speed[swipe], 87, 1.75);
      zx_ui_pointer_up(n->x + 10, n->y + 40, 0);
      int at = across ? box->x : box->y;
      while (zx_ui_panning() && time < start + 10000) {
        zx_ui_frame(time += 16);
        int now = across ? box->x : box->y;
        last = now == at ? last : time;
        at = now;
      }
      double off = fabs(at - to), late = fabs(last - start - moved);
      /* Two points or 2 % of the way, and six pictures. */
      int good = off <= fmax(2, fabs(to - from) * 0.02) && late <= 100;
      if (!good) {
        printf("%s %d: from %g to %d in %g ms, stock to %g in %d\n", name, duration,
               from, at, last - start, to, moved);
      }
      furthest = fmax(furthest, off);
      latest = fmax(latest, late);
      failed += !good;
      count++;
    }
  }
  fclose(in);
  printf("Stock: %d swipes, at most %g points and %g ms apart, %d wrong\n", count,
         furthest, latest, failed);
  fflush(stdout);
  assert(count && !failed);
}

/* A step of the wheel that does not glide, at TIME. */
static void step(int pixels, double time) {
  zx_ui_wheel_turn(0, pixels, 0, time);
}

/* Steps of the wheel within one frame: every step reaches onWheel and moves the box at
 * once; onScroll and the picture come once, with the last place. Steps within 100 ms
 * of each other stay with the box the first one chose, as in Chromium, and the box
 * around it takes nothing until the wheel rests. */
static void wheel_checks(void) {
  zx_ui.pointer.valid = 1;
  zx_ui.pointer.x = 10;
  zx_ui.pointer.y = node("told")->y + 10;
  double time = zx_frame_clock() + 1000;
  zx_ui_frame(time);
  unsigned long updates = zx_ui_update_count();
  for (int i = 0; i < 12; i++) {
    step(48, time);
    assert(node("told")->scroll->y == (i < 10 ? 48 * (i + 1) : 500));
  }
  /* The wheel's own box is full after 500; the page has nothing to scroll. */
  assert(zx_ui_wheel_waits() && !zx_ui_frame_delay(100));
  assert(zx_ui_update_count() == updates);
  node("wheels 0 scrolls 0 at 0");
  assert(zx_ui_frame(time += 16) == ZX_UI_CHANGED);
  assert(zx_ui_update_count() == updates + 1);
  node("wheels 12 scrolls 1 at 500");
  assert(!zx_ui_wheel_waits() && zx_ui_frame(time += 16) == ZX_UI_UNCHANGED);

  /* There and back within a frame is no scroll at all. */
  updates = zx_ui_update_count();
  step(-48, time);
  step(48, time);
  assert(zx_ui_frame(time += 16) == ZX_UI_UNCHANGED);
  assert(zx_ui_update_count() == updates);

  /* Without handlers the picture only moves. The told box still holds the wheel: the
   * one under the pointer waits for the wheel to rest. */
  zx_ui.pointer.y = node("inside")->y + 10;
  step(48, time);
  assert(node("inside")->scroll->y == 0 && node("told")->scroll->y == 500);
  time += 200;
  for (int i = 0; i < 3; i++) {
    step(48, time);
  }
  assert(zx_ui_frame(time += 16) == ZX_UI_PIXELS);
  assert(zx_ui_update_count() == updates);
  /* The inner box ends at 150. What it cannot take is dropped while the steps keep
   * coming; the outer box takes the first step after a rest. */
  assert(node("inside")->scroll->y == 144 && node("outside")->scroll->y == 0);
  step(48, time += 50);
  step(48, time += 50);
  assert(node("inside")->scroll->y == 150 && node("outside")->scroll->y == 0);
  assert(zx_ui_frame(time += 16) == ZX_UI_PIXELS);
  step(48, time += 200);
  int inner = node("inside")->scroll->y, outer = node("outside")->scroll->y;
  assert(inner == 150 && outer == 48);
  unsigned long generation = zx_ui.runtime->jsx_generation;
  assert(zx_ui_frame(time += 16) != ZX_UI_UNCHANGED);
  assert(zx_ui.runtime->jsx_generation == generation);
  assert(node("inside")->scroll->layout_y == inner);
  assert(node("outside")->scroll->layout_y == outer);
  /* Back up, the outer box holds the wheel: the inner one, full, could not move that
   * way, and the pointer never chooses during a gesture. */
  step(-48, time);
  step(-48, time);
  assert(node("outside")->scroll->y == 0 && node("inside")->scroll->y == 150);
  zx_ui_frame(time += 16);
  /* After a rest, a step up goes to the inner box, which has room that way. */
  step(-48, time += 200);
  assert(node("inside")->scroll->y == 102 && node("outside")->scroll->y == 0);
  zx_ui_frame(time += 16);

  /* A step is shown before the next event that is not one. */
  step(-48, time += 200);
  assert(zx_ui_wheel_show() != ZX_UI_UNCHANGED && !zx_ui_wheel_waits());
  assert(zx_ui_wheel_show() == ZX_UI_UNCHANGED);
}

static const AppScrollbar *bar_of(const Node *n) {
  const App *scene = &zx_ui.bundle->scene;
  for (int i = 0; i < scene->nbar; i++) {
    const AppScrollbar *bar = &scene->bar[i];
    if (bar->track.x >= n->x && bar->track.x < n->x + n->w && bar->track.y == n->y) {
      return bar;
    }
  }
  return NULL;
}

/* Chrome's bars on the desktop: a track of 15 pixels in the padding, which the contents
 * make room for (a box of automatic height grows by it; a fixed element overflows no
 * box), a thumb as long as the part that shows, thin ones and colored ones, none for
 * scrollbar-width: none or overflow: hidden. A press on the track moves a page of 7/8
 * of the box, and the thumb follows the pointer that holds it. */
static void desk_bar_checks(void) {
  zx_ui_scrollbars(ZX_UI_DESK_BARS, 0);
  double time = zx_frame_clock();
  zx_ui_redraw();
  zx_ui_frame(time += 16);
  zx_ui_redraw();
  const Node *plain = node("plain"), *thin = node("thin");
  assert(node("plain child")->w == plain->w - 15);
  const AppScrollbar *bar = bar_of(plain), *other = bar_of(thin);
  assert(bar && other && zx_ui.bundle->scene.nbar == 4);
  /* A box with a sticky child does not slide, and its bar still comes after all of its
   * contents, the raised sticky one too, not under the boxes around it. */
  const Node *list = node("sticky");
  const AppScrollbar *above = bar_of(list);
  assert(above && !list->scroll->slides);
  const App *scene = &zx_ui.bundle->scene;
  int under = 0;
  for (int i = 0; i < scene->npaint; i++) {
    const AppPaint *paint = &scene->paint[i];
    unsigned long color =
        paint->kind == PaintRect ? scene->rect[paint->index].color : STYLE_TRANSPARENT;
    if (color == 0xffff00 || color == 0x00ff00 || color == 0x00ffff) {
      under += i < above->after;
    }
  }
  assert(under == 3 && above->after <= scene->npaint && above->from < 0);
  /* A row that scrolls across grows by its bar instead of scrolling down. */
  const Node *row = node("row");
  assert(row->h == 20 + 15 && row->scroll->max_x == 300 && !row->scroll->max_y);
  /* A fixed element stands on the window, and its box has nothing to scroll. */
  const ScrollBox *holds = node("holds fixed")->scroll;
  assert(!holds->max_x && !holds->max_y);
  ScrollBox *box = plain->scroll;
  assert(box->max_y == 400 && bar->track.x == plain->x + plain->w - 15 &&
         bar->track.w == 15 && bar->track.h == 100 && bar->track_color == 0xf1f1f1);
  assert(bar->w == 9 && bar->h == 20 && bar->x == bar->track.x + 3 &&
         bar->y == plain->y);
  assert(other->track.w == 10 && other->w == 6 && other->color == 0xff0000 &&
         other->track_color == 0x0000ff);

  int x = bar->track.x + 7;
  zx_ui_press(x, plain->y + 90, "mouse");
  zx_ui_pointer_up(x, plain->y + 90, 0);
  assert(box->y == 87);
  zx_ui_redraw();
  bar = bar_of(plain);
  assert(bar->y == plain->y + 17);
  zx_ui_press(x, plain->y + 22, "mouse");
  zx_ui_pointer_move(x, plain->y + 32);
  assert(box->y == 135);
  zx_ui_pointer_up(x, plain->y + 32, 0);
  zx_ui_pointer_move(x, plain->y + 60);
  assert(box->y == 135);
  zx_ui_press(x, plain->y + 32, "mouse");
  zx_ui_pointer_move(x, plain->y + 500);
  assert(box->y == box->max_y);
  zx_ui_pointer_move(x, plain->y - 500);
  assert(box->y == 0);
  zx_ui_pointer_up(x, plain->y - 500, 1);
}

/* Whether onWheel of the told box has heard of COUNT steps. */
static int wheels(int count) {
  char prefix[32];
  int length = snprintf(prefix, sizeof prefix, "wheels %d ", count);
  for (int i = 0; i < zx_ui.bundle->nnode; i++) {
    if (!strncmp(ui_node_id(&zx_ui.bundle->node[i]), prefix, (size_t)length)) {
      return 1;
    }
  }
  return 0;
}

/* A notch glides as in Chromium: onWheel hears of all of it at once, and the box under
 * the pointer follows an ease-in-out of 200 ms. A notch during the glide aims it
 * further without slowing it, and one away from the end that stopped it moves at once.
 */
static void notch_checks(void) {
  ScrollBox *box = node("told")->scroll;
  zx_ui.pointer.y = node("told")->y + 10;
  CssEasing ease = {.kind = CSS_EASE_BEZIER, .x1 = .42f, .x2 = .58f, .y2 = 1};
  /* Long after the last step of wheel_checks: its gesture has rested. */
  double start = zx_frame_clock() + 4000, time = start;
  assert(box->y == 500);
  zx_ui_wheel_turn(0, -100, 1, start);
  assert(box->y == 500 && zx_ui_wheel_glides() && !zx_ui_frame_delay(100));
  /* The pointer may leave the window; the glide stays with the box. */
  zx_ui.pointer.valid = 0;
  while (zx_ui_wheel_glides()) {
    zx_ui_frame(time += 16);
    double want = 500 - 100 * css_easing_value(&ease, fmin(1, (time - start) / 200), 0);
    assert(fabs(box->y - want) <= 1);
  }
  assert(box->y == 400 && time - start <= 216);
  zx_ui.pointer.valid = 1;
  zx_ui_frame(time += 16);
  assert(wheels(15));

  /* A second notch 50 ms in. */
  start = time += 100;
  zx_ui_wheel_turn(0, -100, 1, start);
  int last = box->y, step = 0;
  while (time < start + 48) {
    zx_ui_frame(time += 16);
    step = last - box->y;
    last = box->y;
  }
  zx_ui.pointer.y += 12; /* Still in the same box. */
  zx_ui_wheel_turn(0, -100, 1, start + 50);
  zx_ui_frame(time += 16);
  assert(last - box->y + 1 >= step && step > 0);
  while (zx_ui_wheel_glides()) {
    last = box->y;
    zx_ui_frame(time += 16);
    assert(box->y <= last);
  }
  assert(box->y == 200 && time <= start + 50 + 216);

  /* Four quick notches up from 200 run into the start; a notch down comes back. */
  start = time += 100;
  for (int i = 0; i < 4; i++) {
    zx_ui_wheel_turn(0, -100, 1, time);
    zx_ui_frame(time += 16);
  }
  while (box->y) {
    zx_ui_frame(time += 16);
    assert(zx_ui_wheel_glides() && time < start + 400);
  }
  zx_ui_frame(time += 16);
  assert(zx_ui_wheel_glides() && !box->y);
  zx_ui_wheel_turn(0, 100, 1, time);
  for (int i = 0; i < 3; i++) {
    zx_ui_frame(time += 16);
  }
  assert(box->y > 0);
  while (zx_ui_wheel_glides()) {
    zx_ui_frame(time += 16);
  }
  assert(box->y == 100);

  /* A step that does not glide moves at once and ends a glide. */
  zx_ui_wheel_turn(0, 100, 1, time);
  zx_ui_wheel_turn(0, 7, 0, time);
  assert(box->y == 107 && !zx_ui_wheel_glides());
  zx_ui_wheel_turn(0, -100, 0, time);
  assert(box->y == 7);

  /* A notch over another container within 100 ms of the last stays with the first
   * box, as in Chromium. */
  for (int elapsed = 0; elapsed <= 64; elapsed += 64) {
    int before = box->y, outside = node("outside")->scroll->y;
    zx_ui.pointer.y = node("told")->y + 10;
    zx_ui_wheel_turn(0, 100, 1, time);
    if (elapsed) {
      zx_ui_frame(time += elapsed);
      assert(box->y > before && box->y < before + 100);
    }
    zx_ui.pointer.y = node("outside")->y + 130;
    zx_ui_wheel_turn(0, 80, 1, time);
    zx_ui_frame(time += 300);
    assert(node("outside")->scroll->y == outside && box->y == before + 180);
  }
  /* A notch over another container after a rest moves it, and must not inherit the
   * unsent part of the first notch's glide, which ends where it was aimed. */
  int before = box->y, outside = node("outside")->scroll->y;
  zx_ui.pointer.y = node("told")->y + 10;
  zx_ui_wheel_turn(0, 100, 1, time);
  zx_ui_frame(time += 120);
  assert(box->y > before && box->y < before + 100 && zx_ui_wheel_glides());
  zx_ui.pointer.y = node("outside")->y + 130;
  zx_ui_wheel_turn(0, 80, 1, time);
  zx_ui_frame(time += 300);
  assert(node("outside")->scroll->y == outside + 80 && box->y == before + 100);

  /* A clock reset starts a new gesture, even inside the old 100 ms window. */
  before = box->y;
  outside = node("outside")->scroll->y;
  zx_ui.pointer.y = node("told")->y + 10;
  zx_ui_wheel_turn(0, -8, 0, time - 301);
  assert(box->y == before - 8 && node("outside")->scroll->y == outside);
  zx_ui_wheel_show();
  zx_ui_wheel_turn(0, -48, 1, time - 300);
  assert(zx_ui_wheel_glides());
  zx_ui_wheel_cancel();
  assert(!zx_ui_wheel_glides() && !zx_ui_wheel_waits());
  zx_ui.pointer.y = node("outside")->y + 130;
  zx_ui_wheel_turn(0, -4, 0, time - 299);
  assert(node("outside")->scroll->y == outside - 4 && box->y == before - 8);
  zx_ui_wheel_show();
}

static int hit_in(const char *id, int x, int y) {
  return ui_node_contains(zx_ui.bundle, ui_node_find(zx_ui.bundle, id),
                          ui_pointer_hit(zx_ui.bundle, x, y));
}

/* The rows of a round overflow clip take the pointer inside its corners. */
static void round_rows(void) {
  const Node *card = node("card"), *top = node("top"), *bottom = node("bottom");
  assert(card->shape_count && card->shape.kind == APP_SHAPE_ROUND);
  assert(card->shape.y == card->y && card->shape.x == card->x);
  assert(top->shape_count && !memcmp(&top->shape, &card->shape, sizeof top->shape));
  int middle = card->x + card->w / 2;
  assert(hit_in("top", middle, top->y + 30));
  assert(hit_in("bottom", middle, bottom->y + 30));
  assert(!hit_in("card", card->x, card->y));
}

/* Every paint of the contents keeps the corners that cut it: those of the card move
 * with it, and those of the frame around the scrollport stay. */
static void round_paints(void) {
  const App *scene = &zx_ui.bundle->scene;
  const LayoutContents *content = &node("scroll")->scroll->content;
  const AppShape *card = &node("card")->shape, *frame = &node("frame")->shape;
  int inner = 0, outer = 0, wrong = 0;
  for (int i = content->from.paint; i < content->to.paint; i++) {
    const AppPaint *paint = &scene->paint[i];
    int of_card = !memcmp(&paint->shape, card, sizeof *card);
    int of_frame = !memcmp(&paint->shape, frame, sizeof *frame);
    inner += paint->shape_count && of_card;
    outer += paint->shape_count && of_frame;
    wrong += !paint->shape_count || (!of_card && !of_frame);
  }
  if (!inner || !outer || wrong) {
    fprintf(stderr, "paints: %d in the card, %d in the frame, %d wrong\n", inner, outer,
            wrong);
    abort();
  }
}

/* The card sits in the second row of a grid, which measures it in the first. A
 * retained scroll moves its corners with it; the round frame around the
 * scrollport stays in place. */
static void round_checks(void) {
  round_rows();
  round_paints();
  int card_y = node("card")->y;
  unsigned long updates = zx_ui_update_count();
  assert(zx_ui_frame(100) == ZX_UI_PIXELS);
  assert(zx_ui_update_count() == updates);
  assert(node("scroll")->scroll->layout_y == 100);
  assert(node("card")->y == card_y - 100);
  round_rows();
  round_paints();
  const Node *frame = node("frame"), *below = node("below");
  assert(frame->shape_count && frame->shape.y == frame->y);
  assert(below->shape_count &&
         !memcmp(&below->shape, &frame->shape, sizeof below->shape));
  int last = frame->y + frame->h - 1;
  assert(hit_in("below", frame->x + frame->w / 2, last));
  assert(!hit_in("below", frame->x, last));

  /* A finger slides the contents within the same corners. */
  zx_ui_pointer_down(frame->x + 100, last - 20, "touch");
  zx_ui_pan_finger(18, 100.5f, 200.5f);
  zx_ui_pan(0, 10);
  zx_ui_update();
  const AppAhead *ahead = zx_ui.bundle->scene.ahead;
  assert(ahead && ahead->slides == 1);
  assert(!memcmp(&ahead->slide->shape, &node("frame")->shape, sizeof(AppShape)));
  zx_ui_pan_end(0, 0, 10, 1);
  zx_ui_pointer_up(frame->x + 100, last - 20, 0);
}

/* The paints of the contents keep the corners that cut them: the box's own stay on
 * the window, and those of the card move with it. */
static void corner_paints(const AppShape *port) {
  const App *scene = &zx_ui.bundle->scene;
  const LayoutContents *content = &node("scroll")->scroll->content;
  const AppShape *card = &node("card")->shape;
  int inner = 0, outer = 0, wrong = 0;
  for (int i = content->from.paint; i < content->to.paint; i++) {
    const AppPaint *paint = &scene->paint[i];
    int of_card = !memcmp(&paint->shape, card, sizeof *card);
    int of_port = !memcmp(&paint->shape, port, sizeof *port);
    inner += paint->shape_count && of_card;
    outer += paint->shape_count && of_port;
    wrong += !paint->shape_count || (!of_card && !of_port);
  }
  if (!inner || !outer || wrong) {
    fprintf(stderr, "paints: %d in the card, %d in the box, %d wrong\n", inner, outer,
            wrong);
    abort();
  }
}

/* A scroll box with round corners of its own keeps its retained scroll: a frame
 * moves the contents without a layout, within corners that stay in place. */
static void corners_checks(void) {
  const Node *scroll = node("scroll");
  ScrollBox *box = scroll->scroll;
  assert(box && box->retained == SCROLL_PAN);
  assert(box->shape.kind == APP_SHAPE_ROUND && box->shape.radius == 24);
  AppShape port = box->shape;
  corner_paints(&port);
  int card_y = node("card")->y, card_shape = node("card")->shape.y;
  unsigned long updates = zx_ui_update_count();
  assert(zx_ui_frame(100) == ZX_UI_PIXELS);
  assert(zx_ui_update_count() == updates);
  assert(box->layout_y == 100 && box->retained == SCROLL_PAN);
  assert(node("card")->y == card_y - 100 && node("card")->shape.y == card_shape - 100);
  assert(!memcmp(&box->shape, &port, sizeof port));
  corner_paints(&port);
  int last = port.y + port.h - 1;
  assert(hit_in("below", port.x + port.w / 2, last));
  assert(!hit_in("below", port.x, last));
}

/* Where the text that begins with WORDS is drawn. */
static int text_y(const char *words) {
  const App *scene = &zx_ui.bundle->scene;
  for (int i = 0; i < scene->npaint; i++) {
    const AppPaint *paint = &scene->paint[i];
    if (paint->kind == PaintText &&
        !strncmp(scene->text[paint->index].text, words, strlen(words))) {
      return (int)scene->text[paint->index].y;
    }
  }
  abort();
}

/* A frame that moves the contents of a box with sticky headers, without a rebuild.
 * Only one in which a header starts or stops sticking takes a layout. */
static void sticky_frame(double time, int layout) {
  unsigned long updates = zx_ui_update_count();
  assert(zx_ui_frame(time) == (layout ? ZX_UI_CHANGED : ZX_UI_PIXELS));
  assert(zx_ui_update_count() == updates);
  assert(node("scroll")->scroll->layout_y == (int)time);
}

/* Sticky headers keep the retained scroll of their box: a frame that moves the
 * contents places the stuck ones again, where a layout would, and the pointer finds
 * them there. Round corners of the box cut them and stay in place. */
static void sticky_checks(void) {
  ScrollBox *box = node("scroll")->scroll;
  assert(box && box->retained == SCROLL_PAN && box->sticks);
  int top = node("scroll")->y, a1 = node("a1")->y, b = node("b")->y, b1 = node("b1")->y;
  int a_text = text_y("A head") - top, b_text = text_y("B head") - b;
  int x = node("scroll")->x + 100;
  sticky_frame(10, 1);
  sticky_frame(40, 0);
  assert(node("a")->y == top && text_y("A head") == top + a_text);
  assert(node("a1")->y == a1 - 40 && node("b")->y == b - 40 &&
         node("b1")->y == b1 - 40);
  assert(text_y("B head") == b - 40 + b_text);
  sticky_frame(130, 0);
  assert(node("a")->y == top && text_y("A head") == top + a_text);
  assert(node("b")->y == b - 130 && node("b1")->y == b1 - 130);
  assert(hit_in("b", x, b - 130 + 15));
  sticky_frame(150, 1);
  sticky_frame(160, 0);
  assert(node("a")->y == top && node("b")->y == top && node("b1")->y == b1 - 160);
  assert(text_y("B head") == top + b_text);
  assert(box->retained == SCROLL_PAN);
  if (box->shape.kind == APP_SHAPE_ROUND) {
    assert(!memcmp(&node("b")->shape, &box->shape, sizeof box->shape));
    const LayoutContents *content = &box->content;
    for (int i = content->from.paint; i < content->to.paint; i++) {
      const AppPaint *paint = &zx_ui.bundle->scene.paint[i];
      assert(paint->shape_count &&
             !memcmp(&paint->shape, &box->shape, sizeof box->shape));
    }
    assert(!hit_in("b", box->shape.x, box->shape.y));
  }
}

/* The check mark of a checked box is a transform group, and the chip a fixed child
 * of the scroll box, painted after its contents: neither costs the box its retained
 * scroll. A frame moves the contents and the mark with them, in their own
 * coordinates, without a layout; the chip stands on the window. */
static void groups_checks(void) {
  const App *scene = &zx_ui.bundle->scene;
  ScrollBox *box = node("scroll")->scroll;
  assert(box && box->retained == SCROLL_PAN);
  int group = -1;
  for (int i = 0; i < scene->npaint && group < 0; i++) {
    if (app_transform_group(&scene->paint[i])) {
      group = i;
    }
  }
  assert(group >= 0 && scene->paint[group + 1].kind == PaintRect);
  const AppPaint *open = &scene->paint[group], *stroke = &scene->paint[group + 1];
  const AppRect *mark = &scene->rect[stroke->index];
  const float *m = open->transform;
  float mark_y = m[1] * mark->x + m[3] * mark->y + m[5];
  int check_y = node("check")->y, chip_y = node("chip")->y, chip_x = node("chip")->x;
  AppClip stroke_clip = stroke->clip;
  int stroke_clipped = stroke->clipped;
  assert(hit_in("chip", chip_x + 40, chip_y + 15));
  unsigned long updates = zx_ui_update_count();
  assert(zx_ui_frame(100) == ZX_UI_PIXELS);
  assert(zx_ui_update_count() == updates);
  assert(box->y == 100 && box->layout_y == 100);
  assert(node("check")->y == check_y - 100);
  assert(node("chip")->y == chip_y && node("chip")->x == chip_x);
  /* The group opens where it did and maps the mark 100 higher. */
  open = &scene->paint[group];
  stroke = &scene->paint[group + 1];
  assert(app_transform_group(open) && stroke->kind == PaintRect);
  assert(fabs(m[1] * mark->x + m[3] * mark->y + m[5] - (mark_y - 100)) < .01);
  assert(stroke->clipped == stroke_clipped);
  assert(!stroke_clipped ||
         (stroke->clip.y == stroke_clip.y - 100 && stroke->clip.x == stroke_clip.x &&
          stroke->clip.h == stroke_clip.h));
  /* The port clips the group as a whole, in the coordinates around it. */
  assert(open->clipped && open->clip.y >= node("scroll")->y &&
         open->clip.y + open->clip.h <= node("scroll")->y + node("scroll")->h);
  assert(hit_in("chip", chip_x + 40, chip_y + 15));
  assert(zx_ui_frame(100) == ZX_UI_UNCHANGED);
  assert(zx_ui_frame(0) == ZX_UI_PIXELS);
  assert(zx_ui_update_count() == updates && node("check")->y == check_y);
  assert(fabs(m[1] * mark->x + m[3] * mark->y + m[5] - mark_y) < .01);
}

static int fired;

static int input_after_first(void) {
  return fired == 1;
}

static double due_timer(ZxRuntime *r, int run) {
  (void)r;
  if (fired == 3) {
    return -1;
  }
  fired += run;
  return 0;
}

static void timer_input_checks(void) {
  double (*timers)(ZxRuntime *, int) = zx_ui_timers;
  int (*waiting)(void) = zx_ui_input_waiting;
  zx_ui_timers = due_timer;
  zx_ui_input_waiting = input_after_first;
  zx_ui_frame(816);
  assert(fired == 1);
  assert(zx_ui_frame_deadline_delay() == 0);
  zx_ui_input_waiting = NULL;
  zx_ui_frame(832);
  assert(fired == 3);
  zx_ui_input_waiting = waiting;
  zx_ui_timers = timers;
}

int main(int argc, char **argv) {
  const char *mode = argc == 3 ? argv[2] : "";
  assert(argc == 2 || !strcmp(mode, "dialog") || !strcmp(mode, "field") ||
         !strcmp(mode, "glide") || !strcmp(mode, "stock") || !strcmp(mode, "wheel") ||
         !strcmp(mode, "round") || !strcmp(mode, "bars") || !strcmp(mode, "groups") ||
         !strcmp(mode, "corners") || !strcmp(mode, "sticky"));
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
  if (!strcmp(mode, "glide") || !strcmp(mode, "stock")) {
    if (!strcmp(mode, "stock")) {
      stock_checks("tests/ui/glide/stock.txt");
    } else {
      glide_checks();
    }
    zx_ui_close();
    zx_dispose(&runtime);
    free(bytes);
    if (!strcmp(mode, "stock")) {
      return 0;
    }
    puts("Native gliding: Android's distances, limits, a touch, nested and mirrored");
    return 0;
  }
  if (!strcmp(mode, "wheel")) {
    wheel_checks();
    notch_checks();
    zx_ui_close();
    zx_dispose(&runtime);
    free(bytes);
    puts("Native wheel: every step moves at once, told and drawn once a frame; "
         "notches glide as in Chromium");
    return 0;
  }
  if (!strcmp(mode, "bars")) {
    desk_bar_checks();
    zx_ui_close();
    zx_dispose(&runtime);
    free(bytes);
    puts("Native desktop bars: Chrome's sizes and colors, room in the padding, pages "
         "and a held thumb");
    return 0;
  }
  if (!strcmp(mode, "groups")) {
    groups_checks();
    zx_ui_close();
    zx_dispose(&runtime);
    free(bytes);
    puts("Native scroll groups: a transform group and a fixed child keep the retained "
         "scroll");
    return 0;
  }
  if (!strcmp(mode, "round")) {
    round_checks();
    zx_ui_close();
    zx_dispose(&runtime);
    free(bytes);
    puts("Native round clips: grid rows and retained scrolls keep their corners");
    return 0;
  }
  if (!strcmp(mode, "corners")) {
    corners_checks();
    zx_ui_close();
    zx_dispose(&runtime);
    free(bytes);
    puts("Native round scroll box: its contents pan without a layout within its "
         "corners");
    return 0;
  }
  if (!strcmp(mode, "sticky")) {
    sticky_checks();
    zx_ui_close();
    zx_dispose(&runtime);
    free(bytes);
    puts(
        "Native sticky scroll: stuck headers stay in place as their box pans without a "
        "layout");
    return 0;
  }
  if (!strcmp(mode, "field")) {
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
  check_bounds();
  assert(ui_node_contains(zx_ui.bundle, ui_node_find(zx_ui.bundle, "second"),
                          ui_pointer_hit(zx_ui.bundle, 10, 10)));
  assert(zx_ui_frame(40) == ZX_UI_UNCHANGED);
  assert(zx_ui_frame(999) == ZX_UI_PIXELS);
  assert(box->y == box->max_y);
  check_bounds();
  assert(zx_ui_frame(600) == ZX_UI_PIXELS);
  assert(box->y == 0);
  assert(zx_ui_frame(700) == ZX_UI_UNCHANGED);
  zx_ui.pointer.valid = 1;
  zx_ui.pointer.x = 10;
  zx_ui.pointer.y = 10;
  /* A descendant wheel listener can still consume an already targeted pan. */
  assert(zx_ui_pan_by(0, 10, box) && !box->y);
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
  timer_input_checks();
  zx_ui_close();
  zx_dispose(&runtime);
  free(bytes);
  puts("Native scroll frames: retained geometry, hit testing, clamping, idle wheel, "
       "legacy booleans and independent scroll passed");
}
