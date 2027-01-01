#include "internal.h"
#include "../events.h"
#include "../../accessibility.h"
#include "../../platform/compat.h"
#include "../../ui/css/motion.h"
#include "../../ui/layout/internal.h"
#include "../../ui/tree.h"
#include <stdlib.h>
#include <limits.h>
#include <math.h>
#include <string.h>

static unsigned long update_count;

/* As for pointers, a handler that returns false changed nothing on the page. */
static int scroll_call(uint16_t handler, ZxValue payload) {
  ZxValue result =
      zx_event_call(zx_ui.runtime, zx_ui.events.heap->items[handler], payload);
  return result.type != ZX_BOOLEAN || zx_truth(result);
}

static void box_size(const ScrollBox *box, int *width, int *height) {
  const Node *node = &zx_ui.bundle->node[box->index];
  const Style *style = &zx_ui.bundle->style[node->style_id];
  int border = (style->flags & STYLE_BORDER) ? style->border : 0;
  *width = node->w - 2 * border;
  *height = node->h - 2 * border;
}

ZxValue zx_ui_scroll_payload(const ScrollBox *box) {
  int width, height;
  box_size(box, &width, &height);
  ZxValue payload = zx_scroll_event(zx_ui.runtime, ui_scroll_left(zx_ui.bundle, box),
                                    box->y, width, height, box->max_x, box->max_y);
  zx_ui_name_element(payload, "element", box->index);
  return payload;
}

/* Report only committed changes. ScrollBox survives keyed scene rebuilds, so
 * rendering the new window cannot recursively report the same position. */
static int publish_scroll(ScrollBox *box, int layout) {
  Node *node = &zx_ui.bundle->node[box->index];
  int moved = box->reported_x != box->x || box->reported_y != box->y;
  if (moved && zx_ui_scroll_silent(box, zx_frame_clock())) {
    moved = 0;
  }
  box->reported_x = box->x;
  box->reported_y = box->y;
  int notified = moved && zx_ui_notify_scroll(box->index);
  if (node->scroll_layout_event == EVENT_ENTRY) {
    box->observing = 0;
  }
  if ((!moved || node->scroll_event == EVENT_ENTRY) &&
      (!layout || node->scroll_layout_event == EVENT_ENTRY)) {
    return notified;
  }
  int width, height;
  box_size(box, &width, &height);
  int resized =
      layout && node->scroll_layout_event != EVENT_ENTRY &&
      (!box->observing || box->reported_w != width || box->reported_h != height);
  if (!resized && (!moved || node->scroll_event == EVENT_ENTRY)) {
    return notified;
  }
  ZxValue payload = zx_ui_scroll_payload(box);
  /* Both handlers get the same event. */
  ZxRoots roots = {zx_ui.runtime->roots, &payload, 1};
  zx_ui.runtime->roots = &roots;
  int used = notified;
  if (resized) {
    box->observing = 1;
    box->reported_w = width;
    box->reported_h = height;
    used |= scroll_call(node->scroll_layout_event, payload);
  }
  if (moved && node->scroll_event != EVENT_ENTRY) {
    used |= scroll_call(node->scroll_event, payload);
  }
  zx_ui.runtime->roots = roots.parent;
  return used;
}

/* Tells the elements around the one named ID, by the event slot at OFFSET. */
static int tell_around(const char *id, size_t offset) {
  int used = 0;
  for (int at = ui_node_find(zx_ui.bundle, id); at >= 0;
       at = zx_ui.bundle->node[at].parent) {
    int event = *(const int *)((const char *)&zx_ui.bundle->node[at] + offset);
    if (event != EVENT_ENTRY) {
      used |= zx_truth(zx_event_call(zx_ui.runtime, zx_ui.events.heap->items[event],
                                     zx_utf8(zx_ui.runtime, id)));
    }
  }
  return used;
}

/* The element whose surroundings heard last that it has the focus, and whether they
 * changed something when it left. */
static char *reported;
static int focus_used;

void zx_ui_focus_leaves(void) {
  char *before = reported;
  reported = NULL;
  if (before && zx_ui.bundle) {
    focus_used |= tell_around(before, offsetof(Node, blur_within_event));
  }
  free(before);
}

/* Tell the elements around the focused one that the focus came or went. A handler
 * returns true when the page must be built again. A finger only focuses fields. */
static int publish_focus(void) {
  const char *focus = zx_ui.dialogs.focus ? zx_ui.dialogs.focus : "";
  if (!zx_ui.html_input && !zx_ui.dialogs.keyboard && !zx_ui.focused_input &&
      zx_ui.pointer_type && !strcmp(zx_ui.pointer_type, "touch")) {
    focus = "";
  }
  if (strcmp(reported ? reported : "", focus)) {
    zx_ui_focus_leaves();
    if (*focus) {
      reported = strdup(focus);
      if (!reported) {
        zx_error("out of memory");
      }
      focus_used |= tell_around(focus, offsetof(Node, focus_within_event));
    }
  }
  int used = focus_used;
  focus_used = 0;
  return used;
}

/* Bound the later notification passes while measuring the page. Most trees
 * have no details elements and only a few layout listeners. */
typedef struct {
  int first, end;
} NotificationRange;

static void include_node(NotificationRange *range, int index) {
  if (!range->end) {
    range->first = index;
  }
  range->end = index + 1;
}

static void set_number(ZxValue packet, const char *name, double value) {
  zx_set(zx_ui.runtime, packet, zx_utf8(zx_ui.runtime, name), zx_number(value));
}

