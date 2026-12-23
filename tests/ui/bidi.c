/* Compares lines of mixed text with Unicode's own cases.
 * Compile with src/ui/bidi.c, src/ui/text_layout.c and src/ui/text_input.c, and pass
 * BidiTest.txt and BidiCharacterTest.txt of https://www.unicode.org/Public/17.0.0/ucd/.
 */
#include "ui/bidi.h"
#include "ui/text_input.h"
#include "ui/text_layout.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { LINE = 1 << 14, MOST = 1024 };

/* A character of each type, in the order of BidiType. */
static const struct {
  const char *name;
  uint32_t point;
} types[] = {{"L", 'a'},      {"R", 0x5d0},    {"AL", 0x627},   {"EN", '1'},
             {"ES", '+'},     {"ET", '#'},     {"AN", 0x661},   {"CS", ','},
             {"NSM", 0x300},  {"BN", 0xad},    {"B", 0x2029},   {"S", '\t'},
             {"WS", ' '},     {"ON", '!'},     {"LRE", 0x202a}, {"LRO", 0x202d},
             {"RLE", 0x202b}, {"RLO", 0x202e}, {"PDF", 0x202c}, {"LRI", 0x2066},
             {"RLI", 0x2067}, {"FSI", 0x2068}, {"PDI", 0x2069}};

static int wrong;

int platform_text_width(int font, float size, int weight, int italic, float spacing,
                        const char *text) {
  (void)font;
  (void)size;
  (void)weight;
  (void)italic;
  (void)spacing;
  return (int)strlen(text);
}

static size_t encode(char *out, uint32_t c) {
  const int count = c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
  static const unsigned char lead[] = {0, 0, 0xc0, 0xe0, 0xf0};
  for (int i = count - 1; i > 0; i--) {
    out[i] = (char)(0x80 | (c & 0x3f));
    c >>= 6;
  }
  out[0] = (char)(lead[count] | c);
  return (size_t)count;
}

static int numbers(char *text, int *out) {
  int count = 0;
  for (char *part = strtok(text, " \t\n"); part; part = strtok(NULL, " \t\n")) {
    out[count++] = *part == 'x' ? -1 : atoi(part);
  }
  return count;
}

/* BASE is the level of the paragraph, or -1 when the case doesn't tell. */
static void check(const char *line, const uint32_t *points, size_t count, int direction,
                  int base, const int *levels, const int *order, int shown) {
  static char text[MOST * 4];
  static size_t places[MOST];
  size_t length = 0;
  for (size_t i = 0; i < count; i++) {
    places[i] = length;
    length += encode(text + length, points[i]);
  }
  text[length] = 0;
  places[count] = length;
  TextLayout layout;
  text_layout_init(&layout, text, 0, 0, (TextFont){0});
  text_layout_direct(&layout, direction, NULL, 0);
  int same = base < 0 || text_layout_rtl(&layout, 0) == base, at = 0;
  size_t pieces;
  const TextPiece *piece = text_layout_pieces(&layout, 0, length, length, &pieces);
  for (size_t i = 0; i < pieces; i++, piece++) {
    for (size_t j = 0; j < count; j++) {
      const size_t place = piece->rtl ? count - 1 - j : j;
      if (places[place] < piece->start || places[place] >= piece->end ||
          levels[place] < 0) {
        continue; /* Rule X9 removes it: it has no place. */
      }
      same &=
          at < shown && order[at] == (int)place && piece->rtl == (levels[place] & 1);
      at++;
    }
  }
  same &= at == shown;
  text_layout_dispose(&layout);
  if (!same && wrong++ < 5) {
    fprintf(stderr, "direction %d: %s", direction, line);
  }
}

int main(int argc, char **argv) {
  static char line[LINE], copy[LINE];
  static uint32_t points[MOST];
  static int levels[MOST], order[MOST];
  int checked = 0, shown = 0;
  assert(argc == 3);
  FILE *file = fopen(argv[1], "r");
  assert(file);
  while (fgets(line, sizeof line, file)) {
    if (!strncmp(line, "@Levels:", 8)) {
      numbers(line + 8, levels);
    } else if (!strncmp(line, "@Reorder:", 9)) {
      shown = numbers(line + 9, order);
    } else if (!strchr("#@\n", *line)) {
      strcpy(copy, line);
      char *directions = strchr(copy, ';');
      *directions++ = 0;
      size_t count = 0;
      for (char *part = strtok(copy, " \t"); part; part = strtok(NULL, " \t")) {
        unsigned type = 0;
        while (strcmp(types[type].name, part)) {
          type++;
        }
        points[count++] = types[type].point;
      }
      const long wanted = strtol(directions, NULL, 16);
      for (int i = 0; i < 3; i++) {
        if (wanted & 1 << i) {
          check(line, points, count, i - 1, -1, levels, order, shown);
          checked++;
        }
      }
    }
  }
  fclose(file);
  const int first = checked;
  file = fopen(argv[2], "r");
  assert(file);
  while (fgets(line, sizeof line, file)) {
    if (strchr("#\n", *line)) {
      continue;
    }
    strcpy(copy, line);
    char *field[5], *at = copy;
    for (int i = 0; i < 5; i++) {
      field[i] = at;
      at = strchr(at, i < 4 ? ';' : '\n');
      *at++ = 0;
    }
    size_t count = 0;
    for (char *part = strtok(field[0], " "); part; part = strtok(NULL, " ")) {
      points[count++] = (uint32_t)strtoul(part, NULL, 16);
    }
    numbers(field[3], levels);
    shown = numbers(field[4], order);
    const int direction = atoi(field[1]);
    check(line, points, count, direction == 2 ? BIDI_AUTO : direction, atoi(field[2]),
          levels, order, shown);
    checked++;
  }
  fclose(file);
  printf("%s mixed text: %d of %d cases by type and %d by character are wrong\n",
         wrong ? "FAIL" : "PASS", wrong, first, checked - first);
  return wrong != 0;
}
