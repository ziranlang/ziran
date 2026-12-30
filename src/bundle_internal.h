#ifndef BUNDLE_INTERNAL_H
#define BUNDLE_INTERNAL_H

#include <stddef.h>
#include <stdint.h>

#include "app.h"
#include "bundle_format.h"

/* A br element in the text of its parent: the line separator of Unicode. */
#define TEXT_LINE_BREAK "\xe2\x80\xa8"

typedef struct {
  unsigned char key;
  unsigned char type;
  int int_value;
  const char *str;
} SemAttr;

/* Child lists contain only valid node indices. The parent keeps its -1 sentinel. */
_Static_assert(BUNDLE_MAX_NODE - 1 <= UINT16_MAX, "child index exceeds 16 bits");

typedef struct {
  int tag;
  int style_id;
  char *text;
  size_t text_length;
  size_t inline_offset;
  size_t parent_text_offset;
  unsigned char inline_object, sticky_within;
  int list_start, list_value;
  unsigned char list_start_set, list_value_set, list_reversed;
  int event;
  int arg;
  int drag_event;
  int drag_arg;
  int drop_event;
  int drop_arg;
  int input_event;
  int change_event;
  int selection_event;
  int key_event;
  int document_key_event;
  int outside_event;
  int access_actions;
  int submit_event;
  int toggle_event;
  int nkids;
  uint16_t *kids; /* set by bundle_link_children */
  int parent;
  const char *key;
  /* The number of the mounted component that this is an outer element of, or 0. */
  double mount;
  struct ScrollBox *scroll;
  int x, y, w, h;
  /* Of a flex or grid box in an item that aligns by it: how far below Y it is. */
  int baseline;
  unsigned char has_baseline;
  int clipped;
  AppClip clip;
  unsigned char shape_count;
  AppShape shape;
  /* A transformed element keeps its box, its own shape and its descendants
   * in its own coordinates. TRANSFORM maps them into its parent's, where
   * its clip and outer shape apply. */
  unsigned char transformed, outer_shape_count;
  /* The scene says where this element will be next, so it keeps its own transform
   * and opacity group even in a place that needs none. */
  unsigned char ahead;
  unsigned char virtual_gap; /* Unmounted rows in a virtual list. */
  AppShape outer_shape;
  float transform[6];
  SemAttr sem[BUNDLE_MAX_SEM];
  int nsem;
  struct Bundle *child;
  AppImage image;
  struct SvgNode *svg;
  struct Scene3dNode *scene3d;
  char *option_label, *option_value;
  int select_prepared, select_choice, select_open, select_visible, select_disabled;
  /* The rows a list box shows, or 0 for a drop-down field. Its options and groups
   * are listed: they are boxes of their own. */
  int select_rows, select_listed, select_picked;
  uint16_t text_rows, text_cols; /* intrinsic text area dimensions */
  /* A details element, which of its children come next, and its summary: its own one
   * or OPENER_GIVEN, which it gets when it has none. */
  unsigned char details, details_part, opener;
  size_t select_label_length;
  char **select_values;
  size_t select_value_count;
  int dialog_open, cancel_event;
  unsigned int dialog_backdrop;
  unsigned int selection_bg, selection_color;
  /* 1: the style has a background for selected text, 2: a color. 4: the element
   * itself has a background for it, and the text keeps its color. */
  unsigned char selection_style, editing, page_artwork;
  int placeholder_style;
  int popover_open, popover_order, dismiss_event, popover_end, popover_above;
  char *popover_anchor;
  int popover_point, popover_x, popover_y;
  int popover_persistent;
  int pointer_event[6];
  int pointer_middle, pointer_yields, swipe_threshold;
  int pinch_event, wheel_event, scroll_event, scroll_layout_event, layout_event;
  int scroll_phase_event, scroll_rules, scroll_locked, scroll_yields, scroll_pulls;
  int bar_stays;   /* The bar of a scroll view never fades. */
  float fade[2];   /* How many points of its contents fade at both ends. */
  int focus_rests; /* It leaves a focused element inside it where it is. */
  int context_event;
  struct RangeModel *range;
  int indeterminate;
  unsigned control_state;
  int retained_end;
  /* What an in-flow positioned element last added to the scene. */
  int painted[2], pressed[2];
  int focus_event, blur_event, error_event;
  /* Tells when this element or one inside it gets the focus. */
  int focus_within_event;
  int blur_within_event;
  /* Hears of every contact in this element, whoever takes it. */
  int touch_event, responder_event;
  /* How far around the box a press still counts: top, right, bottom, left. */
  short press_slop[4];
  /* 1: the next sticky sibling pushes this one away. 2: as React Native's header in a
   * mirrored list, which waits at the bottom edge. With 4 more, a scroll down hides it
   * and a scroll up shows it. And how far this one is moved. */
  int sticky_pushed, stuck;
  /* 'l': the layout event tells of the lines of the text, 'c': of the contents of the
   * field and how far they are scrolled. */
  char layout_detail;
  /* The smallest size to which the text shrinks to keep its lines and its box, or 0. */
  float text_fit;
  const char *image_url;
  unsigned char image_failed, portal_body;
  /* A view of React Native: positioned children ignore its padding. */
  unsigned char yoga;
  struct LayoutCache *layout_cache;
} Node;