/* CONTEXT holds the lines so far, which the caller keeps alive. */
static void take_line(void *context, const LayoutTextLine *line) {
  ZxRuntime *r = zx_ui.runtime;
  ZxValue live[] = {
      zx_layout_event(r, line->x, (int)line->y, line->width, (int)line->height),
      zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  set_number(live[0], "y", line->y);
  set_number(live[0], "height", line->height);
  set_number(live[0], "ascent", line->ascent);
  set_number(live[0], "descent", line->descent);
  set_number(live[0], "size", line->size);
  set_number(live[0], "capital", line->capital);
  set_number(live[0], "small", line->small);
  char *text = strndup(line->text, line->length);
  if (!text) {
    zx_error("out of memory");
  }
  live[1] = zx_utf8(r, text);
  free(text);
  zx_set(r, live[0], zx_utf8(r, "text"), live[1]);
  zx_array_push(r, *(ZxValue *)context, live[0]);
  r->roots = roots.parent;
}

/* What the element at INDEX asks to hear with its place. */
static void add_detail(ZxValue place, int index) {
  const Node *node = &zx_ui.bundle->node[index];
  ZxRuntime *r = zx_ui.runtime;
  if (node->layout_detail == 'l') {
    ZxValue live[] = {place, zx_array(r, NULL, 0)};
    ZxRoots roots = {r->roots, live, 2};
    r->roots = &roots;
    layout_text_lines(zx_ui.bundle, index, take_line, &live[1]);
    zx_set(r, place, zx_utf8(r, "lines"), live[1]);
    r->roots = roots.parent;
  } else if (node->layout_detail == 'c') {
    ZxRoots roots = {r->roots, &place, 1};
    r->roots = &roots;
    const int focused = node == zx_ui_input_node();
    const char *value = zx_ui_node_string(node, SEM_VALUE);
    int width, height;
    layout_field_contents(zx_ui.bundle, index, value ? value : "", &width, &height);
    set_number(place, "contentWidth", width);
    set_number(place, "contentHeight", height);
    set_number(place, "scrollX", focused ? zx_ui.editor_scroll : 0);
    set_number(place, "scrollY", focused ? zx_ui.editor_scroll_y : 0);
    if (focused) {
      zx_ui.editor_told_x = zx_ui.editor_scroll;
      zx_ui.editor_told_y = zx_ui.editor_scroll_y;
    }
    r->roots = roots.parent;
  }
}

/* Tell the elements that ask where layout placed them, from the edge of their
 * parent. A handler returns true when it used a new place; then the page is built
 * again. A handler hears of every layout and compares places itself. */
static int publish_layout(NotificationRange range) {
  int used = 0;
#ifdef __ANDROID__
  /* The program starts before the window has its size, and is laid out again for it. */
  if (!zx_ui.viewport_w) {
    return 0;
  }
#endif
  for (int i = range.first; i < range.end; i++) {
    const Node *node = &zx_ui.bundle->node[i];
    if (node->layout_event == EVENT_ENTRY) {
      continue;
    }
    int x = node->x, y = node->y - node->stuck;
    if (node->parent >= 0) {
      const Node *parent = &zx_ui.bundle->node[node->parent];
      x -= parent->x -
           (parent->scroll ? parent->scroll->x - parent->scroll->begin_x : 0);
      y -= parent->y - (parent->scroll ? parent->scroll->y : 0);
    }
    ZxValue place = zx_layout_event(zx_ui.runtime, x, y, node->w, node->h);
    ZxRoots roots = {zx_ui.runtime->roots, &place, 1};
    zx_ui.runtime->roots = &roots;
    zx_ui_name_element(place, "element", i);
    add_detail(place, i);
    used |= zx_truth(zx_event_call(
        zx_ui.runtime, zx_ui.events.heap->items[node->layout_event], place));
    zx_ui.runtime->roots = roots.parent;
  }
  return used;
}

/* The place of the caret scrolls a field while it is painted, after the layout. */
static int publish_field_scroll(void) {
  const Node *node = zx_ui_input_node();
  if (!node || node->layout_detail != 'c' ||
      (zx_ui.editor_told_x == zx_ui.editor_scroll &&
       zx_ui.editor_told_y == zx_ui.editor_scroll_y)) {
    return 0;
  }
  const int index = (int)(node - zx_ui.bundle->node);
  return publish_layout((NotificationRange){index, index + 1});
}

/* Tell the details elements that opened or closed, also those that are open from the
 * start. One that opens comes before the one that it closes. As for scrolling, a
 * handler that returns false changed nothing. */
static int publish_toggle(NotificationRange range) {
  int used = 0;
  for (int opened = 1; opened >= 0; opened--) {
    for (int i = range.first; i < range.end; i++) {
      const Node *node = &zx_ui.bundle->node[i];
      const char *id = node->details ? zx_ui_node_string(node, SEM_ID) : NULL;
      if (!id || choice_unfolded(&zx_ui.choices, id) != opened) {
        continue;
      }
      /* One with the same name may have closed it after it was built. */
      used |= opened != (node->details == DETAILS_OPEN);
      if (choice_untold(&zx_ui.choices, id) && node->toggle_event != EVENT_ENTRY) {
        used |= scroll_call((uint16_t)node->toggle_event,
                            zx_toggle_event(zx_ui.runtime, opened));
      }
    }
  }
  return used;
}

static int input_overlay_node(size_t layer) {
  if (!zx_ui.bundle || layer >= zx_ui.popovers.count) {
    return -1;
  }
  int node = zx_ui.popovers.layers[layer].node;
  return node >= 0 && node < zx_ui.bundle->nnode ? node : -1;
}

size_t zx_ui_input_overlay_count(void) {
  size_t count = 0;
  for (size_t i = zx_ui.popovers.first_above_editor; i < zx_ui.popovers.count; i++) {
    count += input_overlay_node(i) >= 0;
  }
  return count;
}

int zx_ui_input_overlay(size_t index) {
  for (size_t i = zx_ui.popovers.first_above_editor; i < zx_ui.popovers.count; i++) {
    int node = input_overlay_node(i);
    if (node >= 0 && index-- == 0) {
      return node;
    }
  }
  return -1;
}

unsigned long zx_ui_update_count(void) {
  return update_count;
}

static void shift_scene(Bundle *bundle, int dy) {
  for (int i = 0; i < bundle->scene.ntext; i++) {
    AppText *item = &bundle->scene.text[i];
    item->y += dy;
    if (item->clip_w > 0) {
      item->clip_y += dy;
    }
  }
  for (int i = 0; i < bundle->scene.nrect; i++) {
    bundle->scene.rect[i].y += dy;
  }
  for (int i = 0; i < bundle->scene.nimage; i++) {
    bundle->scene.image[i].y += dy;
  }
  for (int i = 0; i < bundle->scene.nbutton; i++) {
    bundle->scene.button[i].y += dy;
  }
  for (int i = 0; i < bundle->scene.npaint; i++) {
    AppPaint *paint = &bundle->scene.paint[i];
    if (paint->clipped) {
      paint->clip.y += dy;
    }
    if (paint->shape_count) {
      paint->shape.y += dy;
    }
    if (app_transform_group(paint)) {
      app_transform_shift(paint->transform, 0, (float)dy);
    }
  }
  for (int i = 0; i < bundle->nnode; i++) {
    Node *n = &bundle->node[i];
    n->y += dy;
    if (n->clipped) {
      n->clip.y += dy;
    }
    if (n->shape_count) {
      n->shape.y += dy;
    }
    if (n->transformed) {
      app_transform_shift(n->transform, 0, (float)dy);
      n->outer_shape.y += dy;
    }
  }
}

/* Tells the capture where the contents of each scrolled box stand, see App.scrolled. A
 * dialog or popover over a scrolled document stands still on the window, so the
 * document is left out while one is open. */
static void place_scrolled(App *scene) {
  const Bundle *bundle = zx_ui.bundle;
  scene->nscrolled = 0;
  if (zx_ui.scroll_max > 0 && zx_ui.document_paints > 0 && !zx_ui.dialogs.count &&
      !zx_ui.popovers.count) {
    AppClip window = {0, 0, scene->w, scene->h};
    scene->scrolled[scene->nscrolled++] =
        (AppScrolled){0, zx_ui.document_paints, 0, zx_ui.scroll_y, window, window};
  }
  for (const ScrollBox *box = zx_ui.scrolling.first;
       box && scene->nscrolled < APP_SCROLLED; box = box->next) {
    if (box->index < 0 || box->index >= bundle->nnode || box->paints[0] < 0 ||
        box->paints[0] >= box->paints[1] || box->paints[1] > scene->npaint) {
      continue;
    }
    const Node *n = &bundle->node[box->index];
    AppClip clip = layout_content_clip(bundle, box->index);
    if (n->clipped) {
      clip = app_clip_intersect(clip, n->clip);
    }
    scene->scrolled[scene->nscrolled++] =
        (AppScrolled){box->paints[0], box->paints[1], box->layout_x - box->begin_x,
                      box->layout_y,  clip,           {n->x, n->y, n->w, n->h}};
  }
}

void zx_ui_redraw(void) {
  App *scene = &zx_ui.bundle->scene;
  zx_ui_ahead_publish(scene);
  zx_ui_place_bars(scene);
  place_scrolled(scene);
  zx_ui_place_fades(scene);
  zx_ui_place_glow(scene);
  double start = zx_ui.frame_timing ? zx_frame_clock() : 0;
  platform_redraw(scene);
  if (zx_ui.frame_timing) {
    zx_ui_frame_span("submit", start);
  }
}

enum Refresh { LAYOUT, REBUILD, RESTYLE, BINDINGS };

static int settled_surface(void) {
  return !zx_ui.popovers.count && !zx_ui.dropdown.open && !zx_ui.pending_focus &&
         !zx_ui.reveal_focus && !zx_ui_motion_pending();
}

static int stable_surface(void) {
  return !zx_ui.focused_input && settled_surface();
}

static int can_keep_scene(void) {
  return !zx_ui.dialogs.count && !zx_ui.dialogs.keyboard && stable_surface();
}

/* Layout and retained translation must agree on who owns the touch.
 * Reapplying :active to rows passing beneath a drag would invalidate the
 * next retained frame and force a second layout to undo the change. */
static int sync_pointer_state(int scrolling) {
  UiPointer *pointer = &zx_ui.pointer;
  int dragging = scrolling && pointer->down && !pointer->capture &&
                 zx_ui.pointer_type && !strcmp(zx_ui.pointer_type, "touch");
  int target = dragging ? -1 : ui_pointer_target(pointer, zx_ui.bundle);
  return ui_pointer_sync_target(pointer, zx_ui.bundle, target,
                                ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle),
                                zx_ui.dialogs.keyboard);
}

