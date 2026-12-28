/* Frame callbacks belong to the optional UI host, without ZX instructions or
 * builtins. One snapshot dispatches before at most one reactive update per frame. */
#include "frames.h"
#include "events.h"
#include "heap.h"
#include "ui/internal.h"
#include "../ui/layout/images.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void zx_frames_add_transition(ZxUiFrames *frames, int node, int event,
                              int transition_types, int background) {
  if (frames->count == frames->capacity) {
    size_t capacity = frames->capacity ? frames->capacity * 2 : 8;
    ZxUiFrame *items = realloc(frames->items, capacity * sizeof *items);
    if (!items) {
      zx_error("cannot allocate UI frame callbacks");
    }
    frames->items = items;
    frames->capacity = capacity;
  }
  frames->items[frames->count++] =
      (ZxUiFrame){node, event, transition_types, background, 0, 0};
}

void zx_frames_add(ZxUiFrames *frames, int node, int event) {
  zx_frames_add_transition(frames, node, event, EVENT_ENTRY, 0);
}

/* A hidden page keeps running only the handlers marked for it. */
static int frame_runs(const Bundle *b, const ZxUiFrame *frame) {
  return (!zx_ui.hidden || frame->background) && ui_node_rendered(b, frame->node);
}

/* Whether the page has nothing beside NODE and what stands around it. */
static int whole_page(const Bundle *b, int node) {
  for (int parent = b->node[node].parent; parent >= 0;
       node = parent, parent = b->node[node].parent) {
    if (b->node[parent].nkids != 1) {
      return 0;
    }
  }
  return b->nrootkids == 1 && b->rootkids[0] == node;
}

int zx_frames_tell(const ZxUiFrames *frames, const Bundle *b) {
  for (size_t i = 0; i < frames->count; i++) {
    const ZxUiFrame *frame = &frames->items[i];
    if (frame->tells) {
      return whole_page(b, frame->node) && frame_runs(b, frame);
    }
  }
  return 0;
}

int zx_frames_background(const ZxUiFrames *frames, const Bundle *b) {
  for (size_t i = 0; i < frames->count; i++) {
    if (frames->items[i].background && ui_node_rendered(b, frames->items[i].node)) {
      return 1;
    }
  }
  return 0;
}

int zx_frames_pending(const ZxUiFrames *frames, const Bundle *b) {
  for (size_t i = 0; i < frames->count; i++) {
    if (ui_node_rendered(b, frames->items[i].node)) {
      return 1;
    }
  }
  return 0;
}

int zx_frames_delay(const ZxUiFrames *frames, const Bundle *b, double time,
                    int unknown) {
  int delay = -1;
  for (size_t i = 0; i < frames->count; i++) {
    const ZxUiFrame *frame = &frames->items[i];
    if (!frame_runs(b, frame)) {
      continue;
    }
    double remaining =
        frame->next_at > 0 ? fmax(0, ceil(frame->next_at - time)) : unknown;
    int next = remaining > 2147483647 ? 2147483647 : (int)remaining;
    if (delay < 0 || next < delay) {
      delay = next;
    }
  }
  return delay;
}

/* Paint-only translations leave the layout, clipping and input boxes in place.
 * Keep absolute offsets so repeated frames never accumulate rounding error. */
