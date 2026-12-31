#include "internal.h"
#include "../events.h"
#include "../../ui/bidi.h"
#include "../../ui/text_field.h"
#include "../../ui/rich_text.h"
#include "../../ui/css/border.h"
#include "../../ui/layout/internal.h"
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static void input_selection_dispatch(Node *node, int anchor, int caret);

static size_t input_maximum(const Node *node) {
  for (int i = 0; i < node->nsem; i++) {
    if (node->sem[i].key == SEM_MAXLENGTH && node->sem[i].type == SEM_INT) {
      return node->sem[i].int_value < 0 ? SIZE_MAX : (size_t)node->sem[i].int_value;
    }
  }
  return SIZE_MAX;
}

Node *zx_ui_input_node(void) {
  if (!zx_ui.focused_input) {
    return NULL;
  }
  for (int i = 0; i < zx_ui.bundle->nnode; i++) {
    if (!strcmp(zx_ui_node_string(&zx_ui.bundle->node[i], SEM_ID),
                zx_ui.focused_input)) {
      return &zx_ui.bundle->node[i];
    }
  }
  return NULL;
}

/* The handler gets the text of the field, which only the editor knows for sure. */
static void focus_changed(const Node *node, int event) {
  if (event != EVENT_ENTRY) {
    const char *text =
        zx_ui.editor.value ? zx_ui.editor.value : zx_ui_node_string(node, SEM_VALUE);
    ZxValue value = zx_utf8(zx_ui.runtime, text);
    zx_event_call(zx_ui.runtime, zx_ui.events.heap->items[event], value);
  }
}

/* The selection that the program asks for in "number start end all". Every request has
 * a higher number than the one before; "all" is 1 for a field that selects its text
 * whenever it gets the focus. */
static int place_asked(const Node *node, int focuses) {
  const char *asked = zx_ui_node_string(node, SEM_TEXT_SELECTION);
  char *next;
  long number = strtol(asked, &next, 10), start = strtol(next, &next, 10),
       end = strtol(next, &next, 10), all = strtol(next, NULL, 10);
  if (!*asked || !zx_ui.editor.value) {
    return 0;
  }
  if (number > zx_ui.selection_asked) {
    zx_ui.selection_asked = (int)number;
  } else if (focuses && all) {
    start = 0;
    end = INT_MAX;
  } else {
    return 0;
  }
  text_input_place(&zx_ui.editor, end < 0 ? 0 : (size_t)end,
                   start < 0 ? 0 : (size_t)start);
  zx_ui.selection_request_token = (zx_ui.selection_request_token + 1) & 0x7fffffff;
  return 1;
}

void zx_ui_input_asked(void) {
  Node *node = zx_ui_input_node();
  if (node && place_asked(node, 0)) {
    zx_ui_input_selection(node);
  }
}

unsigned zx_ui_node_window(int index) {
  PopoverState *p = &zx_ui.popovers;
  if (!p->next_serial) {
    return 0;
  }
  for (; index >= 0; index = zx_ui.bundle->node[index].parent) {
    const char *id = zx_ui_node_string(&zx_ui.bundle->node[index], SEM_ID);
    if (!*id) {
      continue;
    }
    for (int i = 0; i < APP_PANELS; i++) {
      if (p->panels[i].serial && !strcmp(id, p->panels[i].id)) {
        return p->panels[i].serial;
      }
    }
  }
  return 0;
}

static int window_slot(unsigned serial) {
  if (!serial) {
    return 0;
  }
  for (int i = 0; i < APP_PANELS; i++) {
    if (zx_ui.popovers.panels[i].serial == serial) {
      return i + 1;
    }
  }
  return -1;
}

/* Alt-Tab does not send a pointer press. Route before key handlers, including
 * Enter and paste, and never restore an editor into a reused panel slot. */
int zx_ui_route_key(unsigned serial) {
  int slot = window_slot(serial);
  if (slot < 0) {
    return 0;
  }
  int switched = zx_ui.key_window != serial;
  zx_ui.key_window = serial;
  if (!zx_ui.popovers.next_serial) {
    return 1;
  }
  int target = ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle);
  Node *input = zx_ui_input_node();
  if (input) {
    target = (int)(input - zx_ui.bundle->node);
  }
  if (target < 0 ? !switched : zx_ui_node_window(target) == serial) {
    return 1;
  }
  int restore = -1;
  if (zx_ui.window_inputs[slot].serial == serial && zx_ui.window_inputs[slot].id) {
    restore = ui_node_find(zx_ui.bundle, zx_ui.window_inputs[slot].id);
    if (restore >= 0 && (zx_ui_node_window(restore) != serial ||
                         !ui_dialog_focusable(zx_ui.bundle, restore))) {
      restore = -1;
    }
  }
  if (target >= 0 || restore >= 0) {
    ui_dialog_focus(&zx_ui.dialogs, zx_ui.bundle, restore, 0);
    zx_ui_input_focus_at(restore, zx_ui.window_inputs[slot].caret);
    zx_ui_update();
  }
  return 1;
}

