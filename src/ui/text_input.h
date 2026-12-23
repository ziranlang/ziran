#ifndef ZIRAN_TEXT_INPUT_H
#define ZIRAN_TEXT_INPUT_H
#include <stddef.h>
#include <stdint.h>

typedef struct TextInputHistory TextInputHistory;

typedef struct {
  char *value;
  size_t cursor, anchor;
  TextInputHistory *undo, *redo;
  size_t drag_start, drag_end;
  int drag_unit;
} TextInput;

enum { TEXT_INPUT_CHARACTER = 1, TEXT_INPUT_WORD, TEXT_INPUT_LINE, TEXT_INPUT_ALL };

void text_input_dispose(TextInput *);
void text_input_sync(TextInput *, const char *value);
void text_input_select(TextInput *, size_t cursor, int extend);
void text_input_point(TextInput *, size_t cursor, int extend, int unit);
void text_input_drag(TextInput *, size_t cursor);
/* The system's word around byte CURSOR in a script that doesn't separate its words,
 * such as Thai or Chinese. Returns 0 without a dictionary for it. */
extern int (*text_input_dictionary)(const char *value, size_t cursor, size_t *start,
                                    size_t *end);
/* The word, line or whole text around byte CURSOR. */
void text_input_unit(const TextInput *, size_t cursor, int unit, size_t *start,
                     size_t *end);
/* Whether the bytes from START to END are nothing but spaces. */
int text_input_blank(const TextInput *, size_t start, size_t end);
size_t text_input_utf16(const char *value, size_t byte);
size_t text_input_byte(const char *value, size_t units);
void text_input_place(TextInput *, size_t caret, size_t anchor);
void text_input_move(TextInput *, int direction, int word, int extend);
void text_input_replace(TextInput *, const char *text, size_t maximum_utf16);
void text_input_delete(TextInput *, int direction, int word);
char *text_input_selected(const TextInput *);
void text_input_undo(TextInput *, int redo);

/* A password shows a bullet for each character. The offsets convert between a
 * position in the value and the same position in its mask. */
enum { TEXT_INPUT_BULLET = 3 };

char *text_input_mask(const char *value);
size_t text_input_masked(const char *value, size_t at);
size_t text_input_unmasked(const char *value, size_t at);
/* The character at byte AT. */
uint32_t text_point(const char *value, size_t at);
/* Whether the character at AT belongs to the one before it: a mark, a skin tone,
 * the next part of a joined emoji or the second half of a flag. */
int text_joins(const char *value, size_t at);
#endif
