/* Selecting text with the mouse and with fingers, and copying it. */
#include "internal.h"
#include "../../ui/pointer.h"
#include "../../ui/selection.h"
#include <stdlib.h>
#include <string.h>

/* A long press has selected text. The lift that follows leaves it. */
static int kept;

static struct {
  int held; /* The mouse button went down on text and is still down. */
  int x, y, count;
  double time;
} press;

static void show(void) {
  zx_ui_update();
}

/* A finger selects by a long press, and its drags scroll. */
static int touched(void) {
  return zx_ui.pointer_type && !strcmp(zx_ui.pointer_type, "touch");
}

int zx_ui_text_hold(int x, int y) {
  int hit = zx_ui.bundle ? ui_pointer_hit(zx_ui.bundle, x, y) : -1;
  if (!ui_selection_starts(zx_ui.bundle, hit)) {
    return 0;
  }
  ui_selection_open(zx_ui.bundle, hit);
  show(); /* The lines are known after a layout. */
  if (!ui_selection_word(zx_ui.bundle, x, y)) {
    ui_selection_close();
    return 0;
  }
  kept = 1;
  show();
  return 1;
}

void zx_ui_text_pull(int x, int y) {
  if (ui_selection_active() && ui_selection_drag(zx_ui.bundle, x, y)) {
    show();
  }
}

void zx_ui_text_grip(int last, int x, int y, int taken) {
  if (ui_selection_active() && ui_selection_grip(zx_ui.bundle, last, x, y, taken)) {
    show();
  }
}

static int in_native_page(int hit) {
  for (; hit >= 0; hit = zx_ui.bundle->node[hit].parent) {
    if (zx_ui.bundle->node[hit].scroll_rules != EVENT_ENTRY) {
      return 1;
    }
  }
  return 0;
}

void zx_ui_text_tap(int x, int y) {
  if (touched() && !kept && ui_selection_active()) {
    int hit = ui_pointer_hit(zx_ui.bundle, x, y);
    if (!in_native_page(hit) || ui_selectable(zx_ui.bundle, hit)) {
      zx_ui_text_clear();
    }
  }
  kept = 0;
}

void zx_ui_text_clear(void) {
  if (ui_selection_active()) {
    ui_selection_close();
    show();
  }
}

void zx_ui_text_select_all(void) {
  if (ui_selection_active()) {
    ui_selection_all();
    show();
  }
}

char *zx_ui_text_selected(void) {
  return ui_selection_text();
}

int zx_ui_text_ends(int places[8]) {
  SelectionEnd ends[2];
  if (!ui_selection_active() || !zx_ui.bundle ||
      !ui_selection_ends(zx_ui.bundle, ends)) {
    return 0;
  }
  for (int i = 0; i < 2; i++) {
    places[4 * i] = ends[i].x;
    places[4 * i + 1] = ends[i].top;
    places[4 * i + 2] = ends[i].bottom;
    places[4 * i + 3] = ends[i].shown;
  }
  return 1;
}

/* A press ends the selection, unless Shift extends it. The second and third press in
 * the same place select the word and the paragraph. */
void zx_ui_text_press(int hit, int x, int y) {
  if (touched()) {
    press.held = press.count = kept = 0;
    return;
  }
  int selectable = ui_selection_starts(zx_ui.bundle, hit);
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

/* Ctrl+A selects all text of an HTML page, as in browsers, unless a field has the
 * keyboard. Elsewhere it widens only a selection that is there. */
static int select_page(void) {
  const Bundle *b = zx_ui.bundle;
  if (!b || zx_ui.focused_input || !zx_ui_is_site()) {
    return 0;
  }
  for (int i = 0; i < b->nnode; i++) {
    if (ui_selection_starts(b, i) && ui_selection_open(b, i)) {
      ui_selection_all();
      show();
      return 1;
    }
  }
  return 0;
}

int zx_ui_text_key(unsigned long key) {
  unsigned long lower = key >= 'A' && key <= 'Z' ? key + 32 : key;
  int control = (platform_modifiers() & PlatformControl) != 0, used = 1;
  char *text = ui_selection_text();
  if (!text) {
    return control && lower == 'a' && select_page();
  }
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

#ifdef PLATFORM_MENUS
/* As in browsers, Copy and Select all over a selection or text that can be selected. */
void zx_ui_text_menu(int hit, int x, int y) {
  char *text = ui_selection_text();
  if (!text && !ui_selection_starts(zx_ui.bundle, hit)) {
    return;
  }
  const PlatformMenuItem items[] = {{"Copy", "Ctrl+C", !text},
                                    {"Select all", "Ctrl+A", 0}};
  int chosen = platform_menu(x, y, items, 2);
  if (chosen == 0) {
    platform_clipboard_write(text);
  } else if (chosen == 1) {
    if (!ui_selection_active()) {
      ui_selection_open(zx_ui.bundle, hit);
    }
    ui_selection_all();
    show();
  }
  free(text);
}
#endif