static void input_focus(int index, int caret, int notify) {
  if (index >= 0 && index < zx_ui.bundle->nnode &&
      (choice_kind(&zx_ui.bundle->node[index]) ||
       range_kind(&zx_ui.bundle->node[index]) ||
       ui_form_submit_button(zx_ui.bundle, index))) {
    index = -1;
  }
  if (index >= 0 && index < zx_ui.bundle->nnode &&
      zx_ui_node_flag(&zx_ui.bundle->node[index], SEM_DISABLED)) {
    index = -1;
  }
  Node *previous = zx_ui_input_node();
  int same = previous && index >= 0 && index < zx_ui.bundle->nnode &&
             previous == &zx_ui.bundle->node[index];
  if (same && caret < 0) {
    return;
  }
  if (previous && !same) {
    if (zx_ui.popovers.next_serial) {
      unsigned serial = zx_ui_node_window((int)(previous - zx_ui.bundle->node));
      int slot = window_slot(serial);
      free(zx_ui.window_inputs[slot].id);
      zx_ui.window_inputs[slot].id = strdup(zx_ui.focused_input);
      zx_ui.window_inputs[slot].serial = serial;
      zx_ui.window_inputs[slot].caret =
          (int)text_input_utf16(zx_ui.editor.value, zx_ui.editor.cursor);
    }
    focus_changed(previous, previous->blur_event);
    zx_ui_focus_leaves();
  }
  free(zx_ui.focused_input);
  zx_ui.focused_input = NULL;
  zx_ui.selection_valid = 0;
  text_input_dispose(&zx_ui.editor);
  free(zx_ui.editor_display);
  zx_ui.editor_display = NULL;
  zx_ui.selecting = 0;
  zx_ui.editor_scroll = 0;
  zx_ui.editor_scroll_y = zx_ui.editor_upstream = 0;
  zx_ui.editor_preferred_x = -1;
  if (index >= 0 && index < zx_ui.bundle->nnode &&
      !zx_ui_node_flag(&zx_ui.bundle->node[index], SEM_DISABLED)) {
    zx_ui.reveal_focus = 1;
    const char *id = zx_ui_node_string(&zx_ui.bundle->node[index], SEM_ID);
    if (*id) {
      zx_ui.focused_input = strdup(id);
      text_input_sync(&zx_ui.editor,
                      zx_ui_node_string(&zx_ui.bundle->node[index], SEM_VALUE));
      /* Dispatch only the requested position. Publishing a transient end-of-field
       * caret first can change a rich editor's text before the real placement. */
      if (caret >= 0) {
        text_input_place(&zx_ui.editor, (size_t)caret, (size_t)caret);
      } else if (!place_asked(&zx_ui.bundle->node[index], 1)) {
        text_input_select(&zx_ui.editor, strlen(zx_ui.editor.value), 0);
      }
    }
  }
  if (!same && zx_ui.focused_input) {
    focus_changed(&zx_ui.bundle->node[index], zx_ui.bundle->node[index].focus_event);
  }
  if (notify && zx_ui.focused_input) {
    zx_ui_input_selection(zx_ui_input_node());
  }
}

void zx_ui_input_focus_at(int index, int caret) {
  input_focus(index, caret, 1);
}

static void input_tab(int backwards) {
  int index = ui_dialog_tab(&zx_ui.dialogs, zx_ui.bundle, backwards);
  zx_ui_input_focus(-1);
  free(zx_ui.dropdown.id);
  zx_ui.dropdown.id = NULL;
  zx_ui.dropdown.open = 0;
  if (index >= 0) {
    if (select_tag(&zx_ui.bundle->node[index], "select")) {
      select_focus(&zx_ui.dropdown, zx_ui.bundle, index, 0);
    } else if (select_tag(&zx_ui.bundle->node[index], "input") ||
               select_tag(&zx_ui.bundle->node[index], "textarea")) {
      zx_ui_input_focus(index);
      if (select_tag(&zx_ui.bundle->node[index], "input") && zx_ui.editor.value) {
        text_input_place(
            &zx_ui.editor,
            text_input_utf16(zx_ui.editor.value, strlen(zx_ui.editor.value)), 0);
        zx_ui_input_selection(zx_ui_input_node());
      }
    }
  }
  zx_ui.reveal_focus = 1;
}

void zx_ui_input_selection(Node *node) {
  if (!node || node->selection_event == 0xffff || !zx_ui.focused_input ||
      !zx_ui.editor.value) {
    return;
  }
  size_t low = zx_ui.editor.cursor < zx_ui.editor.anchor ? zx_ui.editor.cursor
                                                         : zx_ui.editor.anchor;
  size_t high = zx_ui.editor.cursor > zx_ui.editor.anchor ? zx_ui.editor.cursor
                                                          : zx_ui.editor.anchor;
  input_selection_dispatch(node, (int)text_input_utf16(zx_ui.editor.value, low),
                           (int)text_input_utf16(zx_ui.editor.value, high));
}

void zx_ui_input_focus(int index) {
  zx_ui_input_focus_at(index, -1);
}

void zx_ui_input_caret_request(int *token, int *caret) {
  *token = zx_ui.pending_caret_token;
  *caret = zx_ui.pending_caret_valid ? zx_ui.pending_caret : -1;
}

void zx_ui_input_selection_request(int *token, int *anchor, int *caret) {
  *token = (int)zx_ui.selection_request_token;
  *anchor = *caret = -1;
  if (zx_ui.editor.value) {
    *anchor = (int)text_input_utf16(zx_ui.editor.value, zx_ui.editor.anchor);
    *caret = (int)text_input_utf16(zx_ui.editor.value, zx_ui.editor.cursor);
  }
}

// Selection changes alone never replace the display string.
static void input_display_selection(void) {
  AppEditor *view = &zx_ui.bundle->scene.editor;
  view->cursor = zx_ui.editor.cursor;
  view->anchor = zx_ui.editor.anchor;
  if (zx_ui.editor_display) {
    view->cursor = text_input_masked(zx_ui.editor.value, zx_ui.editor.cursor);
    view->anchor = text_input_masked(zx_ui.editor.value, zx_ui.editor.anchor);
  }
}

