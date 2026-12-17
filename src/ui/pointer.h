#ifndef ZIRAN_UI_POINTER_H
#define ZIRAN_UI_POINTER_H
#include "../bundle_internal.h"
#include "css/css.h"

typedef struct {
  int x, y, valid, down;
  char *capture;
  char *pressed;
  int consumed, moved;
  char *click_target;
  int click_x, click_y, click_count;
  double click_time;
  unsigned state[BUNDLE_MAX_NODE];
  int state_count;
} UiPointer;

int ui_pointer_sync(UiPointer *, const Bundle *, int focused, int keyboard);
int ui_pointer_sync_target(UiPointer *, const Bundle *, int target, int focused,
                           int keyboard);
int ui_pointer_target(const UiPointer *, const Bundle *);
int ui_pointer_hit(const Bundle *, int x, int y);
/* The name that captures node INDEX for a drag: its id, or "#INDEX" for a
 * node with none. Free it. */
char *ui_capture_name(const Bundle *, int index);
/* The node a capture name names, or -1. */
int ui_capture_find(const Bundle *, const char *capture);
int ui_pointer_cursor(const UiPointer *, const Bundle *);
/* SLOP is how far a repeat press may land from the previous one. */
int ui_pointer_repeat(const UiPointer *, const Bundle *, int index, int x, int y,
                      double time, int slop);
int ui_pointer_click(UiPointer *, const Bundle *, int index, int x, int y, double time,
                     int slop);
void ui_pointer_dispose(UiPointer *);
#endif