static void update_frame(double time, enum Refresh refresh) {
  // Retained updates may lay out another subtree while the native editor
  // keeps its draft. Structural changes and the due deadline reconcile it.
  if (zx_ui.editor_refresh_at &&
      (refresh != LAYOUT || zx_frame_clock() >= zx_ui.editor_refresh_at)) {
    zx_ui.editor_refresh_at = 0;
    zx_ui.reveal_focus = 1;
    refresh = REBUILD;
  }
  // A press or release on a plain part of a dialog has no reason to lay
  // out the dialog again if the focus outline and computed styles agree.
  int keep_dialog = 0;
  if (refresh == RESTYLE && zx_ui.dialogs.count && stable_surface()) {
    int focus = ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle);
    keep_dialog =
        focus >= 0 && (zx_ui.pointer.state[focus] & CSS_FOCUS) &&
        !!(zx_ui.pointer.state[focus] & CSS_FOCUS_VISIBLE) == !!zx_ui.dialogs.keyboard;
  }
  if (refresh != LAYOUT) {
    update_count++;
    zx_ui_scroll_note();
    sync_pointer_state(zx_ui_pan_dragging());
  }
  double visible_start = 0;
  int sampled = 0, remeasure = 0;
  for (int pass = 0;; pass++) {
    /* Pointer hit testing can change after layout even when the new state
     * leaves computed styles and the already sampled scene untouched. */
    int keep_scene = sampled && !zx_ui.dialogs.count && !zx_ui.popovers.count;
    ZxRestyle style = ZX_RESTYLE_REBUILD;
    if (refresh == RESTYLE || refresh == BINDINGS) {
      int keep_published =
          refresh == RESTYLE && pass == 0 && (keep_dialog || can_keep_scene());
      double start = zx_ui.frame_timing ? zx_frame_clock() : 0;
      style = zx_ui_tree_restyle(keep_scene || keep_published);
      if (zx_ui.frame_timing) {
        zx_ui_frame_span("restyle", start);
      }
      if (keep_published && style == ZX_RESTYLE_SAME) {
        App *scene = &zx_ui.bundle->scene;
        int cursor = ui_pointer_cursor(&zx_ui.pointer, zx_ui.bundle);
        if (scene->cursor != cursor) {
          scene->cursor = cursor;
          if (platform_apply(scene) < 0) {
            zx_error("cannot apply UI scene");
          }
          zx_ui_redraw();
        }
        return;
      }
      if (keep_scene && style == ZX_RESTYLE_SAME) {
        break;
      }
    }
    if (refresh == REBUILD || (refresh != LAYOUT && style == ZX_RESTYLE_REBUILD)) {
      if (!visible_start && !zx_ui.preparing && zx_ui_prepared) {
        visible_start = zx_frame_clock();
      }
      ui_bounds_begin(&zx_ui.measurements, zx_ui.scroll_y);
      css_viewport(zx_ui.viewport_w > 0 ? zx_ui.viewport_w : zx_ui.bundle->scene.w,
                   zx_ui.viewport_h > 0 ? zx_ui.viewport_h : zx_ui.bundle->scene.h);
      double start = zx_ui.frame_timing ? zx_frame_clock() : 0;
      zx_ui_tree_build(remeasure);
      if (zx_ui.frame_timing) {
        zx_ui_frame_span("tree", start);
      }
    }
    if (zx_ui_interrupted()) {
      return;
    }
    if (refresh != LAYOUT) {
      if (style == ZX_RESTYLE_REBUILD) {
        zx_ui_motion_refresh(time);
      } else {
        zx_ui_motion_apply_edits(time);
      }
      sampled = 1;
    }
    if (zx_ui.viewport_w > 0) {
      zx_ui.bundle->scene.w = zx_ui.viewport_w;
    }
    if (zx_ui.viewport_h > 0) {
      zx_ui.bundle->scene.h = zx_ui.viewport_h;
    }
    int focus_requested = zx_ui.pending_focus != NULL;
    int focus_changed = ui_dialog_sync(&zx_ui.dialogs, zx_ui.bundle);
    if (focus_changed && zx_ui.backdrop == BACKDROP_HELD) {
      // A close or a replacement during this gesture invalidates its release.
      zx_ui.backdrop = BACKDROP_CANCELLED;
    }
    focus_changed |= ui_popover_sync(&zx_ui.popovers, &zx_ui.dialogs, zx_ui.bundle);
    if (focus_changed) {
      zx_ui_wheel_cancel();
    }
    focus_changed |= ui_dialog_refocus(&zx_ui.dialogs, zx_ui.bundle);
    int input_focus_changed = 0;
    if (focus_changed) {
      input_focus_changed = zx_ui.focused_input != NULL;
      zx_ui.reveal_focus = 1;
      int index = ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle);
      /* A field that already has the focus never lost it. */
      if (index < 0 || zx_ui_input_node() != &zx_ui.bundle->node[index]) {
        zx_ui_input_focus(-1);
      }
      free(zx_ui.dropdown.id);
      zx_ui.dropdown.id = NULL;
      zx_ui.dropdown.open = 0;
      if (index >= 0 && (select_tag(&zx_ui.bundle->node[index], "input") ||
                         select_tag(&zx_ui.bundle->node[index], "textarea"))) {
        zx_ui_input_focus(index);
        input_focus_changed = 1;
      } else if (index >= 0 && select_tag(&zx_ui.bundle->node[index], "select")) {
        select_focus(&zx_ui.dropdown, zx_ui.bundle, index, 0);
      }
    }
    /* Layout takes every element to its style, as of the latest frame. */
    zx_ui.scene_time = zx_ui.frame_time;
    double start = zx_ui.frame_timing ? zx_frame_clock() : 0;
    bundle_layout_all(zx_ui.bundle);
    if (zx_ui.frame_timing) {
      zx_ui_frame_span("layout", start);
    }
    if (zx_ui.pending_focus) {
      /* Detach the request first: handlers dispatched while applying it may
       * immediately schedule the next focus or caret restoration. */
      char *request = zx_ui.pending_focus;
      int request_caret = zx_ui.pending_caret,
          request_has_caret = zx_ui.pending_caret_valid;
      zx_ui.pending_focus = NULL;
      zx_ui.pending_caret_valid = 0;
      if (!*request) {
        zx_ui_input_focus(-1);
      }
      for (int i = 0; *request && i < zx_ui.bundle->nnode; i++) {
        if (!strcmp(zx_ui_node_string(&zx_ui.bundle->node[i], SEM_ID), request) &&
            ui_dialog_focusable(zx_ui.bundle, i)) {
          ui_dialog_focus(&zx_ui.dialogs, zx_ui.bundle, i, zx_ui.dialogs.keys);
          // A caret request in the same field keeps focus throughout the edit.
          if (zx_ui_input_node() != &zx_ui.bundle->node[i]) {
            zx_ui_input_focus(-1);
          }
          free(zx_ui.dropdown.id);
          zx_ui.dropdown.id = NULL;
          zx_ui.dropdown.open = 0;
          if (select_tag(&zx_ui.bundle->node[i], "select")) {
            select_focus(&zx_ui.dropdown, zx_ui.bundle, i, 0);
          } else if (select_tag(&zx_ui.bundle->node[i], "input") ||
                     select_tag(&zx_ui.bundle->node[i], "textarea")) {
            zx_ui_input_focus_at(i, request_has_caret ? request_caret : -1);
          }
          zx_ui.reveal_focus = 1;
          break;
        }
      }
      free(request);
    }
    zx_ui_input_asked();
    const char *id =
        zx_ui.bundle->nrootkids
            ? zx_ui_node_string(&zx_ui.bundle->node[zx_ui.bundle->rootkids[0]], SEM_ID)
            : "";
    if (!zx_ui.document_id || strcmp(zx_ui.document_id, id)) {
      free(zx_ui.document_id);
      zx_ui.document_id = strdup(id);
      zx_ui.scroll_y = 0;
      if (!zx_ui.document_id) {
        zx_error("out of memory");
      }
    }
    Node *focused = zx_ui_input_node();
    int select_index = select_focused(&zx_ui.dropdown, zx_ui.bundle);
    int keyboard_focus =
        zx_ui.dialogs.keyboard ? ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle) : -1;
    Node *reveal =
        focused ? focused
        : select_index >= 0
            ? &zx_ui.bundle->node[select_active(&zx_ui.dropdown, zx_ui.bundle)]
        : keyboard_focus >= 0 ? &zx_ui.bundle->node[keyboard_focus]
                              : NULL;
    int in_popover = reveal && ui_popover_owns(&zx_ui.popovers, zx_ui.bundle,
                                               (int)(reveal - zx_ui.bundle->node));
    int reveal_top = 0, reveal_height = 0;
    if (reveal && zx_ui.reveal_focus && !zx_ui.bundle->modal_root && !in_popover) {
      AppClip box = {reveal->x, reveal->y, reveal->w, reveal->h};
      if (focused) {
        zx_ui_input_reveal_line(focused, &box);
      }
      reveal_top = box.y - reveal->y;
      reveal_height = box.h;
      if (layout_scroll_reveal_box(zx_ui.bundle, (int)(reveal - zx_ui.bundle->node),
                                   box)) {
        bundle_layout_all(zx_ui.bundle);
      }
    }
    int bottom = 0;
    NotificationRange listeners = {0}, details = {0};
    for (int i = 0; i < zx_ui.bundle->nnode; i++) {
      Node *node = &zx_ui.bundle->node[i];
      if (node->layout_event != EVENT_ENTRY) {
        include_node(&listeners, i);
      }
      if (node->details) {
        include_node(&details, i);
      }
      AppClip visible = {node->x, node->y, node->w, node->h};
      if (node->clipped) {
        visible = app_clip_intersect(visible, node->clip);
      }
      if (visible.w > 0 && visible.h > 0 && visible.y + visible.h > bottom) {
        bottom = visible.y + visible.h;
      }
    }
    zx_ui.scroll_max =
        bottom > zx_ui.bundle->scene.h ? bottom - zx_ui.bundle->scene.h : 0;
    if (reveal && zx_ui.reveal_focus && !zx_ui.bundle->modal_root && !in_popover) {
      int top = reveal->y + reveal_top;
      if (top < zx_ui.scroll_y) {
        zx_ui.scroll_y = top;
      }
      if (top + reveal_height > zx_ui.scroll_y + zx_ui.bundle->scene.h) {
        zx_ui.scroll_y = top + reveal_height - zx_ui.bundle->scene.h;
      }
    }
    int reveal_dialog = zx_ui.reveal_focus && zx_ui.bundle->modal_root && !in_popover;
    int reveal_popover = zx_ui.reveal_focus;
    zx_ui.reveal_focus = 0;
    if (zx_ui.scroll_y < 0) {
      zx_ui.scroll_y = 0;
    }
    if (zx_ui.scroll_y > zx_ui.scroll_max) {
      zx_ui.scroll_y = zx_ui.scroll_max;
    }
    /* Measured bounds and the pointer see sticky elements where they are drawn. */
    layout_stick(zx_ui.bundle, -1, zx_ui.scroll_y, layout_scene_mark(zx_ui.bundle));
    ui_dialog_layout(&zx_ui.dialogs, zx_ui.bundle, zx_ui.scroll_y, reveal_dialog);
    ui_popover_layout(&zx_ui.popovers, &zx_ui.dialogs, zx_ui.bundle, zx_ui.scroll_y,
                      reveal_popover,
                      focused ? (int)(focused - zx_ui.bundle->node) : -1);
    ui_scroll_commit(&zx_ui.scrolling);
    remeasure = ui_bounds_commit(&zx_ui.measurements, zx_ui.bundle, zx_ui.scroll_y);
    int bounds_changed = remeasure;
    bounds_changed |= publish_focus();
    for (ScrollBox *box = zx_ui.scrolling.first; box; box = box->next) {
      bounds_changed |= zx_ui_scroll_hold(box);
      bounds_changed |= publish_scroll(box, 1);
    }
    bounds_changed |= publish_layout(listeners);
    bounds_changed |= publish_toggle(details);
    int old_y = zx_ui.pointer.y;
    zx_ui.pointer.y += zx_ui.scroll_y;
    int states_changed = sync_pointer_state(zx_ui_pan_dragging());
    zx_ui.pointer.y = old_y;
    if (!bounds_changed && !states_changed) {
      break;
    }
    refresh =
        bounds_changed || input_focus_changed || focus_requested ? REBUILD : RESTYLE;
    if (pass == 7) {
      zx_error("measured UI layout did not settle");
    }
  }
  shift_scene(zx_ui.bundle, -zx_ui.scroll_y);
  zx_ui.document_paints = zx_ui.bundle->scene.npaint;
  zx_ui_input_paint();
  if (publish_field_scroll()) {
    update_frame(time, REBUILD);
    return;
  }
  select_paint(&zx_ui.dropdown, zx_ui.bundle);
  int painted = zx_ui.bundle->scene.npaint;
  ui_dialog_focus_paint(&zx_ui.dialogs, zx_ui.bundle);
  zx_ui.dialogs.outlined = zx_ui.bundle->scene.npaint > painted;
  if (zx_ui.dialogs.count) {
    DialogLayer *last = &zx_ui.dialogs.layers[zx_ui.dialogs.count - 1];
    zx_ui.dialogs.ring_paint = zx_ui.bundle->scene.npaint == last->paint_to.paint + 1 &&
                               zx_ui.bundle->scene.nrect == last->paint_to.rect + 1;
  } else {
    zx_ui.dialogs.ring_paint = 0;
  }
  zx_ui.bundle->scene.cursor = ui_pointer_cursor(&zx_ui.pointer, zx_ui.bundle);
  if (zx_ui.preparing) {
    if (zx_ui_prepared && !zx_ui_interrupted()) {
      zx_ui_prepared(&zx_ui.bundle->scene);
    }
    return;
  }
  if (platform_apply(&zx_ui.bundle->scene) < 0) {
    zx_error("cannot apply UI scene");
  }
  zx_ui_redraw();
  if (visible_start) {
    zx_ui.visible_rebuild_ms = zx_frame_clock() - visible_start;
  }
}