static void input_display(const Node *focused) {
  free(zx_ui.editor_display);
  zx_ui.editor_display = !strcmp(zx_ui_node_string(focused, SEM_TYPE), "password")
                             ? text_input_mask(zx_ui.editor.value)
                             : NULL;
  zx_ui.bundle->scene.editor.text =
      zx_ui.editor_display ? zx_ui.editor_display : zx_ui.editor.value;
  input_display_selection();
}

/* Byte offset after `units` UTF-16 code units of `text`. */
static size_t compose_offset(const char *text, int units) {
  size_t byte = 0;
  for (int unit = 0; text[byte] && unit < units; unit++) {
    unsigned char lead = (unsigned char)text[byte];
    size_t step = lead >= 0xf0 ? 4 : lead >= 0xe0 ? 3 : lead >= 0xc0 ? 2 : 1;
    if (lead >= 0xf0) {
      unit++; /* Astral characters occupy two UTF-16 units. */
    }
    byte += step;
  }
  return byte;
}

/* Draw the platform's active input-method composition inside the display
 * text: it appears at the caret, the caret and the underlined (converted)
 * run sit inside it, and password fields keep it hidden. */
static void input_display_compose(void) {
  AppEditor *view = &zx_ui.bundle->scene.editor;
  view->comp_start = view->comp_end = 0;
  free(zx_ui.editor_compose);
  zx_ui.editor_compose = NULL;
  const char *composition = platform_composition_text();
  if (!*composition || zx_ui.editor_display) {
    return;
  }
  int caret_units = 0, start_units = 0, end_units = -1;
  platform_composition_caret(&caret_units, &start_units, &end_units);
  size_t at = zx_ui.editor.cursor, length = strlen(view->text);
  if (at > length) {
    at = length;
  }
  size_t composition_length = strlen(composition);
  if (end_units < 0) {
    end_units = 0x7fffffff;
  }
  size_t start = compose_offset(composition, start_units),
         end = compose_offset(composition, end_units),
         caret = compose_offset(composition, caret_units);
  if (start > composition_length) {
    start = composition_length;
  }
  if (end < start) {
    end = start;
  } else if (end > composition_length) {
    end = composition_length;
  }
  if (caret > composition_length) {
    caret = composition_length;
  }
  char *merged = malloc(length + composition_length + 1);
  if (!merged) {
    zx_error("out of memory");
  }
  memcpy(merged, view->text, at);
  memcpy(merged + at, composition, composition_length);
  memcpy(merged + at + composition_length, view->text + at, length - at + 1);
  zx_ui.editor_compose = merged;
  view->text = merged;
  view->cursor = at + caret;
  view->anchor = view->cursor;
  view->comp_start = at + start;
  view->comp_end = at + end;
  /* Run byte offsets index the stored value, not the display with the
     composition inserted; plain styling keeps the display consistent. */
  view->runs = NULL;
  view->run_count = 0;
}

static void place_selection(Node *node, int anchor, int caret) {
  if (anchor > caret) {
    int swap = anchor;
    anchor = caret;
    caret = swap;
  }
  if (zx_ui.editor.value) {
    text_input_place(&zx_ui.editor, caret < 0 ? 0 : (size_t)caret,
                     anchor < 0 ? 0 : (size_t)anchor);
  }
  input_selection_dispatch(node, anchor, caret);
}

void zx_ui_selection(int anchor, int caret) {
  Node *node = zx_ui_input_node();
  if (!node || anchor < 0 || caret < 0) {
    return;
  }
  // Only a selection handler can change the application's UI. EditText
  // already paints the selection, including during a pending native edit.
  if (node->selection_event == EVENT_ENTRY && !zx_ui.pending_focus &&
      zx_ui.editor.value) {
    place_selection(node, anchor, caret);
    input_display_selection();
    return;
  }
  if (zx_ui.selection_valid && zx_ui.selection_anchor == anchor &&
      zx_ui.selection_caret == caret && zx_ui.editor.value &&
      text_input_utf16(zx_ui.editor.value, zx_ui.editor.anchor) == (size_t)anchor &&
      text_input_utf16(zx_ui.editor.value, zx_ui.editor.cursor) == (size_t)caret) {
    return;
  }
  place_selection(node, anchor, caret);
  zx_ui_update();
}

static int text_only(ZxValue result) {
  return result.type == ZX_OBJECT && zx_truth(zx_ui_get(result, "nativeTextOnly"));
}

static void input_publish(Node *node) {
  zx_ui.editor_text_only = 0;
  field_store(&zx_ui.fields, node, zx_ui.editor.value);
  /* Refs read through the editor must see this edit; refresh their handle
   * snapshots before the input handler dispatches. */
  zx_ui_refs_refresh((int)(node - zx_ui.bundle->node));
  if (node->input_event == 0xffff) {
    return;
  }
  ZxValue value = zx_utf8(zx_ui.runtime, zx_ui.editor.value);
  zx_ui.editor_text_only = text_only(
      zx_call(zx_ui.runtime, zx_ui.events.heap->items[node->input_event], &value, 1));
}

enum { EDITOR_REFRESH_MS = 180 };

/* Shows a typed change in the editor alone and leaves the page for a short pause
 * in typing. Returns 0 when the page must be built now, as on Android, where the
 * system lays the editor out. */
