#ifndef ZIRAN_UI_POINTER_H
#define ZIRAN_UI_POINTER_H
#include "../bundle_internal.h"
#include "css/css.h"

typedef struct {
  int x, y, valid, down;
  char *capture;
  unsigned state[BUNDLE_MAX_NODE];
} UiPointer;

int ui_pointer_sync(UiPointer *, const Bundle *, int focused, int keyboard);
int ui_pointer_hit(const Bundle *, int x, int y);
int ui_pointer_cursor(const UiPointer *, const Bundle *);
void ui_pointer_dispose(UiPointer *);
#endif