void zx_ui_frame_interval(double milliseconds) {
  if (milliseconds != zx_ui.frame_interval) {
    zx_ui.frame_phase = 0;
  }
  zx_ui.frame_interval = milliseconds;
}

void zx_ui_frame_phase(double time) {
  zx_ui.frame_phase = isfinite(time) && time > 0 ? time : 0;
}

void (*zx_ui_prepared)(const App *);
int (*zx_ui_input_waiting)(void);

int zx_ui_interrupted(void) {
  if (zx_ui.preparing && !zx_ui.interrupted && zx_ui_input_waiting) {
    zx_ui.interrupted = zx_ui_input_waiting();
  }
  return zx_ui.preparing && zx_ui.interrupted;
}

/* Whoever has just touched the window is likely to do it again. */
enum { PREPARE_QUIET = 1000 };

/* Focus, dialogs, scroll offsets and running animations belong to the elements on
 * screen, which building another page removes. */
static int can_prepare(double time) {
  /* Even a cancelled preparation must synchronously restore the visible
   * tree before dispatching a queued touch. Use its last full rebuild,
   * including measurement retries, to check that cost against the display.
   * A cheap paint or binding edit cannot establish a cheaper restore. */
  if (zx_ui.frame_interval > 0 && zx_ui.visible_rebuild_ms > zx_ui.frame_interval) {
    return 0;
  }
  // A quiet tick between two animated images is not idle time. Building a
  // hidden page also rebuilds the visible one before input can resume.
  if ((zx_ui_input_waiting && zx_ui_input_waiting()) ||
      (zx_ui.paint_at && time >= zx_ui.paint_at &&
       time - zx_ui.paint_at < PREPARE_QUIET) ||
      (zx_ui.pointer_at && time - zx_ui.pointer_at < PREPARE_QUIET) || zx_ui.hidden ||
      zx_ui.preparing || zx_ui.pointer.down || zx_ui.pointer.capture ||
      zx_ui.page.active || zx_ui.page.snapping || zx_ui.dialogs.count ||
      zx_ui.popovers.count || zx_ui.dropdown.open || zx_ui.focused_input ||
      zx_ui.pending_focus || zx_ui.pending_scrolls || zx_ui.scroll_y ||
      zx_ui_motion_pending()) {
    return 0;
  }
  for (const ScrollBox *box = zx_ui.scrolling.first; box; box = box->next) {
    if (box->x || box->y) {
      return 0;
    }
  }
  return 1;
}

int zx_ui_build_ahead(ZxValue view, double time) {
  if (!can_prepare(time)) {
    return 0;
  }
  ZxValue back = zx_call(zx_ui.runtime, view, NULL, 0);
  if (back.type != ZX_FUNCTION) {
    zx_error("prepare must return the function that goes back");
  }
  ZxRoots roots = {zx_ui.runtime->roots, &back, 1};
  zx_ui.runtime->roots = &roots;
  zx_ui.preparing = 1;
  zx_ui.interrupted = 0;
  update_frame(time, REBUILD);
  ZxValue finished = zx_boolean(!zx_ui_interrupted());
  zx_ui.preparing = 0;
  /* What the page wanted to focus or scroll waits for its visit. */
  free(zx_ui.pending_focus);
  zx_ui.pending_focus = NULL;
  zx_ui.pending_caret_valid = 0;
  zx_ui_scroll_pending(0);
  if (zx_ui.focused_input) {
    zx_ui_input_focus(-1);
  }
  zx_call(zx_ui.runtime, back, &finished, 1);
  update_frame(time, REBUILD);
  zx_ui.runtime->roots = roots.parent;
  return 1;
}

void zx_ui_update_frame(double time, int refresh) {
  update_frame(time, refresh ? REBUILD : LAYOUT);
}

void zx_ui_update(void) {
  update_frame(zx_frame_clock(), REBUILD);
}