static int image_frame(Bundle *b, int index, ZxValue result) {
  Node *node = &b->node[index];
  if (node->tag != UI_TAG_img) {
    return ZX_FRAME_REBUILD;
  }
  AppImage *current = &node->image;
  ZxValue x = zx_ui_get(result, "offsetX"), y = zx_ui_get(result, "offsetY");
  float next_x = current->frame_x, next_y = current->frame_y;
  if (x.type != ZX_VOID || y.type != ZX_VOID) {
    if (x.type != ZX_NUMBER || y.type != ZX_NUMBER || !isfinite(x.number) ||
        !isfinite(y.number) || fabs(x.number) > 32767 || fabs(y.number) > 32767) {
      zx_error("image frame offsets require finite logical pixels within 32767");
    }
    next_x = (float)x.number;
    next_y = (float)y.number;
    result = zx_ui_get(result, "source");
  }
  int resource = current->resource;
  if (result.type != ZX_VOID) {
    AppImage next;
    if (!current->load || !zx_ui_image_resource(result, &next) ||
        next.load != current->load || next.source != current->source ||
        next.result != current->result) {
      return ZX_FRAME_REBUILD;
    }
    resource = next.resource;
  }
  Style *style = &b->style[node->style_id];
  int automatic = !current->sized &&
                  (!(style->flags & STYLE_WIDTH) || style->width_mode == STYLE_AUTO ||
                   !(style->flags & STYLE_HEIGHT) || style->height_mode == STYLE_AUTO ||
                   style->height_mode == STYLE_PERCENT);
  int source_changed = current->resource != resource;
  int known = current->natural_checked, known_w = current->natural_w,
      known_h = current->natural_h;
  if (source_changed) {
    current->natural_w = current->natural_h = current->natural_checked = 0;
  }
  AppImage source = *current;
  source.resource = resource;
  int measure_ready = automatic && layout_image_measure(&source);
  if (measure_ready) {
    current->natural_w = source.natural_w;
    current->natural_h = source.natural_h;
    current->natural_checked = source.natural_checked;
  }
  /* Pictures of one size, such as an animation's, never move the page. */
  int resized = !measure_ready || !known || source.natural_w != known_w ||
                source.natural_h != known_h;
  if (!measure_ready && next_x == current->frame_x && next_y == current->frame_y &&
      current->resource == resource) {
    return ZX_FRAME_IDLE;
  }
  // Keep integer scene bounds and the fractional remainder together. Round
  // absolute positions, never the change since the previous frame.
  int dx = (int)roundf(next_x) - (int)roundf(current->frame_x);
  int dy = (int)roundf(next_y) - (int)roundf(current->frame_y);
  current->frame_x = next_x;
  current->frame_y = next_y;
  current->resource = resource;
  int dirty = ZX_FRAME_IDLE;
  for (int i = 0; i < b->scene.nimage; i++) {
    AppImage *image = &b->scene.image[i];
    if (image->owner_node == index + 1) {
      image->frame_x = next_x;
      image->frame_y = next_y;
      image->x += dx;
      image->y += dy;
      image->resource = resource;
      dirty = ZX_FRAME_PAINT;
    }
  }
  return automatic && resized && (source_changed || measure_ready) ? ZX_FRAME_LAYOUT
                                                                   : dirty;
}

static void append_transition_types(ZxRuntime *r, ZxValue *out, ZxValue list) {
  if (list.type != ZX_ARRAY || !list.heap->length) {
    return;
  }
  if (out->type != ZX_ARRAY) {
    *out = zx_array(r, NULL, 0);
  }
  for (size_t i = 0; i < list.heap->length; i++) {
    ZxValue item = list.heap->items[i];
    if (item.type != ZX_STRING) {
      continue;
    }
    int exists = 0;
    for (size_t j = 0; j < out->heap->length; j++) {
      ZxValue prev = out->heap->items[j];
      if (prev.type == ZX_STRING && prev.heap->length == item.heap->length &&
          !memcmp(prev.heap->text, item.heap->text,
                  item.heap->length * sizeof *item.heap->text)) {
        exists = 1;
        break;
      }
    }
    if (!exists) {
      zx_set(r, *out, zx_number((double)out->heap->length), item);
    }
  }
}

static int more_changed(int changed, int mode) {
  /* A partial scroll paint cannot also publish an unrelated image repaint. */
  if ((changed == ZX_FRAME_PAINT && mode == ZX_FRAME_SCROLL) ||
      (changed == ZX_FRAME_SCROLL && mode == ZX_FRAME_PAINT)) {
    return ZX_FRAME_LAYOUT;
  }
  return changed < mode ? mode : changed;
}

static int requests_tree(ZxValue result) {
  return result.type != ZX_OBJECT && !(result.type == ZX_BOOLEAN && !result.number);
}

