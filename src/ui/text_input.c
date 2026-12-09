/* Platform-independent UTF-8 editing; offsets always land on code points. */
#include "text_input.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

struct TextInputHistory {
  char *value;
  size_t cursor, anchor;
  TextInputHistory *next;
};

static void *allocate(size_t n) {
  void *p = malloc(n);
  if (!p) {
    abort();
  }
  return p;
}

static char *copy(const char *s, size_t n) {
  char *value = allocate(n + 1);
  memcpy(value, s, n);
  value[n] = 0;
  return value;
}

static size_t previous(const char *s, size_t at) {
  if (!at) {
    return 0;
  }
  do {
    at--;
  } while (at && ((unsigned char)s[at] & 0xc0) == 0x80);
  return at;
}

static size_t next(const char *s, size_t at) {
  if (!s[at]) {
    return at;
  }
  do {
    at++;
  } while (((unsigned char)s[at] & 0xc0) == 0x80);
  return at;
}

char *text_input_mask(const char *value) {
  char *result = allocate(strlen(value) + 1);
  size_t count = 0;
  for (size_t at = 0; value[at]; at = next(value, at)) {
    result[count++] = '*';
  }
  result[count] = 0;
  return result;
}

static int space(const char *s, size_t at) {
  return s[at] == ' ' || s[at] == '\t' || s[at] == '\r' || s[at] == '\n';
}

static size_t word_end(const char *s, size_t at, int direction) {
  if (direction < 0) {
    while (at && space(s, previous(s, at))) {
      at = previous(s, at);
    }
    while (at && !space(s, previous(s, at))) {
      at = previous(s, at);
    }
  } else {
    while (s[at] && !space(s, at)) {
      at = next(s, at);
    }
    while (s[at] && space(s, at)) {
      at = next(s, at);
    }
  }
  return at;
}

static void clear(TextInputHistory **stack) {
  while (*stack) {
    TextInputHistory *entry = *stack;
    *stack = entry->next;
    free(entry->value);
    free(entry);
  }
}

static void push(TextInput *input, TextInputHistory **stack) {
  TextInputHistory *entry = allocate(sizeof *entry);
  *entry = (TextInputHistory){copy(input->value, strlen(input->value)), input->cursor,
                              input->anchor, *stack};
  *stack = entry;
}

void text_input_dispose(TextInput *input) {
  free(input->value);
  clear(&input->undo);
  clear(&input->redo);
  memset(input, 0, sizeof *input);
}

void text_input_sync(TextInput *input, const char *value) {
  if (input->value && !strcmp(input->value, value)) {
    return;
  }
  clear(&input->undo);
  clear(&input->redo);
  size_t length = strlen(value);
  free(input->value);
  input->value = copy(value, length);
  if (input->cursor > length) {
    input->cursor = length;
  }
  if (input->anchor > length) {
    input->anchor = length;
  }
  while (input->cursor && ((unsigned char)value[input->cursor] & 0xc0) == 0x80) {
    input->cursor--;
  }
  while (input->anchor && ((unsigned char)value[input->anchor] & 0xc0) == 0x80) {
    input->anchor--;
  }
}

size_t text_input_utf16(const char *value, size_t byte) {
  size_t units = 0;
  for (size_t at = 0; at < byte && value[at]; at = next(value, at)) {
    units += (unsigned char)value[at] >= 0xf0 ? 2 : 1;
  }
  return units;
}

size_t text_input_byte(const char *value, size_t units) {
  size_t at = 0;
  while (value[at] && units) {
    size_t cost = (unsigned char)value[at] >= 0xf0 ? 2 : 1;
    if (units < cost) {
      break;
    }
    units -= cost;
    at = next(value, at);
  }
  return at;
}

void text_input_place(TextInput *input, size_t caret, size_t anchor) {
  text_input_select(input, text_input_byte(input->value, caret), 0);
  input->anchor = text_input_byte(input->value, anchor);
}

void text_input_select(TextInput *input, size_t cursor, int extend) {
  size_t length = strlen(input->value);
  if (cursor > length) {
    cursor = length;
  }
  while (cursor && ((unsigned char)input->value[cursor] & 0xc0) == 0x80) {
    cursor--;
  }
  input->cursor = cursor;
  if (!extend) {
    input->anchor = cursor;
  }
}

void text_input_move(TextInput *input, int direction, int word, int extend) {
  size_t at = input->cursor;
  if (!extend && at != input->anchor && !word) {
    at = direction < 0 ? (at < input->anchor ? at : input->anchor)
                       : (at > input->anchor ? at : input->anchor);
  } else if (word) {
    at = word_end(input->value, at, direction);
  } else {
    at = direction < 0 ? previous(input->value, at) : next(input->value, at);
  }
  text_input_select(input, at, extend);
}

static size_t units(const char *text, size_t length) {
  size_t count = 0;
  for (size_t i = 0; i < length; i = next(text, i)) {
    count += (unsigned char)text[i] >= 0xf0 ? 2 : 1;
  }
  return count;
}

void text_input_replace(TextInput *input, const char *text, size_t maximum_utf16) {
  size_t a = input->anchor < input->cursor ? input->anchor : input->cursor;
  size_t b = input->anchor > input->cursor ? input->anchor : input->cursor;
  size_t length = strlen(input->value), inserted = strlen(text);
  if (maximum_utf16 != SIZE_MAX) {
    size_t used = units(input->value, a) + units(input->value + b, length - b);
    size_t end = 0;
    while (end < inserted) {
      size_t cost = (unsigned char)text[end] >= 0xf0 ? 2 : 1;
      if (used + cost > maximum_utf16) {
        break;
      }
      used += cost;
      end = next(text, end);
    }
    inserted = end;
  }
  if (a == b && !inserted) {
    return;
  }
  char *value = allocate(length - (b - a) + inserted + 1);
  memcpy(value, input->value, a);
  memcpy(value + a, text, inserted);
  memcpy(value + a + inserted, input->value + b, length - b + 1);
  push(input, &input->undo);
  clear(&input->redo);
  free(input->value);
  input->value = value;
  input->cursor = input->anchor = a + inserted;
}

void text_input_delete(TextInput *input, int direction, int word) {
  if (input->cursor == input->anchor) {
    text_input_move(input, direction, word, 1);
  }
  text_input_replace(input, "", SIZE_MAX);
}

char *text_input_selected(const TextInput *input) {
  size_t a = input->anchor < input->cursor ? input->anchor : input->cursor;
  size_t b = input->anchor > input->cursor ? input->anchor : input->cursor;
  return copy(input->value + a, b - a);
}

void text_input_undo(TextInput *input, int redo) {
  TextInputHistory **source = redo ? &input->redo : &input->undo;
  if (!*source) {
    return;
  }
  TextInputHistory *entry = *source;
  *source = entry->next;
  push(input, redo ? &input->undo : &input->redo);
  free(input->value);
  input->value = entry->value;
  input->cursor = entry->cursor;
  input->anchor = entry->anchor;
  free(entry);
}