void zx_ui_update_targets(void) {
  update_frame(zx_frame_clock(), BINDINGS);
}

void zx_ui_update_pointer(void) {
  update_frame(zx_frame_clock(), RESTYLE);
}

int zx_ui_scroll_by(ZxRuntime *r, int pixels) {
  if (r != zx_ui.runtime || !zx_ui.bundle) {
    return 0;
  }
  double next = (double)zx_ui.scroll_y + pixels;
  zx_ui.scroll_y = next < 0                  ? 0
                   : next > zx_ui.scroll_max ? zx_ui.scroll_max
                                             : (int)next;
  return 1;
}

static ScrollBox *element_scroll(ZxRuntime *r, const char *id, int *index) {
  if (r != zx_ui.runtime || !zx_ui.bundle || !id || !*id) {
    return NULL;
  }
  for (int i = 0; i < zx_ui.bundle->nnode; i++) {
    if (!strcmp(zx_ui_node_string(&zx_ui.bundle->node[i], SEM_ID), id)) {
      *index = i;
      return zx_ui.bundle->node[i].scroll;
    }
  }
  return NULL;
}

/* A command for an element that the tree under construction doesn't hold yet. An
 * effect that follows new contents runs before those are elements. */
struct PendingScroll {
  struct PendingScroll *next;
  int has_x, has_y, x, y, gliding;
  char id[];
};

static void keep_scroll(const char *id, const int *x, const int *y, int gliding) {
  struct PendingScroll *item = malloc(sizeof *item + strlen(id) + 1);
  if (!item) {
    zx_error("cannot retain scroll command");
  }
  item->next = NULL;
  item->has_x = x != NULL;
  item->has_y = y != NULL;
  item->gliding = gliding;
  item->x = x ? *x : 0;
  item->y = y ? *y : 0;
  strcpy(item->id, id);
  struct PendingScroll **end = &zx_ui.pending_scrolls;
  while (*end) {
    end = &(*end)->next;
  }
  *end = item;
}

static int scroll_element(ZxRuntime *, const char *id, const int *x, const int *y,
                          int gliding);

void zx_ui_scroll_pending(int apply) {
  while (zx_ui.pending_scrolls) {
    struct PendingScroll *item = zx_ui.pending_scrolls;
    zx_ui.pending_scrolls = item->next;
    if (apply) {
      scroll_element(zx_ui.runtime, item->id, item->has_x ? &item->x : NULL,
                     item->has_y ? &item->y : NULL, item->gliding);
    }
    free(item);
  }
}

static int limit_scroll(double place, int max) {
  return place < 0 ? 0 : place > max ? max : (int)place;
}

static void move_scroll(ScrollBox *scroll, int index, double x, double y) {
  int old_x = scroll->x, old_y = scroll->y;
  if (!scroll->measured) {
    /* An effect runs before its contents have a size; layout sets the limit. */
    scroll->x = limit_scroll(x, INT_MAX);
    scroll->y = limit_scroll(y, INT_MAX);
    return;
  }
  scroll->x = limit_scroll(x, scroll->max_x);
  scroll->y = limit_scroll(y, scroll->max_y);
  if (scroll->x != old_x || scroll->y != old_y) {
    /* Virtual lists must see the new window during the first tree build,
     * rather than rebuilding once with the old measured position and then
     * repeating the build after layout discovers the scroll displacement. */
    ui_bounds_move_contents(&zx_ui.measurements, zx_ui.bundle, index, old_x - scroll->x,
                            old_y - scroll->y);
  }
}

int zx_ui_scroll_element_by(ZxRuntime *r, const char *id, int pixels) {
  int index;
  ScrollBox *scroll = element_scroll(r, id, &index);
  if (!scroll || zx_ui.bundle->style[zx_ui.bundle->node[index].style_id].overflow_y <
                     OVERFLOW_AUTO) {
    return 0;
  }
  move_scroll(scroll, index, scroll->x, (double)scroll->y + pixels);
  return 1;
}

static int scroll_element(ZxRuntime *r, const char *id, const int *x, const int *y,
                          int gliding) {
  int index;
  ScrollBox *scroll = element_scroll(r, id, &index);
  if (!scroll) {
    if (r == zx_ui.runtime && id && *id && zx_ui_tree_building()) {
      keep_scroll(id, x, y, gliding);
      return 1;
    }
    return 0;
  }
  if (gliding) {
    if (x) {
      zx_ui_pan_move(scroll, 0, (int)ui_scroll_place(zx_ui.bundle, scroll, *x));
    }
    if (y) {
      zx_ui_pan_move(scroll, 1, *y);
    }
    return 1;
  }
  zx_ui_pan_stop(scroll);
  move_scroll(scroll, index, x ? ui_scroll_place(zx_ui.bundle, scroll, *x) : scroll->x,
              y ? *y : scroll->y);
  return 1;
}

int zx_ui_scroll_element_to(ZxRuntime *r, const char *id, const int *x, const int *y) {
  return scroll_element(r, id, x, y, 0);
}

int zx_ui_scroll_element_glide(ZxRuntime *r, const char *id, const int *x,
                               const int *y) {
  return scroll_element(r, id, x, y, 1);
}

int zx_ui_scroll_view(int index, int direction) {
  int down = ui_scroll_axis(zx_ui.bundle, index), width, height;
  if (down < 0) {
    return 0;
  }
  ScrollBox *box = zx_ui.bundle->node[index].scroll;
  int at = down ? box->y : box->x;
  box_size(box, &width, &height);
  int goal = limit_scroll((double)at + direction * (down ? height : width),
                          down ? box->max_y : box->max_x);
  if (goal == at) {
    return 0;
  }
  zx_ui_pan_move(box, down, goal);
  return 1;
}

static int can_retain_scroll(void) {
  return !zx_ui.pointer.down && can_keep_scene() && !layout_sticky(zx_ui.bundle, -1);
}

static int present_retained_scroll(int dy, AppScrollPaint scrollport) {
  Bundle *bundle = zx_ui.bundle;
  App *scene = &bundle->scene;
  if (sync_pointer_state(1) && zx_ui_tree_restyle(1) != ZX_RESTYLE_SAME) {
    return 0;
  }
  a11y_layout_changed();
  scene->cursor = ui_pointer_cursor(&zx_ui.pointer, bundle);
  if (platform_apply(scene) < 0) {
    zx_error("cannot apply UI scene");
  }
  scene->scroll_dy = dy;
  scene->scrollport = scrollport;
  zx_ui_redraw();
  scene->scroll_dy = 0;
  scene->scrollport = (AppScrollPaint){0};
  return 1;
}

// A pager contains presentation-only children. Prime its recorded strip on
// press, then translate its existing paints without running hover selectors,
// application callbacks, or layout on every motion sample.
void zx_ui_present_page(Node *node) {
  ScrollBox *box = node->scroll;
  if (!box || box->retained != SCROLL_PAN) {
    return;
  }
  Bundle *bundle = zx_ui.bundle;
  if (box->x != box->layout_x) {
    if (!ui_scroll_pan(bundle, &zx_ui.scrolling)) {
      return;
    }
  } else {
    box->viewport = layout_content_clip(bundle, box->index);
    if (node->clipped) {
      box->viewport = app_clip_intersect(box->viewport, node->clip);
    }
  }
  App *scene = &bundle->scene;
  scene->pan = box;
  if (platform_apply(scene) < 0) {
    zx_error("cannot apply UI scene");
  }
  zx_ui_redraw();
  scene->pan = NULL;
}

void zx_ui_update_pan(void) {
  if (zx_ui.pointer.capture && can_keep_scene()) {
    App *scene = &zx_ui.bundle->scene;
    scene->pan = ui_scroll_pan(zx_ui.bundle, &zx_ui.scrolling);
    if (scene->pan) {
      int presented = present_retained_scroll(0, (AppScrollPaint){0});
      scene->pan = NULL;
      if (presented) {
        return;
      }
    }
  }
  zx_ui_update_frame(zx_frame_clock(), 0);
}

static int retain_document_scroll(int previous) {
  if (!can_retain_scroll() || !ui_bounds_scroll(&zx_ui.measurements, zx_ui.scroll_y)) {
    return 0;
  }
  int dy = previous - zx_ui.scroll_y;
  shift_scene(zx_ui.bundle, dy);
  return present_retained_scroll(dy, (AppScrollPaint){0});
}

/* Wheel-scrolling an open dialog translates the layer's own paint range over
 * the stationary document, instead of rebuilding the whole scene. The guard
 * set matches the document scroll retention: no editor caret or popover paint
 * after the layer, and no sticky headers that would need a fresh stick pass.
 * The keyboard focus ring paints exactly one paint past the layer range when
 * the surface is stable, so it is translated along with the layer. */