static int input_defer(const Node *node) {
  if (!zx_ui.editor_text_only || node->layout_detail || zx_ui.pending_focus ||
      zx_ui.refresh_pending || node != zx_ui_input_node() || !zx_ui.editor_lines ||
      !*zx_ui.editor.value || !*zx_ui_node_string(node, SEM_VALUE)) {
    return 0;
  }
  size_t lines = zx_ui.editor_lines;
  zx_ui.editor_refresh_at = zx_frame_clock() + EDITOR_REFRESH_MS;
  zx_ui_input_paint();
  /* A new or removed line can move everything below the field. */
  if (zx_ui.editor_lines != lines) {
    zx_ui.editor_refresh_at = 0;
    return 0;
  }
  platform_redraw(&zx_ui.bundle->scene);
  return 1;
}

void zx_ui_input_insert(const char *typed) {
  Node *node = zx_ui_input_node();
  if (!node || zx_ui_node_flag(node, SEM_DISABLED) ||
      zx_ui_node_flag(node, SEM_READONLY)) {
    return;
  }
  size_t length = strlen(typed), count = 0;
  char *clean = malloc(length + 1);
  if (!clean) {
    zx_error("out of memory");
  }
  int multiline = node->tag == UI_TAG_textarea;
  for (size_t i = 0; i < length; i++) {
    if (multiline && typed[i] == '\r') {
      clean[count++] = '\n';
      if (typed[i + 1] == '\n') {
        i++;
      }
    } else if ((unsigned char)typed[i] >= 32 ||
               (multiline && (typed[i] == '\n' || typed[i] == '\t'))) {
      clean[count++] = typed[i];
    }
  }
  clean[count] = 0;
  text_input_replace(&zx_ui.editor, clean, input_maximum(node));
  zx_ui.editor_upstream = 0;
  zx_ui.editor_preferred_x = -1;
  free(clean);
  input_publish(node);
}

static void input_layout(TextLayout *layout) {
  text_field_layout(&zx_ui.bundle->scene.editor, zx_ui.editor.value, layout);
}

/* Arrow keys follow the text in the direction of its paragraph, as in Chromium. */
static void input_beside(int left, int word, int extend) {
  TextLayout layout;
  input_layout(&layout);
  const int rtl = text_layout_rtl(
      &layout, text_layout_row(&layout, zx_ui.editor.cursor, zx_ui.editor_upstream));
  text_layout_dispose(&layout);
  text_input_move(&zx_ui.editor, left != rtl ? -1 : 1, word, extend);
  zx_ui.editor_upstream = 0;
}

/* What Ctrl and the letter LOWER do in the field of NODE, which its menu offers too: a
 * selects all, c copies, x cuts, v pastes, z undoes and y, or z with SHIFT, redoes. The
 * menu's Delete is d. Returns 0 where the letter does nothing, and -1 where a password
 * keeps its text from the clipboard. */
static int input_command(Node *node, unsigned long lower, int shift) {
  int editable = !zx_ui_node_flag(node, SEM_READONLY);
  if (lower == 'a') {
    zx_ui.editor.anchor = 0;
    zx_ui.editor.cursor = strlen(zx_ui.editor.value);
  } else if (lower == 'c' || lower == 'x') {
    if (!strcmp(zx_ui_node_string(node, SEM_TYPE), "password")) {
      return -1;
    }
    char *selected = text_input_selected(&zx_ui.editor);
    if (*selected) {
      platform_clipboard_write(selected);
    }
    free(selected);
    if (lower == 'x' && editable) {
      text_input_replace(&zx_ui.editor, "", SIZE_MAX);
      input_publish(node);
    }
  } else if (lower == 'v' && editable) {
    free(zx_ui.paste_target);
    zx_ui.paste_target = strdup(zx_ui.focused_input);
    platform_clipboard_read();
  } else if ((lower == 'z' || lower == 'y') && editable) {
    text_input_undo(&zx_ui.editor, lower == 'y' || shift);
    zx_ui.editor_upstream = 0;
    input_publish(node);
  } else if (lower == 'd' && editable) {
    text_input_replace(&zx_ui.editor, "", SIZE_MAX);
    input_publish(node);
  } else {
    return 0;
  }
  return 1;
}