typedef struct {
  int text;
  int rect;
  int button;
  int image;
  int paint;
  int lines;
} LayoutMark;

typedef struct {
  LayoutMark from, to;
} LayoutContents;

typedef struct Bundle {
  App scene;
  int has_window, has_background;
  int modal_root, overlay_root;
  Node node[BUNDLE_MAX_NODE];
  int nnode;
  uint16_t *rootkids;
  /* The child lists of all elements, one after the other. */
  uint16_t child[BUNDLE_MAX_NODE];
  int nrootkids;
  Style style[BUNDLE_MAX_STYLE];
  int nfontstacks;
  int fontstack_len[BUNDLE_MAX_FONTSTACKS];
  char fontstacks[BUNDLE_MAX_FONTSTACKS][BUNDLE_MAX_FONTFAM][BUNDLE_FONTNAME];
  int nstyle;
  /* How often the last build and its layouts left something out of a full view, and
   * whether the build before did, too. */
  unsigned left_out, left_before;
  /* A box around aligns by the baseline of what is laid out now. */
  int baseline_wanted;
  char *linepool[MAX_TEXT + MAX_BUTTON];
  int nlines;
  /* Borrowed from UiScroll for the same lifetime as Node.scroll. */
  struct ScrollBox *scroll_boxes;
} Bundle;

/* Fill the child lists from the parents. An element is the child of at most one
 * other, and children are created in order, so the lists fit in one table. */
static inline void bundle_link_children(Bundle *b) {
  uint16_t *next = b->child;
  b->rootkids = next;
  b->nrootkids = 0;
  for (int i = 0; i < b->nnode; i++) {
    b->nrootkids += b->node[i].parent < 0;
  }
  next += b->nrootkids;
  for (int i = 0; i < b->nnode; i++) {
    b->node[i].kids = next;
    next += b->node[i].nkids;
    b->node[i].nkids = 0;
  }
  b->nrootkids = 0;
  for (int i = 0; i < b->nnode; i++) {
    if (b->node[i].parent < 0) {
      b->rootkids[b->nrootkids++] = (uint16_t)i;
    } else {
      Node *parent = &b->node[b->node[i].parent];
      parent->kids[parent->nkids++] = (uint16_t)i;
    }
  }
}

void bundle_fatal(const char *fmt, ...);
/* Writes a line to the log and goes on. */
void bundle_note(const char *fmt, ...);

/* A full view shows its first elements and leaves out the rest instead of ending the
 * app. Says so when it begins, not again for every frame. */
static inline void bundle_leave_out(Bundle *b) {
  if (!b->left_out && !b->left_before) {
    bundle_note("the view is full with %d elements; the rest are left out", b->nnode);
  }
  b->left_out++;
}

Bundle *bundle_active(void);
int bundle_tag_valid(int tag);
void bundle_layout_all(Bundle *b);
/* The same font names stand for other fonts now: measure every text again. */
void bundle_layout_forget(Bundle *b);
void bundle_layout_release_positions(void);
void bundle_layout_cache_free(struct LayoutCache *cache);
int bundle_layout_cache_rebase(struct LayoutCache *, int, int, size_t, size_t, int,
                               int);
int bundle_layout_overlay(Bundle *b, int index, int *scroll, int document_scroll,
                          int focus);
int bundle_layout_popover(Bundle *, int index, int anchor, int *scroll,
                          int document_scroll, int focus);
void bundle_run_handler(Bundle *b, int event, int arg);

#endif
