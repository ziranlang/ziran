#include "bounds.h"
#include "css/border.h"
#include "scroll.h"
#include "tree.h"
#include <stdlib.h>
#include <string.h>

static uint32_t id_hash(const char *id) {
  uint32_t hash = 2166136261u;
  for (const unsigned char *p = (const unsigned char *)id; *p; p++) {
    hash = (hash ^ *p) * 16777619u;
  }
  return hash;
}

static size_t *index_slot(UiBounds *cache, const char *id, uint32_t hash) {
  size_t mask = cache->index_capacity - 1;
  size_t at = hash & mask;
  while (cache->index[at]) {
    const UiMeasurement *item = &cache->items[cache->index[at] - 1];
    if (item->hash == hash && !strcmp(item->id, id)) {
      break;
    }
    at = (at + 1) & mask;
  }
  return &cache->index[at];
}

static void reindex(UiBounds *cache) {
  memset(cache->index, 0, cache->index_capacity * sizeof *cache->index);
  for (size_t i = 0; i < cache->count; i++) {
    const UiMeasurement *item = &cache->items[i];
    *index_slot(cache, item->id, item->hash) = i + 1;
  }
}

static UiMeasurement *measurement(UiBounds *cache, const char *id) {
  if (!cache->index_capacity || cache->count >= cache->index_capacity / 2) {
    size_t capacity = cache->index_capacity ? cache->index_capacity * 2 : 32;
    size_t *index = realloc(cache->index, capacity * sizeof *index);
    if (!index) {
      bundle_fatal("out of memory");
    }
    cache->index = index;
    cache->index_capacity = capacity;
    reindex(cache);
  }
  uint32_t hash = id_hash(id);
  size_t *slot = index_slot(cache, id, hash);
  if (*slot) {
    return &cache->items[*slot - 1];
  }
  if (cache->count == cache->capacity) {
    size_t capacity = cache->capacity ? cache->capacity * 2 : 16;
    UiMeasurement *items = realloc(cache->items, capacity * sizeof *items);
    if (!items) {
      bundle_fatal("out of memory");
    }
    cache->items = items;
    cache->capacity = capacity;
  }
  char *copy = strdup(id);
  if (!copy) {
    bundle_fatal("out of memory");
  }
  UiMeasurement *item = &cache->items[cache->count++];
  *item = (UiMeasurement){.id = copy, .hash = hash};
  *slot = cache->count;
  return item;
}

void ui_bounds_begin(UiBounds *cache, int scroll) {
  cache->indexed_nodes = 0;
  cache->scroll = scroll;
  for (size_t i = 0; i < cache->count; i++) {
    cache->items[i].read = 0;
    cache->items[i].requested = 0;
    cache->items[i].width_only = 0;
  }
}

void ui_bounds_probe(UiBounds *cache, const char *id) {
  if (strlen(id) > 128) {
    return;
  }
  UiMeasurement *item = measurement(cache, id);
  item->requested = 1;
  /* A read before remount already saw an absent element. Let that pass
   * settle normally. Never make an unmounted ID visible to an event. */
  if (!item->found && item->remember && !item->read) {
    item->predicted = 1;
  }
}

void ui_bounds_width_probe(UiBounds *cache, const char *id, int estimate) {
  if (strlen(id) > 128 || estimate < 0) {
    return;
  }
  UiMeasurement *item = measurement(cache, id);
  if (item->read || item->requested || item->duplicate) {
    /* An earlier binding or a second probe can observe the whole box. */
    item->width_only = 0;
    return;
  }
  item->width_only = item->requested = 1;
  if (!item->found) {
    if (!item->remember) {
      item->box = (UiBox){.width = estimate};
      item->details = (UiBoxDetails){0};
    }
    item->predicted = 1;
  }
}

int ui_bounds_read(UiBounds *cache, const char *id, UiBox *box) {
  UiMeasurement *item = measurement(cache, id);
  item->read = 1;
  if (!item->found && !item->predicted) {
    return 0;
  }
  *box = item->box;
  box->y -= cache->scroll;
  return 1;
}

UiBoxDetails ui_bounds_details(UiBounds *cache, const char *id) {
  return measurement(cache, id)->details;
}

