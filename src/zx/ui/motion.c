#include "internal.h"
#include "../../ui/css/motion.h"
#include "../../ui/css/border.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct Transition {
  struct Transition *next;
  unsigned property;
  CssTransition timing;
  CssMotionValue from, to, reverse_to;
  double start, factor;
} Transition;

typedef struct Animation {
  struct Animation *next;
  CssAnimation spec;
  const CssAnimationFrames *keyframes;
  double start, hold;
} Animation;

typedef struct MotionNode {
  struct MotionNode *next;
  uint64_t identity;
  unsigned generation;
  int style_id;
  Style base;
  Transition *transitions;
  Animation *animations;
} MotionNode;

/* A transition rule retains even static nodes. Keep gallery-sized trees
 * from walking long chains of separately allocated styles on every refresh. */
enum { MOTION_BUCKETS = 1024 };

static MotionNode *buckets[MOTION_BUCKETS];
static MotionNode *pending[BUNDLE_MAX_NODE];
static int pending_count, tracked_count;
static unsigned generation;

static void *allocate(size_t size) {
  void *value = calloc(1, size);
  if (!value) {
    zx_error("cannot allocate UI motion state");
  }
  return value;
}

static uint64_t identity_part(uint64_t hash, unsigned char value) {
  return (hash ^ value) * UINT64_C(1099511628211);
}

static uint64_t node_identity(uint64_t parent, const Node *node, unsigned sibling) {
  uint64_t hash = identity_part(parent, node->tag);
  if (node->key && *node->key) {
    hash = identity_part(hash, 'k');
    for (const unsigned char *p = (const unsigned char *)node->key; *p; p++) {
      hash = identity_part(hash, *p);
    }
  } else {
    hash = identity_part(hash, 'i');
    for (unsigned i = 0; i < sizeof sibling; i++) {
      hash = identity_part(hash, (sibling >> (8 * i)) & 255);
    }
  }
  return identity_part(hash, 0);
}

static double transition_progress(const Transition *transition, double now) {
  if (now < transition->start) {
    return 0;
  }
  if (now >= transition->start + transition->timing.duration) {
    return 1;
  }
  return css_easing_value(&transition->timing.easing,
                          (now - transition->start) / transition->timing.duration, 0);
}

static void update_transition(MotionNode *node, const Style *base, unsigned property,
                              double now) {
  Transition **entry = &node->transitions;
  while (*entry && (*entry)->property != property) {
    entry = &(*entry)->next;
  }
  Transition *previous = *entry;
  CssTransition timing;
  if (!css_motion_transition(base->motion, property, &timing)) {
    if (previous) {
      *entry = previous->next;
      free(previous);
    }
    return;
  }
  CssMotionValue old = css_motion_get(&node->base, property),
                 to = css_motion_get(base, property);
  if (css_motion_equal(old, to)) {
    return;
  }
  CssMotionValue from = old, reverse_to = old;
  double factor = 1;
  if (previous) {
    double progress = transition_progress(previous, now);
    from = css_motion_interpolate(property, previous->from, previous->to, progress);
    if (css_motion_equal(previous->reverse_to, to)) {
      factor = fmin(1, fabs(progress * previous->factor + 1 - previous->factor));
      reverse_to = previous->to;
      timing.duration *= factor;
      if (timing.delay < 0) {
        timing.delay *= factor;
      }
    }
    *entry = previous->next;
    free(previous);
  }
  if (timing.duration + timing.delay <= 0 || css_motion_equal(from, to) ||
      !css_motion_interpolable(property, from, to)) {
    return;
  }
  Transition *transition = allocate(sizeof *transition);
  *transition = (Transition){.next = *entry,
                             .property = property,
                             .timing = timing,
                             .from = from,
                             .to = to,
                             .reverse_to = reverse_to,
                             .start = now + timing.delay,
                             .factor = factor};
  *entry = transition;
}

static void free_animations(Animation *animation) {
  while (animation) {
    Animation *next = animation->next;
    free(animation);
    animation = next;
  }
}