/* Returns 1 when the change is already on screen and needs no build now. */
int zx_ui_input_key(unsigned long key, const char *typed) {
  zx_ui.editor_text_only = 0;
  zx_ui.pointer.click_count = 0;
  unsigned modifiers = platform_modifiers();
  int shift = (modifiers & PlatformShift) != 0,
      control = (modifiers & PlatformControl) != 0;
  /* The input method owns the keyboard while a composition is visible;
     committed text and events arrive once it clears. */
  if (*platform_composition_text()) {
    return 0;
  }
  if (key == 0xff09 || key == 0xfe20) {
    input_tab(shift || key == 0xfe20);
    return 0;
  }
  Node *node = zx_ui_input_node();
  if (!node || zx_ui_node_flag(node, SEM_DISABLED)) {
    return 0;
  }
  /* The page still holds the text from before a deferred change. */
  if (!zx_ui.editor_refresh_at) {
    text_input_sync(&zx_ui.editor, zx_ui_node_string(node, SEM_VALUE));
  }
  int editable = !zx_ui_node_flag(node, SEM_READONLY);
  if (key != 0xff52 && key != 0xff54) {
    zx_ui.editor_preferred_x = -1;
  }
  unsigned long lower = key >= 'A' && key <= 'Z' ? key + 32 : key;
  int command = control && lower != 'd' ? input_command(node, lower, shift) : 0;
  if (command < 0) {
    return 0;
  }
  if (command) {
    /* The letter's command is done. */
  } else if (key == 0xff51 || key == 0xff53) {
    input_beside(key == 0xff51, control, shift);
  } else if (key == 0xff50 || key == 0xff57 || key == 0xff52 || key == 0xff54) {
    TextLayout layout;
    input_layout(&layout);
    size_t row = text_layout_row(&layout, zx_ui.editor.cursor, zx_ui.editor_upstream);
    TextLine line = layout.lines[row];
    if (key == 0xff50 || key == 0xff57) {
      text_input_select(&zx_ui.editor,
                        control         ? (key == 0xff50 ? 0 : layout.length)
                        : key == 0xff50 ? line.start
                                        : line.end,
                        shift);
      zx_ui.editor_upstream =
          !control && key == 0xff57 && row + 1 < layout.count && line.next == line.end;
    } else if (zx_ui.bundle->scene.editor.multiline) {
      const AppEditor *view = &zx_ui.bundle->scene.editor;
      if (zx_ui.editor_preferred_x < 0) {
        zx_ui.editor_preferred_x = text_field_left(view, &layout, row) +
                                   text_layout_caret(&layout, row, zx_ui.editor.cursor);
      }
      size_t target = key == 0xff52 ? (row ? row - 1 : 0)
                                    : (row + 1 < layout.count ? row + 1 : row);
      size_t offset = text_layout_hit(&layout, target,
                                      zx_ui.editor_preferred_x -
                                          text_field_left(view, &layout, target),
                                      &zx_ui.editor_upstream);
      text_input_select(&zx_ui.editor, offset, shift);
    }
    text_layout_dispose(&layout);
  } else if (key == 0xff1b) {
    zx_ui_input_focus(-1);
  } else if ((key == 0xff08 || key == 0xffff) && editable) {
    text_input_delete(&zx_ui.editor, key == 0xff08 ? -1 : 1, control);
    zx_ui.editor_upstream = 0;
    input_publish(node);
  } else if (key == 0xff0d && editable && node->tag == UI_TAG_textarea) {
    zx_ui_input_insert("\n");
  } else if (editable && !control && !(modifiers & PlatformAlt) && *typed) {
    zx_ui_input_insert(typed);
  }
  zx_ui_input_selection(node);
  return input_defer(node);
}

#ifdef PLATFORM_MENUS
void zx_ui_input_menu(int x, int y) {
  Node *node = zx_ui_input_node();
  if (!node || zx_ui_node_flag(node, SEM_DISABLED) || !zx_ui.editor.value) {
    return;
  }
  if (!zx_ui.editor_refresh_at) {
    text_input_sync(&zx_ui.editor, zx_ui_node_string(node, SEM_VALUE));
  }
  int editable = !zx_ui_node_flag(node, SEM_READONLY);
  int hidden = !strcmp(zx_ui_node_string(node, SEM_TYPE), "password");
  int none = zx_ui.editor.anchor == zx_ui.editor.cursor;
  const PlatformMenuItem items[] = {
      {"Undo", "Ctrl+Z", !editable || !zx_ui.editor.undo},
      {NULL, NULL, 0},
      {"Cut", "Ctrl+X", !editable || hidden || none},
      {"Copy", "Ctrl+C", hidden || none},
      {"Paste", "Ctrl+V", !editable || !platform_clipboard_has_text()},
      {"Delete", NULL, !editable || none},
      {NULL, NULL, 0},
      {"Select all", "Ctrl+A", !*zx_ui.editor.value},
  };
  static const char commands[] = {'z', 0, 'x', 'c', 'v', 'd', 0, 'a'};
  int chosen = platform_menu(x, y, items, (int)(sizeof items / sizeof *items));
  if (chosen >= 0 && (size_t)chosen < sizeof commands && commands[chosen] &&
      zx_ui_input_node() == node) {
    zx_ui.editor_text_only = 0;
    input_command(node, (unsigned char)commands[chosen], 0);
    zx_ui_input_selection(node);
    zx_ui.reveal_focus = 1;
  }
  zx_ui_update();
}
#endif

/* Until the page is built again its styled runs end where the old text put them.
 * Move the ends after the edit along with their letters. */
static void input_shift_runs(TextRun *runs, size_t count, const char *old,
                             const char *now) {
  size_t before = strlen(old), after = strlen(now), head = 0, tail = 0;
  size_t shorter = before < after ? before : after;
  while (head < shorter && old[head] == now[head]) {
    head++;
  }
  while (head && ((unsigned char)old[head] & 0xc0) == 0x80) {
    head--;
  }
  while (tail < shorter - head && old[before - tail - 1] == now[after - tail - 1]) {
    tail++;
  }
  while (tail && ((unsigned char)old[before - tail] & 0xc0) == 0x80) {
    tail--;
  }
  for (size_t i = 0; i < count; i++) {
    if (runs[i].end >= before - tail) {
      runs[i].end = runs[i].end + after - before;
    } else if (runs[i].end > head) {
      runs[i].end = head;
    }
  }
}

