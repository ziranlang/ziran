/* Frame callbacks belong to the optional UI host, without ZX instructions or
 * builtins. One snapshot dispatches before at most one reactive update per frame. */
#include "frames.h"
#include "events.h"
#include "../ui/tree.h"
#include <math.h>
#include <stdlib.h>
#include <time.h>

static int rendered(const Bundle *b, int node) {
  for (int i = 0; i < b->nrootkids; i++) {
    if (ui_node_rendered(b, b->rootkids[i], node)) {
      return 1;
    }
  }
  return 0;
}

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
    if (rendered(b, frames->items[i].node)) {
      return 1;
    }
  }
  return 0;
}

int zx_frames_call(const ZxUiFrames *frames, const Bundle *b, ZxRuntime *r,
                   ZxValue events, double time) {
  if (!isfinite(time) || time < 0) {
    zx_error("invalid UI frame timestamp");
  }
  if (!frames->count) {
    return 0;
  }
  /* Guest callbacks can replace the tree. Snapshot and root their values on
     the reusable VM stack before making the first call. */
  ZxStackChunk *stack = r->stack;
  size_t used = stack ? stack->used : 0;
  ZxValue *callbacks = zx_stack_values(r, frames->count);
  size_t count = 0;
  for (size_t i = 0; i < frames->count; i++) {
    if (rendered(b, frames->items[i].node)) {
      callbacks[count++] = events.heap->items[frames->items[i].event];
    }
  }
  ZxRoots roots = {r->roots, callbacks, count};
  r->roots = &roots;
  int changed = 0;
  for (size_t i = 0; i < count; i++) {
    ZxValue result = zx_event_call(r, callbacks[i], zx_number(time));
    if (result.type != ZX_BOOLEAN || result.number) {
      changed = 1;
    }
  }
  r->roots = roots.parent;
  r->stack = stack ? stack : r->stack_base;
  r->stack->used = used;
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
