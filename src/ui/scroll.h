#ifndef ZIRAN_UI_SCROLL_H
#define ZIRAN_UI_SCROLL_H
#include "../bundle_internal.h"

/* Optional UI state. Element keys and structural ancestry survive tree refreshes;
 * removed elements release their offsets, as they do in the browser host. */
typedef struct ScrollBox {
  char *identity;
  int index, seen, x, y, max_x, max_y;
  struct ScrollBox *next;
} ScrollBox;

typedef struct {
  ScrollBox *first;
} UiScroll;

void ui_scroll_sync(UiScroll *, Bundle *);
void ui_scroll_commit(UiScroll *);
void ui_scroll_wheel(Bundle *, int index, int *x, int *y);
void ui_scroll_dispose(UiScroll *);
#endif