static void update_animations(MotionNode *node, const Style *style, double now) {
  if (style->motion == node->base.motion &&
      style->animation_frames == node->base.animation_frames) {
    return;
  }
  Animation *old = node->animations;
  node->animations = NULL;
  Animation **tail = &node->animations;
  for (const CssAnimationFrames *frames = style->animation_frames; frames;
       frames = frames->next) {
    CssAnimation spec = css_motion_animation(style->motion, frames->index);
    Animation **match = &old;
    while (*match && (strcmp((*match)->spec.name, spec.name) ||
                      strcmp((*match)->spec.scope, spec.scope))) {
      match = &(*match)->next;
    }
    Animation *animation = *match;
    if (animation) {
      *match = animation->next;
      if (spec.paused && !animation->spec.paused) {
        animation->hold = now - animation->start;
      } else if (!spec.paused && animation->spec.paused) {
        animation->start = now - animation->hold;
      }
    } else {
      animation = allocate(sizeof *animation);
      animation->start = now;
    }
    animation->keyframes = frames;
    animation->spec = spec;
    animation->next = NULL;
    *tail = animation;
    tail = &animation->next;
  }
  free_animations(old);
}

static void sample_property(const MotionNode *node, const Animation *animation,
                            unsigned property, double progress, int before,
                            Style *style) {
  uint64_t bit = UINT64_C(1) << property;
  const CssKeyframe *a = NULL, *b = NULL;
  for (size_t i = 0; i < animation->keyframes->count; i++) {
    const CssKeyframe *frame = &animation->keyframes->frames[i];
    if (!(frame->properties & bit)) {
      continue;
    }
    if (frame->position <= progress) {
      a = frame;
    } else {
      b = frame;
      break;
    }
  }
  if (!a && !b) {
    return;
  }
  double start = a ? a->position : 0, end = b ? b->position : 1;
  double segment = end > start ? (progress - start) / (end - start) : 0;
  const CssEasing *easing =
      a && a->custom_easing ? &a->easing : &animation->spec.easing;
  CssMotionValue from = css_motion_get(a ? &a->style : &node->base, property);
  CssMotionValue to = css_motion_get(b ? &b->style : &node->base, property);
  CssMotionValue value =
      end > start ? css_motion_interpolate(property, from, to,
                                           css_easing_value(easing, segment, before))
                  : from;
  css_motion_set(style, property, value);
}

static int sample_node(MotionNode *node, double now, Style *style) {
  int pending_motion = 0;
  *style = node->base;
  for (const Animation *animation = node->animations; animation;
       animation = animation->next) {
    int before, running;
    double progress;
    double elapsed = animation->spec.paused ? animation->hold : now - animation->start;
    if (css_animation_progress(&animation->spec.timing, elapsed, &progress, &before,
                               &running)) {
      uint64_t properties = 0;
      for (size_t i = 0; i < animation->keyframes->count; i++) {
        properties |= animation->keyframes->frames[i].properties;
      }
      properties &= ~node->base.animation_important;
      for (unsigned property = 0; properties; property++, properties >>= 1) {
        if (properties & 1) {
          sample_property(node, animation, property, progress, before, style);
        }
      }
    }
    pending_motion |= running && !animation->spec.paused;
  }
  Transition **entry = &node->transitions;
  while (*entry) {
    Transition *transition = *entry;
    if (now >= transition->start + transition->timing.duration) {
      *entry = transition->next;
      free(transition);
      continue;
    }
    double progress = transition_progress(transition, now);
    css_motion_set(style, transition->property,
                   css_motion_interpolate(transition->property, transition->from,
                                          transition->to, progress));
    pending_motion = 1;
    entry = &transition->next;
  }
  return pending_motion;
}

static void release_node(MotionNode *node) {
  free_animations(node->animations);
  while (node->transitions) {
    Transition *next = node->transitions->next;
    free(node->transitions);
    node->transitions = next;
  }
  free(node);
}

/* A label-free button with its own background and independently colored
 * children has no consumer for its foreground. Keep the transition and its
 * start time for reversals and later restyles, without requesting frames. */
static int unused_foreground(const Bundle *bundle, const Node *item,
                             const MotionNode *node) {
  const Style *style = &node->base;
  if (item->tag != UI_TAG_button || item->text_length || !item->nkids ||
      node->animations || !node->transitions || node->transitions->next ||
      style->native_appearance || !(style->flags & STYLE_BG) ||
      !(style->flags & STYLE_DISPLAY) || style->display != STYLE_DISPLAY_FLEX ||
      style->outline || style->shadows.count || style->background_gradient ||
      !(css_motion_properties("color") &
        (UINT64_C(1) << node->transitions->property))) {
    return 0;
  }
  for (int side = 0; side < 4; side++) {
    if (css_border_width(style, side)) {
      return 0;
    }
  }
  for (int i = 0; i < item->nkids; i++) {
    const Node *child = &bundle->node[item->kids[i]];
    const Style *face = &bundle->style[child->style_id];
    if (!(face->flags & STYLE_COLOR) || face->motion || child->inline_object) {
      return 0;
    }
  }
  return 1;
}

