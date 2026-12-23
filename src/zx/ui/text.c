/* Selecting text with the mouse, and copying it. */
#include "internal.h"
#include "../../ui/selection.h"
#include <stdlib.h>
#include <string.h>

static struct {
  int held; /* The mouse button went down on text and is still down. */
  int x, y, count;
  double time;
} press;

static void show(void) {
  zx_ui_update();
}

/* A press ends the selection, unless Shift extends it. The second and third press in
 * the same place select the word and the paragraph. */
void zx_ui_text_press(int hit, int x, int y) {
  int selectable = hit >= 0 && ui_selectable(zx_ui.bundle, hit);
  int extend = selectable && ui_selection_touches(zx_ui.bundle, hit) &&
               (platform_modifiers() & PlatformShift);
  double now = zx_frame_clock();
  int again = selectable && press.count && now - press.time <= 500 &&
              abs(x - press.x) <= 4 && abs(y - press.y) <= 4;
  press.count = again ? press.count % 3 + 1 : 1;
  press.x = x;
  press.y = y;
  press.time = now;
  press.held = selectable;
  char *before = ui_selection_text();
  if (!extend && !(again && ui_selection_active())) {
    ui_selection_close();
  }
  if (selectable) {
    if (!ui_selection_active()) {
      ui_selection_open(zx_ui.bundle, hit);
      show(); /* The lines are known after a layout. */
    }
    ui_selection_point(zx_ui.bundle, x, y, extend, press.count);
  }
  if (before || extend || press.count > 1) {
    show();
  }
  free(before);
}

void zx_ui_text_drag(int x, int y) {
  if (press.held && ui_selection_active() && ui_selection_drag(zx_ui.bundle, x, y)) {
    show();
  }
}

/* A click without a selection leaves nothing to keep up to date. */
void zx_ui_text_release(void) {
  if (!press.held) {
    return;
  }
  press.held = 0;
  char *text = ui_selection_text();
  if (!text) {
    ui_selection_close();
  }
  free(text);
}

int zx_ui_text_key(unsigned long key) {
  char *text = ui_selection_text();
  if (!text) {
    return 0;
  }
  unsigned long lower = key >= 'A' && key <= 'Z' ? key + 32 : key;
  int control = (platform_modifiers() & PlatformControl) != 0, used = 1;
  if (control && lower == 'c') {
    platform_clipboard_write(text);
  } else if (control && lower == 'a') {
    ui_selection_all();
    show();
  } else if (key == 0xff1b) {
    ui_selection_close();
    show();
  } else {
    used = 0;
  }
  free(text);
  return used;
}