static int retain_dialog_scroll(DialogLayer *layer, int previous) {
  if (!layer->laid_out || !stable_surface() || layout_sticky(zx_ui.bundle, -1)) {
    return 0;
  }
  Bundle *bundle = zx_ui.bundle;
  int at = ui_node_find(bundle, layer->id);
  if (at < 0) {
    return 0;
  }
  int dy = previous - layer->scroll;
  if (!dy) {
    return 0;
  }
  LayoutMark from = layer->paint_from, to = layer->paint_to;
  if (layer->backdrop) {
    from.paint += 1;
  }
  if (zx_ui.dialogs.keyboard && zx_ui.dialogs.ring_paint) {
    to.paint += 1;
    to.rect += 1;
  }
  layout_scene_shift(bundle, from, to, 0, dy);
  layout_shift_nodes(bundle, at, 0, dy);
  return present_retained_scroll(0, (AppScrollPaint){0});
}

static int mounted_scroll_range(void) {
  for (const ScrollBox *box = zx_ui.scrolling.first; box; box = box->next) {
    if ((box->layout_x != box->x || box->layout_y != box->y) &&
        (box->y < box->ready_from || box->y > box->ready_to)) {
      return 0;
    }
  }
  return 1;
}

static int retain_scrollport(void) {
  // Android dispatches ordinary finger scrolls while the pointer is down,
  // without a capture. Keep the fixed dialog and translate only its body.
  // A focused field stays: its text and caret follow the box around it. Only an
  // edit that waits for its rebuild, or a transformed field, needs a layout.
  if (!settled_surface() || zx_ui.editor_refresh_at ||
      (zx_ui.focused_input && zx_ui.bundle->scene.editor.transformed) ||
      (zx_ui.pointer.down && (zx_ui.pointer.capture || !zx_ui.pointer_type ||
                              strcmp(zx_ui.pointer_type, "touch")))) {
    return 0;
  }
  UiBounds *measurements = &zx_ui.measurements;
  if (!mounted_scroll_range() ||
      ui_bounds_scrollport_moves_read(measurements, zx_ui.bundle)) {
    return 0;
  }
  Bundle *bundle = zx_ui.bundle;
  int focus = ui_dialog_focused(&zx_ui.dialogs, bundle);
  for (const ScrollBox *box = zx_ui.scrolling.first; box; box = box->next) {
    if (box->layout_x == box->x && box->layout_y == box->y) {
      continue;
    }
    // A focus outline is painted separately, outside the moving commands.
    if (!ui_dialog_allows(bundle, box->index) ||
        (zx_ui.dialogs.outlined && focus >= 0 && focus != box->index &&
         ui_node_contains(bundle, box->index, focus))) {
      return 0;
    }
  }
  ScrollBox *pan = ui_scroll_pan(bundle, &zx_ui.scrolling);
  if (pan) {
    zx_ui_input_follow();
    bundle->scene.pan = pan;
    int presented = present_retained_scroll(0, (AppScrollPaint){0});
    bundle->scene.pan = NULL;
    if (presented) {
      ui_bounds_reposition(measurements, bundle);
    }
    return presented;
  }
  if (zx_ui.pointer.down || zx_ui.dialogs.count || zx_ui.dialogs.outlined ||
      layout_sticky(bundle, -1)) {
    return 0;
  }
  AppScrollPaint scrollport = {0};
  if (!ui_scroll_reposition(zx_ui.bundle, &zx_ui.scrolling, &scrollport)) {
    return 0;
  }
  zx_ui_input_follow();
  if (!present_retained_scroll(0, scrollport)) {
    return 0;
  }
  ui_bounds_reposition(measurements, zx_ui.bundle);
  return 1;
}

/* Use the wheel path's geometry, clipping and input positions. All frame
 * callbacks finish before presenting the retained scene. */
int zx_ui_scroll_frame(int index, ZxValue result) {
  ZxValue y = zx_ui_get(result, "scrollY");
  if (y.type == ZX_VOID) {
    return -1;
  }
  Node *node = &zx_ui.bundle->node[index];
  if (y.type != ZX_NUMBER || !isfinite(y.number) || !node->scroll ||
      zx_ui.bundle->style[node->style_id].overflow_y < OVERFLOW_HIDDEN) {
    zx_error("frame scrollY requires finite pixels on a scroll container");
  }
  ScrollBox *box = node->scroll;
  ZxValue changed = zx_ui_get(result, "changed");
  int rebuild = changed.type == ZX_BOOLEAN && zx_truth(changed);
  box->asked = 1;
  box->asked_y = limit_scroll(y.number, INT_MAX);
  int next = limit_scroll(y.number, box->max_y);
  if (next == box->y) {
    return rebuild ? ZX_FRAME_REBUILD : ZX_FRAME_IDLE;
  }
  box->y = next;
  return rebuild ? ZX_FRAME_REBUILD : ZX_FRAME_SCROLL;
}

/* The limits belong to the last layout. When this frame makes a new one, that one
 * decides how far its contents scroll. */
void zx_ui_scroll_asked(int layout) {
  for (ScrollBox *box = zx_ui.scrolling.first; box; box = box->next) {
    if (box->asked && layout) {
      box->y = box->asked_y;
    }
    box->asked = 0;
  }
}

int zx_ui_present_scroll_frame(void) {
  int changed = publish_focus();
  for (ScrollBox *box = zx_ui.scrolling.first; box; box = box->next) {
    changed |= publish_scroll(box, 0);
  }
  if (!changed && retain_scrollport()) {
    return ZX_UI_PIXELS;
  }
  zx_ui_update_frame(zx_frame_clock(), changed);
  return ZX_UI_CHANGED;
}

/* Steps of the wheel that moved a box and wait for their frame. */
static struct {
  int turning, waiting, handled, retain;
} wheel;

/* Tells of boxes that moved and draws them, with the old picture if RETAIN allows. */
int zx_ui_draw_first;

static int show_scrolled(int handled, int retain) {
  if (zx_ui_draw_first && !handled && retain && retain_scrollport()) {
    zx_ui_draw_first = 2;
    return ZX_UI_PIXELS;
  }
  if (wheel.turning) {
    wheel.retain = retain && (!wheel.waiting || wheel.retain);
    wheel.handled |= handled;
    wheel.waiting = 1;
    return ZX_UI_UNCHANGED;
  }
  handled |= publish_focus();
  for (ScrollBox *box = zx_ui.scrolling.first; box; box = box->next) {
    handled |= publish_scroll(box, 0);
  }
  if (!handled && retain && retain_scrollport()) {
    return ZX_UI_PIXELS;
  }
  /* Two nested boxes can move in one step. They cannot share a single
   * retained translation, but layout can place both from the mounted tree
   * when no binding depends on their descendants' new coordinates. */
  if (!handled && retain && can_keep_scene() && !zx_ui.editor_refresh_at &&
      !zx_ui.refresh_pending && !zx_ui.pending_scrolls && !zx_ui.pointer.capture &&
      mounted_scroll_range() &&
      !ui_bounds_scrollport_moves_read(&zx_ui.measurements, zx_ui.bundle)) {
    zx_ui_update_frame(zx_frame_clock(), 0);
    return ZX_UI_CHANGED;
  }
  if (!handled) {
    /* Render with the new positions of measured scrollport descendants.
     * Layout still validates the prediction if the tree changes. */
    for (const ScrollBox *box = zx_ui.scrolling.first; box; box = box->next) {
      if (box->layout_x != box->x || box->layout_y != box->y) {
        ui_bounds_move_contents(&zx_ui.measurements, zx_ui.bundle, box->index,
                                box->layout_x - box->x, box->layout_y - box->y);
      }
    }
  }
  zx_ui_update();
  return ZX_UI_CHANGED;
}

int zx_ui_wheel_waits(void) {
  return wheel.waiting;
}

int zx_ui_wheel_show(void) {
  if (!wheel.waiting) {
    return ZX_UI_UNCHANGED;
  }
  int handled = wheel.handled, retain = wheel.retain, moved = handled;
  wheel.turning = wheel.waiting = wheel.handled = wheel.retain = 0;
  if (!zx_ui.bundle) {
    return ZX_UI_UNCHANGED;
  }
  /* Something else may have drawn the new places by now. */
  for (const ScrollBox *box = zx_ui.scrolling.first; box && !moved; box = box->next) {
    moved = box->layout_x != box->x || box->layout_y != box->y ||
            box->reported_x != box->x || box->reported_y != box->y;
  }
  return moved ? show_scrolled(handled, retain) : ZX_UI_UNCHANGED;
}

