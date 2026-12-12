/* Frame callbacks belong to the optional UI host, without ZX instructions or
 * builtins. One snapshot dispatches before at most one reactive update per frame. */
#include "frames.h"
#include "events.h"
#include "heap.h"
#include "ui/internal.h"
#include <math.h>
#include <stdlib.h>
#include <time.h>

void zx_frames_add(ZxUiFrames *frames, int node, int event) {
  if (frames->count == frames->capacity) {
    size_t capacity = frames->capacity ? frames->capacity * 2 : 8;
    ZxUiFrame *items = realloc(frames->items, capacity * sizeof *items);
    if (!items) {
      zx_error("cannot allocate UI frame callbacks");
    }
    frames->items = items;
    frames->capacity = capacity;
  }
  frames->items[frames->count++] = (ZxUiFrame){node, event};
}

int zx_frames_pending(const ZxUiFrames *frames, const Bundle *b) {
  for (size_t i = 0; i < frames->count; i++) {
    if (ui_node_rendered(b, frames->items[i].node)) {
      return 1;
    }
  }
  return 0;
}

/* A live image can publish new pixels without changing the box, clipping,
 * source rectangle or tint. Track the owning node, since two elements may
 * show the same handle and animate independently. */
static int image_frame(Bundle *b, int index, ZxValue result) {
  Node *node = &b->node[index];
  AppImage next;
  if (node->tag != UI_TAG_img || !node->image.load ||
      !zx_ui_image_resource(result, &next) || next.load != node->image.load ||
      next.source != node->image.source || next.result != node->image.result) {
    return ZX_FRAME_REBUILD;
  }
  if (node->image.resource == next.resource) {
    return ZX_FRAME_IDLE;
  }
  node->image.resource = next.resource;
  int dirty = ZX_FRAME_IDLE;
  for (int i = 0; i < b->scene.nimage; i++) {
    AppImage *image = &b->scene.image[i];
    if (image->owner_node == index + 1) {
      image->resource = next.resource;
      dirty = ZX_FRAME_PAINT;
    }
  }
  return dirty;
}

int zx_frames_call(const ZxUiFrames *frames, Bundle *b, ZxRuntime *r, ZxValue events,
                   double time) {
  if (!isfinite(time) || time < 0) {
    zx_error("invalid UI frame timestamp");
  }
  if (!frames->count) {
    return 0;
  }
  /* Guest callbacks can replace the tree. Snapshot and root their values on
     the reusable VM stack before making the first call. */
  ZxScratch scratch;
  ZxValue *callbacks = zx_scratch_begin(r, &scratch, 1 + 2 * frames->count);
  callbacks[0] = events;
  size_t count = 1;
  for (size_t i = 0; i < frames->count; i++) {
    if (ui_node_rendered(b, frames->items[i].node)) {
      callbacks[count++] = events.heap->items[frames->items[i].event];
      callbacks[count++] = zx_number(frames->items[i].node);
    }
  }
  scratch.roots.count = count;
  int changed = ZX_FRAME_IDLE;
  for (size_t i = 1; i < count; i += 2) {
    ZxValue result = zx_event_call(r, callbacks[i], zx_number(time));
    if (changed == ZX_FRAME_REBUILD || (result.type == ZX_BOOLEAN && !result.number)) {
      continue;
    }
    int mode = ZX_FRAME_REBUILD;
    if (result.type == ZX_OBJECT && events.heap == zx_ui.events.heap) {
      mode = image_frame(b, (int)callbacks[i + 1].number, result);
    }
    if (changed < mode) {
      changed = mode;
    }
  }
  zx_scratch_end(r, &scratch);
  return changed;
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
