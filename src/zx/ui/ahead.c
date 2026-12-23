#include "internal.h"
#include "../../ui/layout/internal.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* An animation can say where its element will be in the next moments. The render
 * thread then keeps the element moving while the program is busy. The program
 * stays the only owner: the positions travel with the scene and die with it. */

/* Input can wait this long behind a busy program and still finds the places that
 * were on screen when it happened. */
enum { PAST_WINDOW = 1000 };

typedef struct {
  double time;
  FrameStyle style;
} Sample;

typedef struct {
  int node;
  size_t count, capacity;
  Sample *samples;
  uint64_t owners;
} Track;

typedef struct {
  Track *items;
  size_t count, capacity;
} Tracks;

static Tracks tracks, prior;
static AppAhead published;
static AppMotion *motions;
static AppPose *poses;
static size_t motion_capacity, pose_capacity;

static void *grown(void *list, size_t *capacity, size_t count, size_t size) {
  if (count <= *capacity) {
    return list;
  }
  size_t next = *capacity ? *capacity * 2 : 8;
  next = next < count ? count : next;
  list = realloc(list, next * size);
  if (!list) {
    zx_error("cannot allocate animation positions");
  }
  *capacity = next;
  return list;
}

static Track *find(Tracks *list, int node) {
  for (size_t i = 0; i < list->count; i++) {
    if (list->items[i].node == node) {
      return &list->items[i];
    }
  }
  return NULL;
}

static Track *add(int node) {
  size_t old = tracks.capacity;
  tracks.items =
      grown(tracks.items, &tracks.capacity, tracks.count + 1, sizeof *tracks.items);
  if (tracks.capacity > old) {
    memset(tracks.items + old, 0, (tracks.capacity - old) * sizeof *tracks.items);
  }
  Track *track = &tracks.items[tracks.count++];
  track->node = node;
  track->count = 0;
  zx_ui.bundle->node[node].ahead = 1;
  return track;
}

static void drop(Track *track) {
  zx_ui.bundle->node[track->node].ahead = 0;
  /* Swap the lists so that each entry keeps its own storage. */
  Track last = tracks.items[--tracks.count];
  tracks.items[tracks.count] = *track;
  *track = last;
}

static void append(Track *track, ZxValue list) {
  for (size_t i = 0; i < list.heap->length; i++) {
    ZxValue item = list.heap->items[i], time = zx_ui_get(item, "time");
    Sample next = {0};
    if (time.type != ZX_NUMBER || !isfinite(time.number) ||
        !zx_ui_frame_style(item, &next.style)) {
      zx_error("ahead requires a time with a transform or an opacity");
    }
    next.time = time.number;
    if (track->count && next.time <= track->samples[track->count - 1].time) {
      zx_error("ahead requires rising times");
    }
    track->samples = grown(track->samples, &track->capacity, track->count + 1,
                           sizeof *track->samples);
    track->samples[track->count++] = next;
  }
}

/* Keep the places TRACK has had lately, up to END. */
static void keep_past(Track *track, double end) {
  size_t from = 0, to = 0;
  while (to < track->count && track->samples[to].time < end) {
    to++;
  }
  while (from + 1 < to &&
         track->samples[from + 1].time <= zx_ui.frame_time - PAST_WINDOW) {
    from++;
  }
  track->count = to - from;
  memmove(track->samples, track->samples + from, track->count * sizeof *track->samples);
}

int zx_ui_ahead_read(int index, ZxValue source) {
  ZxValue all = zx_ui_get(source, "ahead"), more = zx_ui_get(source, "aheadMore");
  Track *track = find(&tracks, index);
  int had = track != NULL;
  if (all.type == ZX_ARRAY && all.heap->length) {
    track = track ? track : add(index);
    ZxValue first = zx_ui_get(all.heap->items[0], "time");
    keep_past(track, first.type == ZX_NUMBER ? fmin(first.number, zx_ui.frame_time)
                                             : zx_ui.frame_time);
    append(track, all);
  } else if (more.type == ZX_ARRAY && track) {
    keep_past(track, INFINITY);
    append(track, more);
  } else if (track) {
    drop(track);
    track = NULL;
  }
  if (track) {
    ZxValue owners = zx_ui_get(source, "aheadOwners");
    track->owners = owners.type == ZX_NUMBER && owners.number >= 0 &&
                            owners.number < (double)(UINT64_C(1) << APP_MOTION_OWNERS)
                        ? (uint64_t)owners.number
                        : 0;
  }
  return had || track;
}

void zx_ui_ahead_rebuild(void) {
  Tracks old = prior;
  prior = tracks;
  tracks = old;
  tracks.count = 0;
}

void zx_ui_ahead_keep(int previous, int index) {
  Track *from = find(&prior, previous);
  zx_ui.bundle->node[index].ahead = 0;
  if (from) {
    Track *to = add(index);
    to->samples = grown(to->samples, &to->capacity, from->count, sizeof *to->samples);
    memcpy(to->samples, from->samples, from->count * sizeof *to->samples);
    to->count = from->count;
    to->owners = from->owners;
  }
}

