#ifndef ACCESSIBILITY_H
#define ACCESSIBILITY_H

#include "bundle_internal.h"

enum {
  A11Y_DISABLED = 1 << 0,
  A11Y_CHECKED = 1 << 1,
  A11Y_EXPANDED = 1 << 2,
  A11Y_SELECTED = 1 << 3,
  A11Y_REQUIRED = 1 << 4,
  A11Y_READONLY = 1 << 5,
  A11Y_FOCUSED = 1 << 6,
  A11Y_FOCUSABLE = 1 << 7,
  A11Y_CLICKABLE = 1 << 8,
  A11Y_LIVE = 1 << 9,
  A11Y_EXPANDABLE = 1 << 10,
  A11Y_RANGE = 1 << 11,
  A11Y_MIXED = 1 << 12,
  A11Y_INERT = 1 << 13,
  A11Y_BUSY = 1 << 14,
  A11Y_SCROLL_BACK = 1 << 15, /* Its contents can still move to the start, */
  A11Y_SCROLL_ON = 1 << 16,   /* or to the end, */
  A11Y_SCROLL_DOWN = 1 << 17, /* along the vertical axis. */
  A11Y_PASSWORD = 1 << 18,
  A11Y_TOGGLE = 1 << 19, /* A button that stays pressed, */
  A11Y_PRESSED = 1 << 20 /* and is. */
};

typedef struct {
  int id;
  int parent;
  int source;
  int nkids;
  const int *kids;
  const char *name;
  const char *role;
  const char *value;
  const char *placeholder;
  const char *labelledby;
  const char *describedby;
  const char *controls;
  const char *owns;
  const char *for_id;
  const char *live;
  const char *current;
  const char *orientation;
  const char *haspopup;
  const char *description;
  int x, y, w, h;
  unsigned flags;
  int click_event;
  int click_arg;
  const char *id_attr;
  double range_min, range_max, range_value;
} A11yNode;

void a11y_layout_changed(void);
int a11y_revision(void);
int a11y_build(Bundle *b);
int a11y_build_document(Bundle *b);
int a11y_count(void);
const A11yNode *a11y_node(int id);
int a11y_focus(void);
int a11y_set_focus(int id);
int a11y_clear_focus(void);

#endif
