/* Platform-independent UTF-8 editing; offsets always land on code points. */
#include "text_input.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "text_words.h"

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

uint32_t text_point(const char *s, size_t at) {
  const unsigned char *bytes = (const unsigned char *)s + at;
  uint32_t value = bytes[0];
  size_t end = next(s, at), count = end - at;
  if (count == 1) {
    return value < 0x80 ? value : 0xfffd;
  }
  if (count > 4 || value < 0xc2 || value > 0xf4) {
    return 0xfffd;
  }
  value &= (1u << (7 - count)) - 1;
  for (size_t i = 1; i < count; i++) {
    value = (value << 6) | (bytes[i] & 0x3f);
  }
  return value;
}

static unsigned word_property(const char *s, size_t at) {
  uint32_t value = text_point(s, at);
  size_t low = 0, high = sizeof word_properties / sizeof *word_properties;
  while (low < high) {
    size_t mid = low + (high - low) / 2;
    if (word_properties[mid].last < value) {
      low = mid + 1;
    } else {
      high = mid;
    }
  }
  return low < sizeof word_properties / sizeof *word_properties &&
                 word_properties[low].first <= value
             ? word_properties[low].property
             : WORD_OTHER;
}

static int word_ignored(unsigned property) {
  return property == WORD_EXTEND || property == WORD_FORMAT || property == WORD_ZWJ;
}

int text_joins(const char *s, size_t at) {
  if (!at || (unsigned char)s[at] < 0x80) {
    return 0;
  }
  unsigned property = word_property(s, at);
  size_t before = previous(s, at);
  if (property == WORD_REGIONAL_INDICATOR) {
    int half = 0;
    while (word_property(s, before) == WORD_REGIONAL_INDICATOR) {
      half = !half;
      if (!before) {
        break;
      }
      before = previous(s, before);
    }
    return half;
  }
  return property == WORD_EXTEND || property == WORD_ZWJ ||
         ((property & WORD_PICTOGRAPHIC) && word_property(s, before) == WORD_ZWJ);
}

static int word_newline(unsigned property) {
  return property == WORD_CR || property == WORD_LF || property == WORD_NEWLINE;
}

static int word_letter(unsigned property) {
  return property == WORD_ALETTER || property == WORD_HEBREW_LETTER;
}

static int word_middle(unsigned property) {
  return property == WORD_MIDNUMLET || property == WORD_SINGLE_QUOTE;
}

static size_t word_previous(const char *s, size_t at) {
  while (at) {
    at = previous(s, at);
    if (!word_ignored(word_property(s, at) & 31)) {
      return at;
    }
  }
  return SIZE_MAX;
}

static size_t word_next(const char *s, size_t at) {
  at = next(s, at);
  while (s[at] && word_ignored(word_property(s, at) & 31)) {
    at = next(s, at);
  }
  return at;
}

int (*text_input_dictionary)(const char *, size_t, size_t *, size_t *);

/* Thai, Lao, Burmese and Khmer, whose words only a dictionary knows. */
static int word_unspaced(uint32_t c) {
  return (c >= 0xe00 && c <= 0xeff) || (c >= 0x1000 && c <= 0x109f) ||
         (c >= 0x1780 && c <= 0x17ff);
}

static int word_ideograph(uint32_t c) {
  return (c >= 0x3040 && c <= 0x30ff) || (c >= 0x3400 && c <= 0x9fff) ||
         (c >= 0x20000 && c <= 0x3ffff);
}

static int word_boundary(const char *s, size_t at, unsigned regional, int selection) {
  if (!at || !s[at]) {
    return 1;
  }
  size_t left = previous(s, at);
  unsigned raw = word_property(s, left), right = word_property(s, at);
  unsigned a = raw & 31, b = right & 31;
  if (a == WORD_CR && b == WORD_LF) {
    return 0;
  }
  if (word_newline(a) || word_newline(b)) {
    return 1;
  }
  if ((a == WORD_ZWJ && (right & WORD_PICTOGRAPHIC)) ||
      (a == WORD_WSEGSPACE && b == WORD_WSEGSPACE) || word_ignored(b)) {
    return 0;
  }
  if (word_ignored(a)) {
    left = word_previous(s, at);
    if (left == SIZE_MAX) {
      return 1;
    }
    raw = word_property(s, left);
    a = raw & 31;
  }
  if (selection &&
      ((raw & right & WORD_PICTOGRAPHIC) ||
       (word_unspaced(text_point(s, left)) && word_unspaced(text_point(s, at))))) {
    return 0;
  }
  size_t before = word_previous(s, left), after = word_next(s, at);
  unsigned p = before == SIZE_MAX ? WORD_OTHER : word_property(s, before) & 31;
  unsigned q = s[after] ? word_property(s, after) & 31 : WORD_OTHER;
  int a_middle = a == WORD_MIDLETTER || word_middle(a);
  int b_middle = b == WORD_MIDLETTER || word_middle(b);
  if (selection) {
    a_middle &= text_point(s, left) != '.' && text_point(s, left) != ':';
    b_middle &= text_point(s, at) != '.' && text_point(s, at) != ':';
  }
  if ((word_letter(a) && word_letter(b)) ||
      (word_letter(a) && b_middle && word_letter(q)) ||
      (word_letter(p) && a_middle && word_letter(b)) ||
      (a == WORD_HEBREW_LETTER && b == WORD_SINGLE_QUOTE) ||
      (a == WORD_HEBREW_LETTER && b == WORD_DOUBLE_QUOTE && q == WORD_HEBREW_LETTER) ||
      (p == WORD_HEBREW_LETTER && a == WORD_DOUBLE_QUOTE && b == WORD_HEBREW_LETTER) ||
      (a == WORD_NUMERIC && b == WORD_NUMERIC) ||
      (word_letter(a) && b == WORD_NUMERIC) || (a == WORD_NUMERIC && word_letter(b)) ||
      (p == WORD_NUMERIC && (a == WORD_MIDNUM || word_middle(a)) &&
       b == WORD_NUMERIC) ||
      (a == WORD_NUMERIC && (b == WORD_MIDNUM || word_middle(b)) &&
       q == WORD_NUMERIC) ||
      (a == WORD_KATAKANA && b == WORD_KATAKANA) ||
      ((word_letter(a) || a == WORD_NUMERIC || a == WORD_KATAKANA ||
        a == WORD_EXTENDNUMLET) &&
       b == WORD_EXTENDNUMLET) ||
      (a == WORD_EXTENDNUMLET &&
       (word_letter(b) || b == WORD_NUMERIC || b == WORD_KATAKANA)) ||
      (a == WORD_REGIONAL_INDICATOR && b == WORD_REGIONAL_INDICATOR && regional % 2)) {
    return 0;
  }
  return 1;
}