/* A retained edit can touch bindings, their selector relatives, and frame
 * styles between samples. Accumulate all such writes until the next refresh. */
enum { BASE_DIRTY = 1, SAMPLED = 2 };

static unsigned char state[BUNDLE_MAX_NODE];

void zx_ui_motion_invalidate(int index) {
  state[index] |= BASE_DIRTY;
}

int zx_ui_motion_restore_needed(int index) {
  return state[index] & SAMPLED;
}

/* A retained binding verifies tag, key, parent, order and style slot.
 * Keep the identity even when display:none retires its motion state. */
static uint64_t identities[BUNDLE_MAX_NODE];
static MotionNode *mounted[BUNDLE_MAX_NODE];
static int mounted_count;

static int tracks_static;

static void update_node(int i, MotionNode *node, double now, int fresh, int compare) {
  Bundle *bundle = zx_ui.bundle;
  const Node *item = &bundle->node[i];
  Style *style = &bundle->style[item->style_id];
  if (fresh || (compare && memcmp(&node->base, style, sizeof *style))) {
    if (!fresh && (node->base.motion || style->motion)) {
      for (unsigned property = 0; property < CSS_MOTION_PROPERTIES; property++) {
        update_transition(node, style, property, now);
      }
    }
    update_animations(node, style, now);
    node->base = *style;
  }
  node->generation = generation;
  node->style_id = item->style_id;
  // Static nodes retain their base for future transitions. Their style is
  // already that exact base, so there is nothing to sample or copy back.
  state[i] = node->animations || node->transitions ? SAMPLED : 0;
  if (state[i] && sample_node(node, now, style) &&
      !unused_foreground(bundle, item, node)) {
    pending[pending_count++] = node;
  }
}

static void refresh_motion(double now, int retained) {
  Bundle *bundle = zx_ui.bundle;
  int transitions = css_has_transition_rules(), relevant = transitions;
  int reuse = retained && mounted_count == bundle->nnode;
  mounted_count = 0;
  for (int i = 0; i < bundle->nnode && !relevant; i++) {
    relevant = bundle->style[bundle->node[i].style_id].motion != NULL;
  }
  if (!relevant && !generation) {
    return;
  }
  static unsigned siblings[BUNDLE_MAX_NODE + 1];
  static unsigned char displayed[BUNDLE_MAX_NODE];
  mounted_count = bundle->nnode;
  tracks_static = transitions;
  if (!reuse) {
    memset(siblings, 0, ((size_t)bundle->nnode + 1) * sizeof *siblings);
  }
  pending_count = 0;
  int unmatched = tracked_count;
  tracked_count = 0;
  generation++;
  for (int i = 0; i < bundle->nnode; i++) {
    const Node *item = &bundle->node[i];
    if (!reuse) {
      uint64_t parent =
          item->parent < 0 ? UINT64_C(14695981039346656037) : identities[item->parent];
      identities[i] = node_identity(parent, item, siblings[item->parent + 1]++);
    }
    uint64_t identity = identities[i];
    Style *style = &bundle->style[item->style_id];
    displayed[i] =
        (item->parent < 0 || displayed[item->parent]) &&
        (!(style->flags & STYLE_DISPLAY) || style->display != STYLE_DISPLAY_NONE);
    if (!displayed[i] || (!style->motion && !transitions)) {
      state[i] = 0;
      mounted[i] = NULL;
      continue;
    }
    MotionNode **bucket = &buckets[identity % MOTION_BUCKETS];
    MotionNode *node = reuse ? mounted[i] : NULL;
    if (!node || node->generation == generation) {
      node = *bucket;
      while (node && (node->identity != identity || node->generation == generation)) {
        if (node->identity == identity) {
          /* Duplicate keys need the ordinary per-generation match order. */
          mounted_count = 0;
        }
        node = node->next;
      }
    }
    int fresh = !node;
    if (fresh) {
      node = allocate(sizeof *node);
      node->identity = identity;
      node->next = *bucket;
      *bucket = node;
    } else {
      unmatched--;
    }
    tracked_count++;
    mounted[i] = node;
    /* A retained base can stay untouched while an animation or transition
     * continues to advance. Sampling below still uses the current time. */
    int compare = !reuse || (state[i] & BASE_DIRTY) ||
                  node->style_id != item->style_id || style->motion ||
                  node->base.motion;
    update_node(i, node, now, fresh, compare);
  }
  /* Each previous entry is matched at most once per generation. A stable
   * tree needs no second walk through the hash chains to find removals. */
  for (int i = 0; unmatched && i < MOTION_BUCKETS; i++) {
    MotionNode **entry = &buckets[i];
    while (*entry) {
      MotionNode *node = *entry;
      if (node->generation != generation) {
        *entry = node->next;
        release_node(node);
        unmatched--;
      } else {
        entry = &node->next;
      }
    }
  }
  if (!relevant) {
    generation = 0;
  }
}