static void input_metrics(AppEditor *view, const AppButton *button, const Node *node) {
  Style *style = &zx_ui.bundle->style[node->style_id];
  view->x = button->x;
  view->y = button->y;
  view->w = button->w;
  view->h = button->h;
  view->transformed =
      ui_node_window_transform(zx_ui.bundle, button->arg, view->transform);
  view->clipped = node->clipped && !node->transformed;
  view->clip = node->clip;
  view->font = button->font;
  view->size = button->size;
  view->weight = button->weight;
  view->italic = button->italic;
  view->letter_spacing = style->letter_spacing;
  view->line_height = layout_field_line(
      style, (TextFont){view->font, view->size, view->weight, view->italic, 0});
  view->multiline = node->tag == UI_TAG_textarea;
  view->align = style->text_align;
  view->balanced = style->balanced;
  view->direction = css_text_base(style);
  free(zx_ui.editor_runs);
  RichTextRuns rich =
      rich_text_runs(zx_ui.bundle, node, zx_ui_node_string(node, SEM_VALUE),
                     (TextFont){view->font, view->size, view->weight, view->italic,
                                view->letter_spacing},
                     button->foreground);
  if (zx_ui.editor_refresh_at && rich.count) {
    input_shift_runs(rich.items, rich.count, zx_ui_node_string(node, SEM_VALUE),
                     zx_ui.editor.value);
  }
  zx_ui.editor_runs = rich.items;
  view->runs = rich.items;
  view->run_count = rich.count;
  view->radius = style->radius;
  view->padding_top = style->flags & STYLE_PADDING ? style->padding[0] : 4;
  view->padding_right = style->flags & STYLE_PADDING ? style->padding[1] : 4;
  view->padding_bottom = style->flags & STYLE_PADDING ? style->padding[2] : 4;
  view->padding_left = style->flags & STYLE_PADDING ? style->padding[3] : 4;
  int *padding[] = {&view->padding_top, &view->padding_right, &view->padding_bottom,
                    &view->padding_left};
  for (int side = 0; side < 4; side++) {
    if (*padding[side] < 0) {
      *padding[side] = 0;
    }
    view->border[side] = css_border_width(style, side);
    *padding[side] += view->border[side];
  }
  if (style->align_content) {
    /* The text stands where it does without the focus; what is left counts as padding.
     */
    int spare = view->h - view->padding_top - view->padding_bottom;
    if (view->multiline) {
      TextLayout layout;
      const char *text = zx_ui.editor.value ? zx_ui.editor.value : "";
      text_field_layout(view, text, &layout);
      spare -= (layout.count ? (int)layout.count : 1) * view->line_height;
      text_layout_dispose(&layout);
    } else {
      spare -= platform_text_height(view->font, view->size, view->weight, view->italic);
    }
    int above = layout_field_offset(style, view->multiline, spare);
    view->padding_top += above;
    if (!view->multiline && spare > 0) {
      view->padding_bottom += spare - above;
    }
  }
}

void zx_ui_input_position(const AppButton *button, int x, int y, int extend,
                          int clicks) {
  /* Hit-test the displayed text before publishing the selection. A selection
   * handler can replace that text, for example by exposing Markdown source. */
  Node *before = zx_ui_input_node();
  if (clicks) {
    input_focus(button->arg, -1, 0);
  }
  if (!zx_ui.editor.value) {
    return;
  }
  Node *node = zx_ui_input_node();
  if (clicks && node != before && zx_ui.editor.anchor != zx_ui.editor.cursor) {
    /* The field selected its text as it got the focus; the press that gave it the
     * focus doesn't place the caret. */
    zx_ui_input_selection(node);
    return;
  }
  input_metrics(&zx_ui.bundle->scene.editor, button, zx_ui_input_node());
  AppEditor *view = &zx_ui.bundle->scene.editor;
  int password = !strcmp(zx_ui_node_string(zx_ui_input_node(), SEM_TYPE), "password");
  char *masked = password ? text_input_mask(zx_ui.editor.value) : NULL;
  TextLayout layout;
  text_field_layout(view, masked ? masked : zx_ui.editor.value, &layout);
  int height = view->line_height > 0 ? view->line_height : 1;
  int row = view->multiline
                ? (y - button->y - view->padding_top + zx_ui.editor_scroll_y) / height
                : 0;
  if (row < 0) {
    row = 0;
  }
  if ((size_t)row >= layout.count) {
    row = (int)layout.count - 1;
  }
  x += zx_ui.editor_scroll - button->x - view->padding_left -
       text_field_left(view, &layout, (size_t)row);
  size_t best = text_layout_hit(&layout, (size_t)row, x, &zx_ui.editor_upstream);
  int unit = clicks >= 3   ? TEXT_INPUT_LINE
             : clicks == 2 ? TEXT_INPUT_WORD
                           : TEXT_INPUT_CHARACTER;
  if (password && clicks >= 2) {
    unit = TEXT_INPUT_ALL;
  }
  if (unit != TEXT_INPUT_CHARACTER || (!clicks && zx_ui.editor.drag_unit)) {
    size_t line = text_layout_row(&layout, best, zx_ui.editor_upstream);
    if (best > layout.lines[line].start) {
      size_t before = best;
      do {
        before--;
      } while (before && ((unsigned char)layout.text[before] & 0xc0) == 0x80);
      const int caret = text_layout_caret(&layout, line, best);
      if (text_layout_turns(&layout, before) ? x > caret : x < caret) {
        best = before;
      }
    }
  }
  text_layout_dispose(&layout);
  free(masked);
  zx_ui.editor_preferred_x = -1;
  if (password) {
    best = text_input_unmasked(zx_ui.editor.value, best);
  }
  if (clicks) {
    text_input_point(&zx_ui.editor, best, extend, unit);
  } else {
    text_input_drag(&zx_ui.editor, best);
  }
  zx_ui.selection_request_token = (zx_ui.selection_request_token + 1) & 0x7fffffff;
  zx_ui_input_selection(zx_ui_input_node());
}