static UiBoxDetails box_details(const Bundle *bundle, int index, AppClip box,
                                int mapped) {
  const Node *node = &bundle->node[index];
  UiBoxDetails out = {.offset_x = box.x, .offset_y = box.y};
  const Style *style = &bundle->style[node->style_id];
  for (int side = 0; side < 4; side++) {
    out.border[side] = css_border_width(style, side);
  }
  out.scroll_width = box.w - out.border[1] - out.border[3];
  out.scroll_height = box.h - out.border[0] - out.border[2];
  if (node->scroll) {
    out.scroll_x = ui_scroll_left(bundle, node->scroll);
    out.scroll_y = node->scroll->y;
    out.scroll_width += node->scroll->max_x;
    out.scroll_height += node->scroll->max_y;
  }
  if (node->parent >= 0) {
    const Node *parent = &bundle->node[node->parent];
    const Style *outer = &bundle->style[parent->style_id];
    AppClip around = mapped ? ui_node_window_box(bundle, node->parent)
                            : (AppClip){parent->x, parent->y, parent->w, parent->h};
    out.offset_x -= around.x + css_border_width(outer, 3);
    out.offset_y -= around.y + css_border_width(outer, 0);
    if (parent->scroll) {
      out.offset_x += parent->scroll->x - parent->scroll->begin_x;
      out.offset_y += parent->scroll->y;
    }
  }
  return out;
}

void ui_bounds_move_contents(UiBounds *cache, const Bundle *bundle, int parent, int dx,
                             int dy) {
  const Node *node = &bundle->node[parent];
  for (int i = 0; i < node->nkids; i++) {
    const Node *child = &bundle->node[node->kids[i]];
    for (int a = 0; a < child->nsem; a++) {
      const SemAttr *attr = &child->sem[a];
      if (attr->key == SEM_ID && attr->type == SEM_STRING) {
        UiMeasurement *item = measurement(cache, attr->str);
        if (item->found) {
          item->box.x += dx;
          item->box.y += dy;
        }
      }
    }
    ui_bounds_move_contents(cache, bundle, node->kids[i], dx, dy);
  }
}

static const char *next_id(const Node *node, int *cursor) {
  while (*cursor < node->nsem) {
    const SemAttr *attr = &node->sem[(*cursor)++];
    if (attr->key == SEM_ID && attr->type == SEM_STRING) {
      return attr->str;
    }
  }
  return NULL;
}

void ui_bounds_replace_node(UiBounds *cache, const Node *before, const Node *after) {
  int i = 0, j = 0;
  while (cache->indexed_nodes) {
    const char *a = next_id(before, &i), *b = next_id(after, &j);
    if (!a && !b) {
      return;
    }
    if (!a || !b || strcmp(a, b)) {
      cache->indexed_nodes = 0;
    }
  }
}

static int measure_node(UiBounds *cache, UiMeasurement *item, const Bundle *bundle,
                        int n, int scroll) {
  const Node *node = &bundle->node[n];
  int changed = 0;
  float matrix[6];
  item->mapped = ui_node_window_transform(bundle, n, matrix);
  AppClip window = {node->x, node->y, node->w, node->h};
  if (item->mapped) {
    window = app_transform_extent(matrix, window, 0);
  }
  UiBox box = {window.x, window.y, window.w, window.h};
  if (!item->seen && item->read &&
      ((!item->found && !item->predicted) || box.width != item->box.width ||
       (!item->width_only &&
        (box.x != item->box.x || box.y != item->box.y ||
         box.height != item->box.height || scroll != cache->scroll)))) {
    changed = 1;
  }
  item->box = box;
  item->details = box_details(bundle, n, window, item->mapped);
  item->duplicate = item->seen;
  item->node_index = n;
  item->seen = 1;
  return changed;
}