int zx_ui_scroll_box(ScrollBox *box, int down, int place) {
  int *at = down ? &box->y : &box->x;
  place = limit_scroll(place, down ? box->max_y : box->max_x);
  if (*at == place) {
    return ZX_UI_UNCHANGED;
  }
  *at = place;
  return show_scrolled(0, 1);
}

int zx_ui_scroll_first(ScrollBox *box, int down, int place) {
  int *at = down ? &box->y : &box->x;
  int before = *at;
  *at = limit_scroll(place, down ? box->max_y : box->max_x);
  if (*at == before) {
    zx_ui_redraw();
    return 1;
  }
  if (retain_scrollport()) {
    return 1;
  }
  *at = before;
  return 0;
}

int zx_ui_scroll_tell(void) {
  int used = publish_focus();
  for (ScrollBox *box = zx_ui.scrolling.first; box; box = box->next) {
    used |= publish_scroll(box, 0);
  }
  if (used) {
    zx_ui_update();
  }
  return used ? ZX_UI_CHANGED : ZX_UI_UNCHANGED;
}

/* Where the steps of a wheel gesture go, as in Chromium
 * (components/input/mouse_wheel_event_queue.cc): its first notch chooses the box
 * nearest the pointer that can move its way, up to the page, and the notches that
 * follow within 100 ms, and the glides of all of them, move that box alone. What it
 * cannot take is dropped, not passed on to the box around it: a list that reaches its
 * end does not set the page moving, until the wheel rests. */
enum { ROUTE_NONE, ROUTE_BOX, ROUTE_PAGE };

static struct {
  int kind;
  uint64_t owner; /* the box's identity, which outlives a layout */
} route;

static struct {
  int kind;
  uint64_t owner;
  double last;
} latch;

#define WHEEL_TRANSACTION 100

static ScrollBox *box_of(uint64_t owner) {
  ScrollBox *box = zx_ui.scrolling.first;
  while (box && box->identity != owner) {
    box = box->next;
  }
  return box;
}

static void latch_begin(int across, int pixels) {
  Bundle *bundle = zx_ui.bundle;
  int hit = zx_ui.pointer.valid
                ? ui_pointer_hit(bundle, zx_ui.pointer.x, zx_ui.pointer.y)
                : ui_dialog_focused(&zx_ui.dialogs, bundle);
  ScrollBox *box = ui_scroll_mover(bundle, hit, !across, pixels);
  latch.kind = ROUTE_NONE;
  latch.owner = 0;
  if (box) {
    latch.kind = ROUTE_BOX;
    latch.owner = box->identity;
  } else if (!across && !zx_ui.dialogs.count && !zx_ui.popovers.count &&
             (pixels > 0 ? zx_ui.scroll_y < zx_ui.scroll_max : zx_ui.scroll_y > 0)) {
    latch.kind = ROUTE_PAGE;
  }
}

/* Moves the routed box by X and Y as far as it goes. The rest is dropped. */
static void route_move(int *x, int *y) {
  Bundle *bundle = zx_ui.bundle;
  ScrollBox *box = box_of(route.owner);
  if (box) {
    for (int down = 0; down < 2; down++) {
      int pixels = down ? *y : *x;
      if (pixels) {
        int way = ui_scroll_mirrored(bundle, box->index, down) ? -1 : 1;
        int *at = down ? &box->y : &box->x;
        *at += way * ui_scroll_room(bundle, box, down, pixels);
      }
    }
  }
  *x = *y = 0;
}

int zx_ui_scroll_target(int hit, int x, int y, int px, int py, int handled) {
  int previous = zx_ui.scroll_y, input_x = x, input_y = y;
  const DialogLayer *layer =
      zx_ui.dialogs.count ? &zx_ui.dialogs.layers[zx_ui.dialogs.count - 1] : NULL;
  int before = layer ? layer->scroll : 0;
  if (wheel.turning && route.kind == ROUTE_BOX) {
    route_move(&x, &y);
  } else if (!wheel.turning || route.kind != ROUTE_PAGE) {
    ui_scroll_wheel(zx_ui.bundle, hit, &x, &y);
  }
  if (x == input_x && y == input_y &&
      (layer || zx_ui.popovers.count || zx_ui.scroll_max > 0)) {
    /* The page, a popover or a dialog moves instead, and is drawn from its last
     * picture. */
    zx_ui_wheel_show();
  }
  if (y && !ui_popover_scroll(&zx_ui.popovers, zx_ui.bundle, px, py, y) &&
      !ui_dialog_scroll(&zx_ui.dialogs, y)) {
    zx_ui_scroll_by(zx_ui.runtime, y);
  }
  if (x != input_x || y != input_y) {
    return show_scrolled(handled, zx_ui.scroll_y == previous &&
                                      (!layer || before == layer->scroll));
  }
  int saved = 0;
  if (!handled && (!layer || before == layer->scroll)) {
    if (zx_ui.scroll_y != previous) {
      saved = retain_document_scroll(previous);
    } else if (can_keep_scene() || (layer && stable_surface())) {
      return ZX_UI_UNCHANGED;
    }
  } else if (!handled && layer && before != layer->scroll) {
    /* A wheel tick the dialog layer consumed translates its recorded paint
     * range in place instead of rebuilding the scene. */
    saved =
        retain_dialog_scroll(&zx_ui.dialogs.layers[zx_ui.dialogs.count - 1], before);
  }
  if (!saved) {
    zx_ui_update();
  }
  return saved ? ZX_UI_PIXELS : ZX_UI_CHANGED;
}

/* The system editor owns this gesture, so the scene pointer may still be
 * over a different pane. Resolve the focused node after any deferred edit
 * has laid out and revealed its caret, before applying the user's drag. */
void zx_ui_scroll_input(int pixels) {
  if (zx_ui.editor_refresh_at) {
    zx_ui_update();
  }
  Node *input = zx_ui_input_node();
  if (input) {
    zx_ui_scroll_target((int)(input - zx_ui.bundle->node), 0, pixels, input->x,
                        input->y, 0);
  }
}

static int has_wheel_listener(const Bundle *bundle) {
  for (int i = 0; i < bundle->nnode; i++) {
    if (bundle->node[i].wheel_event != EVENT_ENTRY) {
      return 1;
    }
  }
  return 0;
}

static int scroll_delta(int x, int y, int wheel, int wheel_x, int scroll,
                        const ScrollBox *box) {
  zx_ui_pan_stop(NULL);
  if (scroll && select_scroll(&zx_ui.dropdown, y)) {
    zx_ui_update();
    return 1;
  }
  /* Once a pan owns its scroll box, only a wheel listener can use the
   * pointer's hit path. Avoid mapping the point through every row's clips
   * and transforms on each move when no listener exists. */
  int dispatch = wheel && (wheel_x || y) && zx_ui.pointer.valid;
  if (box && dispatch) {
    dispatch = has_wheel_listener(zx_ui.bundle);
  }
  int hit = -1;
  if (!box || dispatch) {
    hit = zx_ui.pointer.valid
              ? ui_pointer_hit(zx_ui.bundle, zx_ui.pointer.x, zx_ui.pointer.y)
              : ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle);
  }
  int handled = dispatch ? zx_ui_wheel(wheel_x, y, hit) : 0;
  if (handled == 2) {
    return 1;
  }
  if (handled > 0 || (handled && !scroll)) {
    zx_ui_update();
    return handled > 0;
  }
  if (!scroll) {
    return 0;
  }
  if (box) {
    hit = box->index;
  } else if (handled && zx_ui.pointer.valid) {
    hit = ui_pointer_hit(zx_ui.bundle, zx_ui.pointer.x, zx_ui.pointer.y);
  }
  zx_ui_scroll_target(hit, x, y, zx_ui.pointer.x, zx_ui.pointer.y, handled);
  return 0;
}

void zx_ui_scroll_delta(int x, int y) {
  /* Only a touch drag scrolls a page this way, and HTML has no wheel event for it. */
  scroll_delta(x, y, !zx_ui.html_input, 0, 1, NULL);
}

int zx_ui_pan_by(int x, int y, const ScrollBox *box) {
  return scroll_delta(x, y, !zx_ui.html_input, 0, 1, box);
}

int zx_ui_wheel_delta(int x, int y, int scroll) {
  return scroll_delta(x, y, 1, x, scroll, NULL);
}