static int editor_vertical_offset(const AppEditor *view, const TextLayout *layout,
                                  size_t row) {
  int offset = zx_ui.editor_scroll_y;
  int height = view->line_height > 0 ? view->line_height : 1;
  int available = view->h - view->padding_top - view->padding_bottom;
  if (available < height) {
    available = height;
  }
  int top = (int)row * height;
  if (top < offset) {
    offset = top;
  }
  if (top + height > offset + available) {
    offset = top + height - available;
  }
  int maximum = (int)layout->count * height - available;
  if (offset > maximum) {
    offset = maximum > 0 ? maximum : 0;
  }
  return offset;
}

/* A multiline field may be taller than its parent scrollport. Reveal the
 * caret line after internal scrolling, never alternate between field edges. */
void zx_ui_input_reveal_line(Node *node, AppClip *box) {
  if (node->tag != UI_TAG_textarea || !zx_ui.editor.value) {
    return;
  }
  Bundle *bundle = zx_ui.bundle;
  for (int i = 0; i < bundle->scene.nbutton; ++i) {
    AppButton *button = &bundle->scene.button[i];
    if (button->kind != 3 || button->arg != node - bundle->node) {
      continue;
    }
    AppEditor *view = &bundle->scene.editor;
    input_metrics(view, button, node);
    if (view->line_height <= 0 || view->h <= view->line_height) {
      return;
    }
    TextLayout layout;
    input_layout(&layout);
    size_t row = text_layout_row(&layout, zx_ui.editor.cursor, zx_ui.editor_upstream);
    int offset = editor_vertical_offset(view, &layout, row);
    box->y += view->padding_top + (int)row * view->line_height - offset;
    box->h = view->line_height;
    text_layout_dispose(&layout);
    return;
  }
}

/* The focused field moved with its scroll box, and nothing else changed. */
void zx_ui_input_follow(void) {
  const Node *focused = zx_ui_input_node();
  AppEditor *view = &zx_ui.bundle->scene.editor;
  if (!focused || !view->visible) {
    return;
  }
  for (int i = 0; i < zx_ui.bundle->scene.nbutton; i++) {
    const AppButton *button = &zx_ui.bundle->scene.button[i];
    if (button->kind == 3 && button->arg == focused - zx_ui.bundle->node) {
      view->x = button->x;
      view->y = button->y;
      view->clip = focused->clip;
      return;
    }
  }
}

void zx_ui_input_paint(void) {
  Node *focused = zx_ui_input_node();
  if (focused) {
    if (!zx_ui.editor_refresh_at) {
      text_input_sync(&zx_ui.editor, zx_ui_node_string(focused, SEM_VALUE));
    }
    for (int i = 0; i < zx_ui.bundle->scene.nbutton; i++) {
      AppButton *b = &zx_ui.bundle->scene.button[i];
      if (b->kind != 3 || b->arg != focused - zx_ui.bundle->node) {
        continue;
      }
      zx_ui.bundle->scene.editor.visible = 1;
      input_metrics(&zx_ui.bundle->scene.editor, b, focused);
      Style *input_style = &zx_ui.bundle->style[focused->style_id];
      zx_ui.bundle->scene.editor.bg =
          layout_themed(input_style)
              ? STYLE_TRANSPARENT
              : layout_field_background(input_style, b->foreground);
      zx_ui.bundle->scene.editor.color = b->foreground;
      zx_ui.bundle->scene.editor.selection_style = focused->selection_style;
      zx_ui.bundle->scene.editor.selection_bg =
          (focused->selection_style & 5) ? focused->selection_bg : 0x315fa3;
      zx_ui.bundle->scene.editor.selection_color =
          (focused->selection_style & 2)   ? focused->selection_color
          : (focused->selection_style & 4) ? b->foreground
                                           : 0xffffff;
      input_display(focused);
      input_display_compose();
#ifdef __ANDROID__
      // EditText owns wrapping, scrolling and caret visibility. The Android
      // bridge needs the metrics and styled runs above, not a second layout.
      break;
#else
      AppEditor *view = &zx_ui.bundle->scene.editor;
      TextLayout layout;
      int space = view->w - view->padding_left - view->padding_right;
      if (space < 1) {
        space = 1;
      }
      text_field_layout(view, NULL, &layout);
      size_t row = text_layout_row(&layout, view->cursor, zx_ui.editor_upstream);
      const int caret = text_field_left(view, &layout, row) +
                        text_layout_caret(&layout, row, view->cursor);
      if (view->multiline) {
        zx_ui.editor_scroll_y = editor_vertical_offset(view, &layout, row);
        zx_ui.editor_scroll = 0;
      }
      if (caret < zx_ui.editor_scroll) {
        zx_ui.editor_scroll = caret;
      }
      if (!view->multiline && caret >= zx_ui.editor_scroll + space) {
        zx_ui.editor_scroll = caret - space + 1;
      }
      if (!view->multiline && text_layout_row_width(&layout, 0) < space) {
        zx_ui.editor_scroll = 0;
      }
      zx_ui.bundle->scene.editor.scroll = zx_ui.editor_scroll;
      zx_ui.bundle->scene.editor.scroll_y = zx_ui.editor_scroll_y;
      zx_ui.bundle->scene.editor.upstream = zx_ui.editor_upstream;
      zx_ui.editor_lines = layout.count;
      text_layout_dispose(&layout);
      break;
#endif
    }
  } else if (zx_ui.focused_input) {
    zx_ui_input_focus(-1);
  }
}