int ui_bounds_commit(UiBounds *cache, const Bundle *bundle, int scroll) {
  int changed = 0;
  /* Keep the ID-to-slot mapping, never the geometry. The full walk uses
   * the first duplicate for change detection and the last for reads, so
   * duplicates must keep taking that path until the next tree change. */
  if (cache->indexed_nodes && cache->indexed_nodes == bundle->nnode) {
    for (size_t i = 0; i < cache->count; i++) {
      UiMeasurement *item = &cache->items[i];
      if (item->found) {
        changed |= measure_node(cache, item, bundle, item->node_index, scroll);
      }
    }
  } else {
    cache->indexed_nodes = bundle->nnode;
    for (int n = 0; n < bundle->nnode; n++) {
      int cursor = 0;
      const char *id;
      while ((id = next_id(&bundle->node[n], &cursor))) {
        UiMeasurement *item = measurement(cache, id);
        if (item->seen) {
          cache->indexed_nodes = 0;
        }
        changed |= measure_node(cache, item, bundle, n, scroll);
      }
    }
  }
  size_t kept = 0, remembered = 0;
  for (size_t i = 0; i < cache->count; i++) {
    UiMeasurement item = cache->items[i];
    if (item.seen) {
      item.remember = item.requested && !item.duplicate;
    } else {
      /* Keep a bounded set of geometry only, never a node or its handlers. */
      if (item.remember && remembered++ >= 64) {
        item.remember = 0;
      }
      if (!item.read && !item.remember) {
        free(item.id);
        continue;
      }
      changed |= item.read && (item.found || item.predicted);
      if (!item.remember) {
        item.box = (UiBox){0};
      }
    }
    item.predicted = 0;
    item.found = item.seen;
    item.seen = 0;
    cache->items[kept++] = item;
  }
  if (kept != cache->count) {
    cache->count = kept;
    reindex(cache);
  }
  cache->scroll = scroll;
  return changed;
}

void ui_bounds_reposition(UiBounds *cache, const Bundle *bundle) {
  // A retained pan moves boxes without changing the tree. Reuse the last
  // matching node for each ID, exactly as the layout commit does.
  for (size_t i = 0; i < cache->count; i++) {
    UiMeasurement *item = &cache->items[i];
    if (item->found) {
      const Node *node = &bundle->node[item->node_index];
      /* Retained scrolling only translates descendants. Their offsets within
       * the parent stay fixed, including direct children whose displacement
       * cancels the parent's scroll. Transforms can change that relationship. */
      if (!item->mapped) {
        item->box.x = node->x;
        item->box.y = node->y + cache->scroll;
        if (node->scroll) {
          item->details.scroll_x = ui_scroll_left(bundle, node->scroll);
          item->details.scroll_y = node->scroll->y;
        }
      } else {
        AppClip box = ui_node_window_box(bundle, item->node_index);
        item->box.x = box.x;
        item->box.y = box.y + cache->scroll;
        item->details = box_details(bundle, item->node_index, box, 1);
      }
    }
  }
}

int ui_bounds_scroll(UiBounds *cache, int scroll) {
  for (size_t i = 0; i < cache->count; i++) {
    if (cache->items[i].read && cache->items[i].found) {
      return 0;
    }
  }
  cache->scroll = scroll;
  return 1;
}

int ui_bounds_scrollport_moves_read(const UiBounds *cache, const Bundle *bundle) {
  for (size_t i = 0; i < cache->count; i++) {
    const UiMeasurement *item = &cache->items[i];
    if (!item->read || !item->found) {
      continue;
    }
    /* Duplicate IDs can resolve to more than one position after layout. */
    if (item->duplicate) {
      return 1;
    }
    /* A port moves its descendants while its own measured box stays fixed. */
    for (int parent = bundle->node[item->node_index].parent; parent >= 0;
         parent = bundle->node[parent].parent) {
      const ScrollBox *scroll = bundle->node[parent].scroll;
      if (scroll && (scroll->layout_x != scroll->x || scroll->layout_y != scroll->y)) {
        return 1;
      }
    }
  }
  return 0;
}

int ui_bounds_inside_read(const UiBounds *cache, const Bundle *bundle, int index) {
  for (size_t i = 0; i < cache->count; i++) {
    const UiMeasurement *item = &cache->items[i];
    if (item->read && item->found &&
        (item->duplicate || ui_node_contains(bundle, index, item->node_index))) {
      return 1;
    }
  }
  return 0;
}

void ui_bounds_dispose(UiBounds *cache) {
  for (size_t i = 0; i < cache->count; i++) {
    free(cache->items[i].id);
  }
  free(cache->index);
  free(cache->items);
  *cache = (UiBounds){0};
}