static int scrollport_at(const Bundle *bundle, int index, int across) {
  for (int i = index; i >= 0; i = bundle->node[i].parent) {
    const Node *node = &bundle->node[i];
    const Style *style = &bundle->style[node->style_id];
    if (node->scroll && !node->scroll_locked &&
        (across ? node->scroll->max_x : node->scroll->max_y) > 0 &&
        (across ? style->overflow_x : style->overflow_y) >= OVERFLOW_AUTO) {
      return i;
    }
    if (node->dialog_open || node->popover_open) {
      break;
    }
  }
  return -1;
}

void zx_ui_scroll_page(int direction) {
  Bundle *bundle = zx_ui.bundle;
  int hit = ui_dialog_focused(&zx_ui.dialogs, bundle);
  int port = scrollport_at(bundle, hit, 0);
  int x = hit >= 0 ? bundle->node[hit].x : bundle->scene.w / 2;
  int y = hit >= 0 ? bundle->node[hit].y : bundle->scene.h / 2;
  if (port < 0 && !zx_ui.dialogs.count && !zx_ui.popovers.count) {
    x = zx_ui.pointer.valid ? zx_ui.pointer.x : bundle->scene.w / 2;
    y = zx_ui.pointer.valid ? zx_ui.pointer.y : bundle->scene.h / 2;
    hit = ui_pointer_hit(bundle, x, y);
    port = scrollport_at(bundle, hit, 0);
    if (port < 0 && zx_ui.scroll_max == 0 && zx_ui.pointer.valid) {
      x = bundle->scene.w / 2;
      y = bundle->scene.h / 2;
      hit = ui_pointer_hit(bundle, x, y);
      port = scrollport_at(bundle, hit, 0);
    }
  }
  int height = port >= 0 ? bundle->node[port].h : bundle->scene.h;
  zx_ui_scroll_target(hit, 0, direction * (height - height / 5), x, y, 0);
}

/* The wheel moves the contents by PIXELS, down or ACROSS, after it tells the program if
 * TELL. With SCROLL 0 it only tells. Returns whether the program took it. */
static int wheel_move(int across, int pixels, int tell, int scroll) {
  wheel.turning = 1;
  route.kind = latch.kind;
  route.owner = latch.owner;
  int taken = across
                  ? scroll_delta(pixels, 0, tell, tell ? pixels : 0, scroll, NULL)
                  : scroll_delta(0, pixels, tell && !zx_ui.html_input, 0, scroll, NULL);
  wheel.turning = 0;
  route.kind = ROUTE_NONE;
  return taken;
}

/* Where everything is that the wheel moves, to tell when a glide runs into an end. */
static uint64_t wheel_places(void) {
  uint64_t places = (unsigned)zx_ui.scroll_y * 31u + (unsigned)zx_ui.dropdown.top;
  for (const ScrollBox *box = zx_ui.scrolling.first; box; box = box->next) {
    places = (places * 31 + (unsigned)box->x) * 31 + (unsigned)box->y;
  }
  for (size_t i = 0; i < zx_ui.dialogs.count; i++) {
    places = places * 31 + (unsigned)zx_ui.dialogs.layers[i].scroll;
  }
  for (size_t i = 0; i < zx_ui.popovers.count; i++) {
    places = places * 31 + (unsigned)zx_ui.popovers.layers[i].scroll;
  }
  return places;
}

/* A notch of the wheel glides as in Chromium: an ease-in-out of 12 frames of 60 Hz for
 * up to 120 pixels, down to 6 frames from 480 on. A notch during the glide aims it
 * further from where it is and starts the new curve at its speed, which is held to at
 * most 2.5 times the mean speed of the rest
 * (cc/animation/scroll_offset_animation_curve.cc). Places count from where the glide
 * began; SENT is how far the contents have been moved. The glide keeps to what was
 * under the pointer at the notch, at X and Y, or to the focused dialog. */
static struct WheelGlide {
  uint64_t owner;
  int kind; /* where its steps go */
  int across, sent, stuck, x, y;
  double since, length, from, to, slope;
} glide;

void zx_ui_wheel_cancel(void) {
  glide = (struct WheelGlide){0};
  latch.kind = route.kind = ROUTE_NONE;
  latch.owner = route.owner = 0;
  wheel.turning = wheel.waiting = wheel.handled = wheel.retain = 0;
}

static double glide_length(double way) {
  return fmin(12, fmax(6, 14 - fabs(way) / 60)) * 1000 / 60;
}

/* Where the glide is at TIME, and its SPEED in pixels a millisecond. */
static double glide_place(double time, double *speed) {
  CssEasing ease = {.kind = CSS_EASE_BEZIER,
                    .x1 = .42f,
                    .y1 = (float)(.42 * glide.slope),
                    .x2 = .58f,
                    .y2 = 1};
  double part = fmin(1, fmax(0, (time - glide.since) / glide.length));
  double before = fmax(0, part - .001), after = fmin(1, part + .001);
  double way = glide.to - glide.from;
  *speed = way / glide.length *
           (css_easing_value(&ease, after, 0) - css_easing_value(&ease, before, 0)) /
           (after - before);
  return glide.from + way * css_easing_value(&ease, part, 0);
}

void zx_ui_wheel_glide(double time) {
  if (!glide.length || !zx_ui.bundle) {
    glide.length = 0;
    return;
  }
  double speed;
  int done = time >= glide.since + glide.length;
  int place = (int)lround(done ? glide.to : glide_place(time, &speed));
  int step = place - glide.sent, across = glide.across;
  int x = glide.x, y = glide.y, kind = glide.kind;
  uint64_t owner = glide.owner;
  if (done) {
    glide = (struct WheelGlide){0};
  } else {
    glide.sent = place;
  }
  if (step) {
    uint64_t places = wheel_places();
    int hit = -1;
    if (owner) {
      /* A layout may move the box or replace the nodes under the notch. */
      const ScrollBox *box = box_of(owner);
      if (!box) {
        glide = (struct WheelGlide){0};
        return;
      }
      hit = box->index;
    }
    wheel.turning = 1;
    route.kind = kind;
    route.owner = owner;
    if (select_scroll(&zx_ui.dropdown, across ? 0 : step)) {
      zx_ui_update();
    } else {
      zx_ui_scroll_target(hit, across ? step : 0, across ? 0 : step, x, y, 0);
    }
    wheel.turning = 0;
    route.kind = ROUTE_NONE;
    glide.stuck = !done && places == wheel_places();
  }
}

int zx_ui_wheel_glides(void) {
  return glide.length > 0;
}

void zx_ui_wheel_turn(int x, int y, int glides, double time) {
  int across = x || (platform_modifiers() & PlatformShift), pixels = x ? x : y;
  if (!pixels || !zx_ui.bundle || !isfinite(time)) {
    return;
  }
  /* A new clock epoch cannot continue the previous gesture or its momentum. */
  if (time < latch.last) {
    glide = (struct WheelGlide){0};
    latch.kind = ROUTE_NONE;
  }
  if (latch.kind == ROUTE_NONE || time - latch.last > WHEEL_TRANSACTION) {
    latch_begin(across, pixels);
  }
  latch.last = time;
  if (!glides) {
    glide = (struct WheelGlide){0};
    wheel_move(across, pixels, 1, 1);
    return;
  }
  /* The program hears of the whole notch at once. */
  if (wheel_move(across, pixels, 1, 0)) {
    return;
  }
  uint64_t owner = latch.owner;
  /* Only notches on the same axis of the same box share momentum. */
  if (glide.length && (glide.across != across || glide.owner != owner)) {
    zx_ui_wheel_glide(INFINITY);
  }
  double speed = 0, place = glide.sent, to = place + pixels;
  if (glide.length && !glide.stuck) {
    place = glide_place(time, &speed);
    to = glide.to + pixels;
  }
  double way = to - place, length = glide_length(way), bound = way / speed * 2.5;
  if (bound > 0) {
    length = fmin(length, bound);
  }
  glide.owner = owner;
  glide.kind = latch.kind;
  glide.across = across;
  glide.x = zx_ui.pointer.x;
  glide.y = zx_ui.pointer.y;
  glide.stuck = 0;
  glide.since = time;
  glide.length = length;
  glide.from = place;
  glide.to = to;
  glide.slope = way ? fmin(1000, fmax(-1000, speed * length / way)) : 0;
}

void zx_ui_resize(int width, int height) {
  if (width <= 0 || height <= 0 ||
      (width == zx_ui.viewport_w && height == zx_ui.viewport_h)) {
    return;
  }
  zx_ui.viewport_w = width;
  zx_ui.viewport_h = height;
  zx_ui.reveal_focus = 1;
  zx_ui_update();
}