void text_input_unit(const TextInput *input, size_t cursor, int unit, size_t *start,
                     size_t *end) {
  const char *s = input->value;
  size_t length = strlen(s);
  if (cursor > length) {
    cursor = length;
  }
  while (cursor && ((unsigned char)s[cursor] & 0xc0) == 0x80) {
    cursor--;
  }
  if (unit == TEXT_INPUT_ALL) {
    *start = 0;
    *end = length;
  } else if (unit == TEXT_INPUT_LINE) {
    *start = *end = cursor;
    while (*start && s[*start - 1] != '\n' && s[*start - 1] != '\r') {
      *start = previous(s, *start);
    }
    while (s[*end] && s[*end] != '\n' && s[*end] != '\r') {
      *end = next(s, *end);
    }
    if (s[*end] == '\r') {
      (*end)++;
    }
    if (s[*end] == '\n') {
      (*end)++;
    }
  } else if (unit == TEXT_INPUT_WORD && length) {
    if (cursor == length) {
      cursor = previous(s, cursor);
    }
    uint32_t c = text_point(s, cursor);
    if (text_input_dictionary && (word_unspaced(c) || word_ideograph(c)) &&
        text_input_dictionary(s, cursor, start, end)) {
      return;
    }
    *start = 0;
    unsigned regional = 0;
    for (size_t at = 0; s[at];) {
      unsigned property = word_property(s, at) & 31;
      if (!word_ignored(property)) {
        regional = property == WORD_REGIONAL_INDICATOR ? regional + 1 : 0;
      }
      at = next(s, at);
      if (word_boundary(s, at, regional, 1)) {
        if (at > cursor) {
          *end = at;
          return;
        }
        *start = at;
      }
    }
    *end = length;
  } else {
    *start = *end = cursor;
  }
}

void text_input_point(TextInput *input, size_t cursor, int extend, int unit) {
  if (unit == TEXT_INPUT_CHARACTER) {
    text_input_select(input, cursor, extend);
    return;
  }
  size_t start, end;
  text_input_unit(input, cursor, unit, &start, &end);
  int backwards = extend && input->anchor > end;
  if (extend && input->anchor < start) {
    start = input->anchor;
  } else if (backwards) {
    end = input->anchor;
  }
  input->anchor = backwards ? end : start;
  input->cursor = backwards ? start : end;
  input->drag_start = start;
  input->drag_end = end;
  input->drag_unit = unit;
}

void text_input_drag(TextInput *input, size_t cursor) {
  if (!input->drag_unit) {
    text_input_select(input, cursor, 1);
    return;
  }
  size_t start, end;
  text_input_unit(input, cursor, input->drag_unit, &start, &end);
  if (end <= input->drag_start) {
    input->anchor = input->drag_end;
    input->cursor = start;
  } else {
    input->anchor = input->drag_start;
    input->cursor = start >= input->drag_end ? end : input->drag_end;
  }
}

char *text_input_mask(const char *value) {
  size_t length = text_input_masked(value, strlen(value));
  char *result = allocate(length + 1);
  for (size_t at = 0; at < length; at += TEXT_INPUT_BULLET) {
    memcpy(result + at, "\xe2\x80\xa2", TEXT_INPUT_BULLET);
  }
  result[length] = 0;
  return result;
}

size_t text_input_masked(const char *value, size_t at) {
  size_t characters = 0;
  for (size_t i = 0; value[i] && i < at; i = next(value, i)) {
    characters++;
  }
  return characters * TEXT_INPUT_BULLET;
}

size_t text_input_unmasked(const char *value, size_t at) {
  size_t byte = 0;
  for (size_t left = at / TEXT_INPUT_BULLET; left && value[byte]; left--) {
    byte = next(value, byte);
  }
  return byte;
}

static int space(const char *s, size_t at) {
  return s[at] == ' ' || s[at] == '\t' || s[at] == '\r' || s[at] == '\n';
}

int text_input_blank(const TextInput *input, size_t start, size_t end) {
  while (start < end && space(input->value, start)) {
    start++;
  }
  return start >= end;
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
  input->drag_unit = 0;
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
  input->drag_unit = 0;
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
  input->drag_unit = 0;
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
  input->drag_unit = 0;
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
