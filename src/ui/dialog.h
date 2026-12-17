#ifndef ZIRAN_UI_DIALOG_H
#define ZIRAN_UI_DIALOG_H
#include "../bundle_internal.h"

typedef struct {
  char *id, *restore;
  int scroll, maximum;
} DialogLayer;

typedef struct {
  DialogLayer *layers;
  size_t count;
  char **autofocused;
  size_t autofocus_count;
  char *focus;
  int keyboard;
} DialogState;

int ui_dialog_sync(DialogState *, Bundle *);
void ui_dialog_layout(DialogState *, Bundle *, int document_scroll, int reveal);
int ui_dialog_allows(const Bundle *, int index);
int ui_dialog_pointer_allows(const Bundle *, int index);
int ui_dialog_focused(const DialogState *, const Bundle *);
int ui_dialog_focusable(const Bundle *, int index);
void ui_dialog_focus(DialogState *, const Bundle *, int index, int keyboard);
int ui_dialog_tab(DialogState *, const Bundle *, int backwards);
int ui_dialog_scroll(DialogState *, int pixels);
void ui_dialog_focus_paint(const DialogState *, Bundle *);
void ui_dialog_dispose(DialogState *);
#endif