int zx_ui_autofill_field(int at) {
  if (at < 0 || at >= zx_ui.bundle->nnode || !ui_dialog_allows(zx_ui.bundle, at)) {
    return 0;
  }
  Node *node = &zx_ui.bundle->node[at];
  if ((!select_tag(node, "input") && !select_tag(node, "textarea")) ||
      choice_kind(node) || range_kind(node) ||
      ui_form_submit_button(zx_ui.bundle, at) || zx_ui_node_flag(node, SEM_DISABLED) ||
      zx_ui_node_flag(node, SEM_READONLY) || zx_ui_node_flag(node, SEM_ARIA_DISABLED) ||
      !strcmp(zx_ui_node_string(node, SEM_AUTOCOMPLETE), "off")) {
    return 0;
  }
  for (int i = 0; i < zx_ui.bundle->scene.nbutton; i++) {
    const AppButton *button = &zx_ui.bundle->scene.button[i];
    if (button->kind == 3 && button->arg == at) {
      return 1;
    }
  }
  return 0;
}

int zx_ui_autofill(const char *id, ZxValue value) {
  int at = ui_node_find(zx_ui.bundle, id);
  if (!zx_ui_autofill_field(at) || value.type != ZX_STRING ||
      value.heap->length > input_maximum(&zx_ui.bundle->node[at])) {
    return 0;
  }
  ZxRoots guard = {zx_ui.runtime->roots, &value, 1};
  zx_ui.runtime->roots = &guard;
  zx_ui_input_focus(at);
  zx_ui_text(value);
  zx_ui.runtime->roots = guard.parent;
  return 1;
}

void zx_ui_text(ZxValue value) {
  zx_ui_text_selection(value, -1, -1);
}

void zx_ui_text_selection(ZxValue value, int anchor, int caret) {
  Node *node = zx_ui_input_node();
  if (!node || zx_ui_node_flag(node, SEM_READONLY) ||
      zx_ui_node_flag(node, SEM_DISABLED) || value.type != ZX_STRING ||
      value.heap->length > input_maximum(node)) {
    return;
  }
  char *edited = zx_to_utf8(zx_ui.runtime, value);
  int stored = field_store(&zx_ui.fields, node, edited);
  if (node->input_event == EVENT_ENTRY) {
    if (stored) {
      text_input_sync(&zx_ui.editor, edited);
      if (anchor >= 0 && caret >= 0) {
        place_selection(node, anchor, caret);
      }
      zx_ui.reveal_focus = 1;
      zx_ui_update();
    }
    free(edited);
    return;
  }
  /* Keep the edited text alive across the handler. A split, paste or formatting
   * command may request a different field or remap the caret itself. */
  ZxRuntime *runtime = zx_ui.runtime;
  ZxRoots guard = {runtime->roots, &value, 1};
  runtime->roots = &guard;
  ZxValue result =
      zx_call(runtime, zx_ui.events.heap->items[node->input_event], &value, 1);
  int native_only = text_only(result);
  if (anchor >= 0 && caret >= 0 && !zx_ui.pending_focus && node == zx_ui_input_node()) {
    text_input_sync(&zx_ui.editor, edited);
    place_selection(node, anchor, caret);
    // The native editor already displays the change. The handler and selection
    // have run synchronously, so a tap, blur or save always sees current text.
    if (native_only && !zx_ui.pending_focus && node == zx_ui_input_node()) {
      runtime->roots = guard.parent;
      free(edited);
      // text_input_sync may have replaced the scene's text allocation.
      input_display(node);
      zx_ui.editor_refresh_at = zx_frame_clock() + EDITOR_REFRESH_MS;
      return;
    }
  }
  free(edited);
  runtime->roots = guard.parent;
  zx_ui.reveal_focus = 1;
  zx_ui_update();
}

const char *zx_ui_pending_text(void) {
  return zx_ui.editor_refresh_at ? zx_ui.editor.value : NULL;
}

const char *zx_ui_focused_input(void) {
  return zx_ui.focused_input ? zx_ui.focused_input : "";
}

const char *zx_ui_input_tag(void) {
  Node *node = zx_ui_input_node();
  return node ? ui_elements[node->tag].name : "";
}

static void input_selection_dispatch(Node *node, int anchor, int caret) {
  if (node->selection_event == 0xffff || !zx_ui.focused_input) {
    return;
  }
  if (zx_ui.selection_valid && zx_ui.selection_anchor == anchor &&
      zx_ui.selection_caret == caret) {
    return;
  }
  zx_ui.selection_valid = 1;
  zx_ui.selection_anchor = anchor;
  zx_ui.selection_caret = caret;
  ZxValue keys[2] = {zx_utf8(zx_ui.runtime, "anchor"), zx_utf8(zx_ui.runtime, "caret")};
  ZxValue values[2] = {zx_number(anchor), zx_number(caret)};
  ZxValue payload = zx_object(zx_ui.runtime, keys, values, 2);
  ZxRoots guard = {zx_ui.runtime->roots, &payload, 1};
  zx_ui.runtime->roots = &guard;
  zx_call(zx_ui.runtime, zx_ui.events.heap->items[node->selection_event], &payload, 1);
  zx_ui.runtime->roots = guard.parent;
}
