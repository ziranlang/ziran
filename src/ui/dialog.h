#ifndef ZIRAN_UI_DIALOG_H
#define ZIRAN_UI_DIALOG_H
#include "../bundle_internal.h"

typedef struct {
  char *id, *restore;
  int scroll, maximum;
  /* Scene range the open overlay laid out, recorded by ui_dialog_layout so a
   * wheel scroll can translate the layer without rebuilding the scene. */
  LayoutMark paint_from, paint_to;
  unsigned char backdrop, laid_out;
} DialogLayer;

typedef struct {
  DialogLayer *layers;
  size_t count;
  char **autofocused;
  size_t autofocus_count;
  char *focus;
  int keyboard;
  /* The last input was a key, so focus that the program moves shows a ring. */
  int keys;
  /* A field that gets the focus opens the keyboard on the screen. */
  int touch;
  /* The last key and its time, and whether a dialog opened or closed since then. */
  unsigned long key;
  double key_at;
  int moved;
  /* Whether the keyboard focus ring painted just past the overlay range on the
   * last full rebuild; the retained dialog scroll translates it too. */
  int ring_paint;
  int outlined; /* The focus outline is a paint of its own, after the content. */
} DialogState;

int ui_dialog_sync(DialogState *, Bundle *);
/* Moves the focus when an open dialog shows another page, without the element that had
   it. */
int ui_dialog_refocus(DialogState *, const Bundle *);
void ui_dialog_layout(DialogState *, Bundle *, int document_scroll, int reveal);
int ui_dialog_allows(const Bundle *, int index);
int ui_dialog_pointer_allows(const Bundle *, int index);
int ui_dialog_focused(const DialogState *, const Bundle *);
int ui_dialog_focusable(const Bundle *, int index);
void ui_dialog_focus(DialogState *, const Bundle *, int index, int keyboard);
int ui_dialog_tab(DialogState *, const Bundle *, int backwards);
/* Whether a key still belongs to the press that opened or closed a dialog. */
int ui_dialog_key_spent(DialogState *, unsigned long key, double now);
int ui_dialog_scroll(DialogState *, int pixels);
void ui_dialog_focus_paint(const DialogState *, Bundle *);
void ui_dialog_dispose(DialogState *);
#endif
