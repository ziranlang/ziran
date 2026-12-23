#ifndef ZIRAN_TEXT_FIELD_H
#define ZIRAN_TEXT_FIELD_H
#include "../app.h"

/* How a platform draws the contents of the field that has the focus. Each function
 * returns 0 when it fails. */
typedef struct {
  int font_height;
  int underline; /* From the top of the text to the line under a composition. */
  int (*fill)(void *context, int x, int y, int w, int h, unsigned long color);
  /* The caret and lines, which stay at least one pixel thick. */
  int (*line)(void *context, int x, int y, int w, int h, unsigned long color);
  int (*text)(void *context, const AppText *text, int width);
} TextFieldPainter;

/* The part of the window that shows the text. Returns 0 when nothing of it shows. */
int text_field_area(const AppEditor *, AppClip *area);
/* Draws the background, selection, text and caret into that part. */
int text_field_paint(const AppEditor *, const TextFieldPainter *, void *context);
/* The lines of the field, with TEXT instead of its own if there is one. */
void text_field_layout(const AppEditor *, const char *text, TextLayout *layout);
/* How far the left end of a line is from the left edge of the room for the text. Beside
 * the room, a line in a single one shows its start. */
int text_field_left(const AppEditor *, TextLayout *layout, size_t row);

#endif
