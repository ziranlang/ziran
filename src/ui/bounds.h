#ifndef ZIRAN_UI_BOUNDS_H
#define ZIRAN_UI_BOUNDS_H
#include "../bundle_internal.h"
#include <stdint.h>

typedef struct {
  int x, y, width, height;
} UiBox;

/* What an element's box holds, after layout. The offset runs from the inside of its
 * parent's border, whose contents move by the parent's scroll. */
typedef struct {
  int offset_x, offset_y;
  int border[4]; /* top, right, bottom, left */
  int scroll_x, scroll_y, scroll_width, scroll_height;
} UiBoxDetails;

typedef struct {
  char *id;
  UiBox box;
  UiBoxDetails details;
  uint32_t hash;
  int found, read, seen, duplicate, node_index;
  unsigned char remember, requested, predicted, mapped, width_only;
} UiMeasurement;

typedef struct {
  UiMeasurement *items;
  size_t count, capacity;
  size_t *index;
  size_t index_capacity;
  int scroll, indexed_nodes;
} UiBounds;

void ui_bounds_begin(UiBounds *, int scroll);
/* Between tree builds a binding can replace a node in its existing slot. */
void ui_bounds_replace_node(UiBounds *, const Node *before, const Node *after);
/* An explicitly remounted probe can seed layout from its last settled box. */
void ui_bounds_probe(UiBounds *, const char *id);
/* A sizing element whose consumers only depend on width. A cold estimate
 * must agree with real layout before the frame can be presented. */
void ui_bounds_width_probe(UiBounds *, const char *id, int estimate);
int ui_bounds_read(UiBounds *, const char *id, UiBox *);
/* The details of a box that ui_bounds_read just found. */
UiBoxDetails ui_bounds_details(UiBounds *, const char *id);
/* Keep measured descendants current when a pending scroll offset changes. */
void ui_bounds_move_contents(UiBounds *, const Bundle *, int parent, int dx, int dy);
/* Resolve requested IDs after layout. True means a measured binding changed. */
int ui_bounds_commit(UiBounds *, const Bundle *, int scroll);
/* Return false when a render read a found box in viewport coordinates. */
int ui_bounds_scroll(UiBounds *, int scroll);
int ui_bounds_scrollport_moves_read(const UiBounds *, const Bundle *);
/* Whether a program reads the box of element INDEX or of one inside it. */
int ui_bounds_inside_read(const UiBounds *, const Bundle *, int index);
void ui_bounds_reposition(UiBounds *, const Bundle *);
void ui_bounds_dispose(UiBounds *);
#endif
