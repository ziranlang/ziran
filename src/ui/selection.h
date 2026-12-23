#ifndef ZIRAN_UI_SELECTION_H
#define ZIRAN_UI_SELECTION_H
#include "../bundle_internal.h"
#include "text_layout.h"

/* The one selection of text that a window can have. It lies in the outermost element
 * around the pressed text that allows it with user-select. */

/* Whether the text of element INDEX can be selected. */
int ui_selectable(const Bundle *, int index);
/* Starts at the pressed element INDEX. The next layout records where its lines are. */
int ui_selection_open(const Bundle *, int index);
void ui_selection_close(void);
int ui_selection_active(void);
/* Puts an end at the character nearest to the window's X and Y. UNIT is one of
 * TEXT_INPUT_CHARACTER, _WORD and _LINE. */
void ui_selection_point(const Bundle *, int x, int y, int extend, int unit);
/* Returns whether the selection changed. */
int ui_selection_drag(const Bundle *, int x, int y);
void ui_selection_all(void);
/* The selected text, or NULL when there is none. Free it. */
char *ui_selection_text(void);

/* For the layout: finds the selected element again and collects its text. */
void ui_selection_begin(Bundle *);
/* Whether element INDEX lies in the element with the selection, or around it. */
int ui_selection_touches(const Bundle *, int index);
/* Records a piece of a line before it is painted, and paints what is behind it when it
 * is selected. OWNER and PART name the text, FROM and LENGTH the bytes of it. */
void ui_selection_piece(Bundle *, int owner, size_t part, const char *text, size_t from,
                        size_t length, int x, int y, int height, TextFont font);
#endif