void zx_ui_motion_refresh(double now) {
  refresh_motion(now, 0);
}

void zx_ui_motion_restyle(double now) {
  refresh_motion(now, 1);
}

/* Tree restyles invalidate every binding, cascade and frame write. When
 * transition rules already track all visible nodes, only a visibility
 * change can alter membership. Validate before advancing any timeline. */
void zx_ui_motion_apply_edits(double now) {
  Bundle *bundle = zx_ui.bundle;
  if (!tracks_static || !css_has_transition_rules() || mounted_count != bundle->nnode) {
    zx_ui_motion_restyle(now);
    return;
  }
  /* A single leaf can join or leave without changing any other node's
   * visibility. Validate the entire edit before mutating the bucket or
   * retiring pending transitions. Multiple changes can share a key. */
  int leaf = -1;
  MotionNode **slot = NULL;
  for (int i = 0; i < bundle->nnode; i++) {
    if (!(state[i] & BASE_DIRTY)) {
      continue;
    }
    const Node *item = &bundle->node[i];
    const Style *style = &bundle->style[item->style_id];
    int visible =
        (item->parent < 0 || mounted[item->parent]) &&
        (!(style->flags & STYLE_DISPLAY) || style->display != STYLE_DISPLAY_NONE);
    if (visible == (mounted[i] != NULL)) {
      if (!visible || mounted[i]->style_id == item->style_id) {
        continue;
      }
    } else if (!item->nkids && leaf < 0) {
      uint64_t identity = identities[i];
      slot = &buckets[identity % MOTION_BUCKETS];
      while (*slot && (*slot)->identity != identity) {
        slot = &(*slot)->next;
      }
      /* An already mounted sibling with the same key needs the full
       * generation's match order, even when this leaf was hidden. */
      if (*slot == mounted[i]) {
        leaf = i;
        continue;
      }
    }
    zx_ui_motion_restyle(now);
    return;
  }
  pending_count = 0;
  int fresh = -1;
  if (leaf >= 0) {
    if (mounted[leaf]) {
      MotionNode *removed = mounted[leaf];
      *slot = removed->next;
      mounted[leaf] = NULL;
      tracked_count--;
      release_node(removed);
    } else {
      MotionNode *added = allocate(sizeof *added);
      added->identity = identities[leaf];
      *slot = mounted[leaf] = added;
      tracked_count++;
      fresh = leaf;
    }
  }
  for (int i = 0; i < bundle->nnode; i++) {
    if (state[i]) {
      if (mounted[i]) {
        update_node(i, mounted[i], now, i == fresh, state[i] & BASE_DIRTY);
      } else {
        state[i] = 0;
      }
    }
  }
}

int zx_ui_motion_sample(double now) {
  int next = 0, changed = 0;
  for (int i = 0; i < pending_count; i++) {
    MotionNode *node = pending[i];
    Style sampled;
    if (sample_node(node, now, &sampled)) {
      pending[next++] = node;
    }
    Style *current = &zx_ui.bundle->style[node->style_id];
    if (memcmp(current, &sampled, sizeof sampled)) {
      *current = sampled;
      changed = 1;
    }
  }
  pending_count = next;
  return changed;
}

int zx_ui_motion_pending(void) {
  return pending_count != 0;
}

void zx_ui_motion_dispose(void) {
  for (int i = 0; i < MOTION_BUCKETS; i++) {
    while (buckets[i]) {
      MotionNode *next = buckets[i]->next;
      release_node(buckets[i]);
      buckets[i] = next;
    }
  }
  pending_count = 0;
  tracked_count = 0;
  memset(state, 0, sizeof state);
  mounted_count = 0;
  generation = 0;
}