static AppPose pose_of(const Node *node, const Style *style, double time) {
  AppPose pose = {.time = time, .opacity = style->opacity_set ? style->opacity : 1};
  memcpy(pose.transform, node->transform, sizeof pose.transform);
  return pose;
}

static int same_place(const AppPose *a, const AppPose *b) {
  return a->opacity == b->opacity &&
         !memcmp(a->transform, b->transform, sizeof a->transform);
}

/* Give SCENE the positions that follow it. Views at rest have none. */
void zx_ui_ahead_publish(App *scene) {
  size_t used = 0, count = 0;
  Bundle *b = zx_ui.bundle;
  for (size_t i = 0; i < tracks.count; i++) {
    const Track *track = &tracks.items[i];
    const Node *node = &b->node[track->node];
    const Style *style = &b->style[node->style_id];
    if (!node->transformed) {
      continue;
    }
    poses = grown(poses, &pose_capacity, used + track->count + 1, sizeof *poses);
    AppPose *list = poses + used;
    list[0] = pose_of(node, style, zx_ui.scene_time);
    size_t kept = 0, seen = 0;
    for (size_t j = 0; j < track->count; j++) {
      const Sample *sample = &track->samples[j];
      if (sample->time <= zx_ui.scene_time) {
        continue;
      }
      AppPose *next = &list[++seen];
      *next = list[0];
      next->time = sample->time;
      if (sample->style.moved) {
        ui_layout_transform_at(b, track->node, sample->style.transform,
                               sample->style.percent, next->transform);
      }
      if (sample->style.faded) {
        next->opacity = sample->style.opacity;
      }
      if (!same_place(next, next - 1)) {
        kept = seen;
      }
    }
    if (kept) {
      motions = grown(motions, &motion_capacity, count + 1, sizeof *motions);
      motions[count++] = (AppMotion){
          .index = track->node + 1, .count = (int)kept + 1, .owners = track->owners};
      used += kept + 1;
    }
  }
  /* The list of positions may have moved while it grew. */
  const AppPose *at = poses;
  for (size_t i = 0; i < count; i++) {
    motions[i].pose = at;
    at += motions[i].count;
  }
  published =
      (AppAhead){.time = zx_ui.scene_time, .count = (int)count, .motion = motions};
  published.slides = zx_ui_pan_ahead(&published.slide);
  scene->ahead = &published;
}

static void place(App *scene, int index, const float transform[6]) {
  Node *node = &zx_ui.bundle->node[index];
  for (int j = 0; j < scene->npaint; j++) {
    AppPaint *paint = &scene->paint[j];
    if (paint->kind == PaintTransformBegin && paint->index == index + 1 &&
        !memcmp(paint->transform, node->transform, sizeof paint->transform)) {
      memcpy(paint->transform, transform, sizeof paint->transform);
    }
  }
  memcpy(node->transform, transform, sizeof node->transform);
}

/* The scene is newer than TIME: take the views back to where they were. */
static void touch_past(App *scene, double time) {
  for (size_t i = 0; i < tracks.count; i++) {
    const Track *track = &tracks.items[i];
    size_t next = 0;
    while (next < track->count && track->samples[next].time <= time) {
      next++;
    }
    if (!next || !zx_ui.bundle->node[track->node].transformed) {
      continue;
    }
    AppPose around[2];
    int count = next < track->count ? 2 : 1, moved = 1;
    for (int j = 0; j < count; j++) {
      const Sample *sample = &track->samples[next - 1 + j];
      moved &= sample->style.moved;
      around[j] = (AppPose){.time = sample->time};
      if (moved) {
        ui_layout_transform_at(zx_ui.bundle, track->node, sample->style.transform,
                               sample->style.percent, around[j].transform);
      }
    }
    if (moved) {
      place(scene, track->node, app_motion_at(around, count, time).transform);
    }
  }
}

/* Put the moving views where the person saw them at TIME, before a press is
 * matched with an element. */
void zx_ui_ahead_touch(double time) {
  App *scene = &zx_ui.bundle->scene;
  zx_ui_pan_seen(time);
  if (time < zx_ui.scene_time) {
    touch_past(scene, time);
  } else if (time > zx_ui.scene_time) {
    zx_ui_ahead_publish(scene);
    for (int i = 0; i < scene->ahead->count; i++) {
      const AppMotion *motion = &scene->ahead->motion[i];
      place(scene, motion->index - 1,
            app_motion_at(motion->pose, motion->count, time).transform);
    }
  }
  /* Until the next layout the scene now shows that moment. */
  zx_ui.scene_time = time;
}

void zx_ui_press_time(double time) {
  /* The web has no time here; its window does not move views on. */
  if (zx_ui.bundle && time > 0) {
    zx_ui_ahead_touch(time);
  }
}

static void release(Tracks *list) {
  for (size_t i = 0; i < list->capacity; i++) {
    free(list->items[i].samples);
  }
  free(list->items);
  *list = (Tracks){0};
}

void zx_ui_ahead_dispose(void) {
  release(&tracks);
  release(&prior);
  free(motions);
  free(poses);
  motions = NULL;
  poses = NULL;
  motion_capacity = pose_capacity = 0;
}