int zx_frames_call_with_types(const ZxUiFrames *frames, Bundle *b, ZxRuntime *r,
                              ZxValue events, double time, ZxFrameRequests *requests) {
  if (requests) {
    *requests = (ZxFrameRequests){zx_void(), zx_void()};
  }
  if (!isfinite(time) || time < 0) {
    zx_error("invalid UI frame timestamp");
  }
  if (!frames->count) {
    return 0;
  }
  /* Guest callbacks can replace the tree. Snapshot and root their values on
     the reusable VM stack before making the first call. */
  ZxScratch scratch;
  ZxValue *callbacks = zx_scratch_begin(r, &scratch, 2 + 5 * frames->count);
  callbacks[0] = events;
  callbacks[1] = zx_void();
  size_t count = 2;
  for (size_t i = 0; i < frames->count; i++) {
    if (frame_runs(b, &frames->items[i])) {
      int tslot = frames->items[i].transition_types;
      callbacks[count++] = events.heap->items[frames->items[i].event];
      callbacks[count++] = zx_number(frames->items[i].node);
      callbacks[count++] = zx_void();
      callbacks[count++] = tslot != EVENT_ENTRY && (size_t)tslot < events.heap->length
                               ? events.heap->items[tslot]
                               : zx_void();
      callbacks[count++] = zx_number((double)i);
    }
  }
  scratch.roots.count = count;
  /* Every callback observes the same mounted snapshot. Refresh bindings only
   * after all callbacks have published this frame's signal changes. */
  for (size_t i = 2; i < count; i += 5) {
    double start = zx_ui.frame_timing ? zx_frame_clock() : 0;
    callbacks[i + 2] = zx_event_call(r, callbacks[i], zx_number(time));
    if (zx_ui.frame_timing) {
      /* The callback can replace the mounted tree. Use its saved node number,
       * never an element ID or text from the replacement. */
      int rebuild = requests_tree(callbacks[i + 2]);
      if (rebuild || zx_frame_clock() - start >= 1) {
        char phase[48];
        snprintf(phase, sizeof phase, "%s-%d", rebuild ? "rebuild" : "callback",
                 (int)callbacks[i + 1].number);
        zx_ui_frame_span(phase, start);
      }
    }
  }
  /* Deadlines belong to this mounted callback, never to a replacement tree.
   * Missing metadata cancels the old promise and keeps display cadence. */
  for (size_t i = 2; i < count; i += 5) {
    ZxValue result = callbacks[i + 2];
    ZxValue next =
        result.type == ZX_OBJECT ? zx_ui_get(result, "nextFrame") : zx_void();
    if (next.type != ZX_VOID &&
        (next.type != ZX_NUMBER || !isfinite(next.number) || next.number < 0)) {
      zx_error("nextFrame requires a finite nonnegative monotonic timestamp");
    }
    if (events.heap == zx_ui.events.heap) {
      size_t j = (size_t)callbacks[i + 4].number;
      if (j < frames->count && frames->items[j].node == (int)callbacks[i + 1].number &&
          events.heap->items[frames->items[j].event].heap == callbacks[i].heap) {
        frames->items[j].next_at = next.type == ZX_NUMBER ? next.number : 0;
      }
    }
  }
  int changed = ZX_FRAME_IDLE;
  /* An ordinary request wins before any retained updates are attempted. */
  for (size_t i = 2; i < count; i += 5) {
    ZxValue result = callbacks[i + 2];
    if (requests_tree(result)) {
      changed = ZX_FRAME_REBUILD;
      if (requests) {
        append_transition_types(r, &callbacks[1], callbacks[i + 3]);
      }
    }
  }
  for (size_t i = 2; i < count; i += 5) {
    ZxValue result = callbacks[i + 2];
    if (changed == ZX_FRAME_REBUILD) {
      /* The rebuild gives other values anew. A scroll place exists only here. */
      if (result.type == ZX_OBJECT && events.heap == zx_ui.events.heap) {
        zx_ui_scroll_frame((int)callbacks[i + 1].number, result);
      }
      continue;
    }
    if (result.type == ZX_BOOLEAN && !result.number) {
      continue;
    }
    if (result.type == ZX_OBJECT) {
      ZxValue prepare = zx_ui_get(result, "prepare");
      size_t known = zx_ui_get(result, "nextFrame").type == ZX_NUMBER;
      ZxValue paint = zx_ui_get(result, "paint");
      if (paint.type == ZX_BOOLEAN && paint.number) {
        changed = more_changed(changed, ZX_FRAME_PAINT);
        known++;
      }
      if (prepare.type != ZX_VOID) {
        if (prepare.type != ZX_FUNCTION) {
          zx_error("prepare requires a function");
        }
        if (requests) {
          requests->prepare = prepare;
        }
        known++;
      }
      if (known && result.heap->length == known) {
        continue;
      }
    }
    double dispatch = zx_ui.frame_timing ? zx_frame_clock() : 0;
    int mode = ZX_FRAME_REBUILD;
    if (result.type == ZX_OBJECT && events.heap == zx_ui.events.heap) {
      int index = (int)callbacks[i + 1].number;
      ZxValue binding = zx_ui_get(result, "bindings");
      int covered = 0;
      if (binding.type == ZX_BOOLEAN && binding.number) {
        for (int ancestor = b->node[index].parent; ancestor >= 0 && !covered;
             ancestor = b->node[ancestor].parent) {
          for (size_t j = 2; j < count; j += 5) {
            if ((int)callbacks[j + 1].number == ancestor &&
                callbacks[j + 2].type == ZX_OBJECT) {
              ZxValue parent_binding = zx_ui_get(callbacks[j + 2], "bindings");
              covered = parent_binding.type == ZX_BOOLEAN && parent_binding.number;
              if (covered) {
                break;
              }
            }
          }
        }
      }
      if (covered) {
        continue;
      }
      ZxRoots roots = {r->roots, &result, 1};
      r->roots = &roots;
      mode = zx_ui_bindings_frame(index, result);
      if (mode < 0) {
        mode = zx_ui_transform_frame(index, result);
      }
      if (mode < 0) {
        mode = zx_ui_scene3d_frame(index, result);
      }
      if (mode < 0) {
        mode = zx_ui_scroll_frame(index, result);
      }
      if (mode < 0) {
        mode = zx_ui_text_frame(index, result) ? ZX_FRAME_LAYOUT
                                               : image_frame(b, index, result);
      }
      r->roots = roots.parent;
    }
    if (zx_ui.frame_timing && mode >= ZX_FRAME_LAYOUT) {
      char phase[48];
      snprintf(phase, sizeof phase, "%s-%d",
               mode == ZX_FRAME_LAYOUT ? "request-layout" : "request-tree",
               (int)callbacks[i + 1].number);
      zx_ui_frame_span(phase, dispatch);
    }
    changed = more_changed(changed, mode);
  }
  if (requests) {
    requests->types = callbacks[1];
  }
  /* A rebuild can preempt a scene update after the callback has advanced
   * its clock. Reconstruct that canvas even if its memo token is unchanged. */
  if (changed == ZX_FRAME_REBUILD && events.heap == zx_ui.events.heap) {
    for (size_t i = 2; i < count; i += 5) {
      int index = (int)callbacks[i + 1].number;
      ZxValue result = callbacks[i + 2];
      if (b->node[index].scene3d && !(result.type == ZX_BOOLEAN && !result.number)) {
        zx_ui_invalidate_regions(index);
      }
    }
  }
  /* Retained bindings can replace a callback without replacing the events
   * array. A different callback has not made the old callback's promise. */
  if (events.heap == zx_ui.events.heap) {
    for (size_t i = 2; i < count; i += 5) {
      size_t j = (size_t)callbacks[i + 4].number;
      if (j < frames->count && frames->items[j].node == (int)callbacks[i + 1].number &&
          events.heap->items[frames->items[j].event].heap != callbacks[i].heap) {
        frames->items[j].next_at = 0;
      }
    }
  }
  zx_scratch_end(r, &scratch);
  return changed;
}

int zx_frames_call(const ZxUiFrames *frames, Bundle *b, ZxRuntime *r, ZxValue events,
                   double time) {
  return zx_frames_call_with_types(frames, b, r, events, time, NULL);
}

double zx_frame_clock(void) {
  struct timespec time;
  if (clock_gettime(CLOCK_MONOTONIC, &time)) {
    zx_error("cannot read UI frame clock");
  }
  return time.tv_sec * 1000.0 + time.tv_nsec / 1000000.0;
}

void zx_frames_dispose(ZxUiFrames *frames) {
  free(frames->items);
  *frames = (ZxUiFrames){0};
}
