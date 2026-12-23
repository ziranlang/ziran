/* Run with make -j1 -f tests/ui/text_selection.mk check-text-selection.
 * Compare editable layouts against fresh calculations with deterministic
 * metrics, using the same implementation for both. */
#include "ui/text_layout.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t measured, comparisons;
static const char *step;
static char text[65536];

int platform_text_width(int font, float size, int weight, int italic, float spacing,
                        const char *s) {
  measured++;
  int width = 0, points = 0;
  unsigned char previous = 0;
  while (*s) {
    unsigned char c = (unsigned char)*s++;
    int advance = c == '\t' ? 4 : c == 'W' ? 2 : 1;
    if (c >= 128) {
      advance = c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : 2;
      while (((unsigned char)*s & 0xc0) == 0x80) {
        s++;
      }
    }
    width += advance + font + (int)size / 10 + weight / 60 + italic;
    /* A deterministic shaping interaction as well as variable scalar widths. */
    if (previous == 'f' && c == 'i') {
      width--;
    }
    previous = c;
    points++;
  }
  return width + (int)(spacing * (points > 0 ? points - 1 : 0));
}

static void require(int condition, const char *detail) {
  if (!condition) {
    fprintf(stderr, "editor-wrap: %s: %s\n", step, detail);
    abort();
  }
}

static void equivalent(int width, int multiline, TextFont font, const TextRun *runs,
                       size_t count) {
  TextLayout cached, fresh;
  text_layout_init_runs(&cached, text, width, multiline, font, runs, count);
  text_layout_clear_cache();
  text_layout_init_runs(&fresh, text, width, multiline, font, runs, count);
  require(cached.length == fresh.length && cached.count == fresh.count,
          "length or row count differs");
  for (size_t row = 0; row < fresh.count; row++) {
    TextLine a = cached.lines[row], b = fresh.lines[row];
    if (a.start != b.start || a.end != b.end || a.next != b.next) {
      fprintf(stderr, "row %zu cached=%zu,%zu,%zu fresh=%zu,%zu,%zu\n", row, a.start,
              a.end, a.next, b.start, b.end, b.next);
      require(0, "row offsets differ");
    }
    require(text_layout_width(&cached, a.start, a.end) ==
                text_layout_width(&fresh, b.start, b.end),
            "row width differs");
    int probes[] = {-3, 0, 1, width / 4, width / 2, width - 1, width, width + 7};
    for (size_t i = 0; i < sizeof probes / sizeof *probes; i++) {
      int upstream_a = -1, upstream_b = -1;
      size_t hit_a = text_layout_hit(&cached, row, probes[i], &upstream_a);
      size_t hit_b = text_layout_hit(&fresh, row, probes[i], &upstream_b);
      require(hit_a == hit_b && upstream_a == upstream_b, "hit mapping differs");
    }
  }
  for (size_t at = 0; at <= fresh.length; at++) {
    if (((unsigned char)text[at] & 0xc0) == 0x80) {
      continue;
    }
    for (int upstream = 0; upstream <= 1; upstream++) {
      require(text_layout_row(&cached, at, upstream) ==
                  text_layout_row(&fresh, at, upstream),
              "row mapping differs");
    }
  }
  text_layout_dispose(&cached);
  text_layout_dispose(&fresh);
  comparisons++;
}

static void edit(size_t at, size_t remove, const char *insert) {
  size_t length = strlen(text), add = strlen(insert);
  require(at <= length && remove <= length - at, "invalid test edit");
  require(length - remove + add < sizeof text, "test buffer too small");
  memmove(text + at + add, text + at + remove, length - at - remove + 1);
  memcpy(text + at, insert, add);
}

static void paragraph(void) {
  text[0] = 0;
  for (int i = 0; i < 80; i++) {
    strcat(text, "the quiet morning over the hills brings another page of words ");
  }
}

static void edits(void) {
  paragraph();
  TextFont font = {0};
  step = "long paragraph initial";
  equivalent(60, 1, font, NULL, 0);
  step = "unchanged long paragraph";
  equivalent(60, 1, font, NULL, 0);
  step = "append and backspace";
  for (int i = 0; i < 24; i++) {
    edit(strlen(text), 0, i % 3 ? "a" : " ");
    equivalent(60, 1, font, NULL, 0);
  }
  for (int i = 0; i < 24; i++) {
    edit(strlen(text) - 1, 1, "");
    equivalent(60, 1, font, NULL, 0);
  }
  step = "middle insertion and removal";
  for (int i = 0; i < 8; i++) {
    size_t at = 1200 + i * 37;
    edit(at, 0, "fresh words ");
    equivalent(60, 1, font, NULL, 0);
    edit(at, strlen("fresh words "), "");
    equivalent(60, 1, font, NULL, 0);
  }
  step = "first row insertion and removal";
  edit(0, 0, "first ");
  equivalent(60, 1, font, NULL, 0);
  edit(0, 6, "");
  equivalent(60, 1, font, NULL, 0);

  /* Changing a suffix in the first overflowing word can change the row before
   * the edited row. Reuse must account for the original wrap lookahead. */
  step = "overflowing word suffix";
  strcpy(text, "one twox");
  equivalent(7, 1, font, NULL, 0);
  edit(7, 1, "");
  equivalent(7, 1, font, NULL, 0);
  edit(7, 0, "x");
  equivalent(7, 1, font, NULL, 0);
  strcpy(text, "first word overflowing");
  equivalent(14, 1, font, NULL, 0);
  for (int i = 0; i < 9; i++) {
    edit(strlen(text) - 1, 1, "");
    equivalent(14, 1, font, NULL, 0);
  }
  step = "trailing spaces and hard breaks";
  strcpy(text, "one two");
  for (int i = 0; i < 5; i++) {
    equivalent(7, 1, font, NULL, 0);
    edit(strlen(text), 0, " ");
  }
  edit(strlen(text), 0, "x\r\n");
  equivalent(7, 1, font, NULL, 0);
  edit(strlen(text) - 1, 1, "");
  equivalent(7, 1, font, NULL, 0);
  edit(strlen(text) - 1, 1, "\n");
  equivalent(7, 1, font, NULL, 0);
  step = "UTF-8 and mixed newline edits";
  strcpy(text, "caf\xc3\xa9 \xe4\xb8\xad \xf0\x9f\x8c\x85\r\nalpha\rbeta\ngamma\r\n");
  equivalent(9, 1, font, NULL, 0);
  edit(5, 0, "\xf0\x9f\x8c\x85 ");
  equivalent(9, 1, font, NULL, 0);
  edit(5, 5, "");
  equivalent(9, 1, font, NULL, 0);
  edit(strlen(text), 0, "\xe4\xb8\xad");
  equivalent(9, 1, font, NULL, 0);
  edit(strlen(text) - 3, 3, "");
  equivalent(9, 1, font, NULL, 0);
  step = "empty and single scalar";
  text[0] = 0;
  equivalent(0, 1, font, NULL, 0);
  strcpy(text, "\xf0\x9f\x8c\x85");
  equivalent(1, 1, font, NULL, 0);
}

static void metrics(void) {
  paragraph();
  TextFont font = {0};
  step = "metrics and viewport invalidation";
  equivalent(60, 1, font, NULL, 0);
  for (int width = 59; width <= 61; width++) {
    equivalent(width, 1, font, NULL, 0);
  }
  font.font = 1;
  equivalent(60, 1, font, NULL, 0);
  font.size = 20;
  equivalent(60, 1, font, NULL, 0);
  font.weight = 60;
  equivalent(60, 1, font, NULL, 0);
  font.italic = 1;
  equivalent(60, 1, font, NULL, 0);
  font.spacing = .5f;
  equivalent(60, 1, font, NULL, 0);
  equivalent(60, 0, font, NULL, 0);
  equivalent(60, 1, font, NULL, 0);
  text_layout_clear_cache();
  equivalent(60, 1, font, NULL, 0);

  step = "mixed styles and inline boxes";
  strcpy(
      text,
      "small words \xef\xbf\xbc wide words caf\xc3\xa9 \xf0\x9f\x8c\x85 final words");
  TextRun runs[] = {{.end = 12, .font = {0}},
                    {.end = 15, .box_width = 11},
                    {.end = 32, .font = {.size = 20, .weight = 60}},
                    {.end = strlen(text), .font = {.italic = 1, .spacing = .5f}}};
  equivalent(30, 1, (TextFont){0}, runs, 4);
  runs[1].box_width = 25;
  equivalent(30, 1, (TextFont){0}, runs, 4);
  runs[2].font.size = 10;
  equivalent(30, 1, (TextFont){0}, runs, 4);
  runs[0].color = 0xff123456;
  runs[3].decoration = 3;
  equivalent(30, 1, (TextFont){0}, runs, 4);
  edit(strlen(text), 0, " more");
  runs[3].end = strlen(text);
  equivalent(30, 1, (TextFont){0}, runs, 4);
  edit(15, 0, "new ");
  runs[2].end += 4;
  runs[3].end += 4;
  equivalent(30, 1, (TextFont){0}, runs, 4);
  edit(15, 4, "");
  runs[2].end -= 4;
  runs[3].end -= 4;
  equivalent(30, 1, (TextFont){0}, runs, 4);
  equivalent(31, 1, (TextFont){0}, runs, 4);
}

static size_t measure_layout(size_t *rows) {
  TextLayout layout;
  measured = 0;
  text_layout_init_runs(&layout, text, 60, 1, (TextFont){0}, NULL, 0);
  size_t calls = measured;
  *rows = layout.count;
  text_layout_dispose(&layout);
  return calls;
}

static void performance(void) {
  step = "measurement reuse";
  paragraph();
  text_layout_clear_cache();
  size_t rows;
  size_t cold = measure_layout(&rows);
  require(rows >= 80, "performance fixture needs at least 80 wrapped rows");
  size_t unchanged = measure_layout(&rows);
  edit(strlen(text), 0, "fresh");
  size_t append = measure_layout(&rows);
  edit(strlen(text) - 1, 1, "");
  size_t backspace = measure_layout(&rows);
  printf("measured calls cold=%zu unchanged=%zu append=%zu backspace=%zu rows=%zu\n",
         cold, unchanged, append, backspace, rows);
  fflush(stdout);
  require(cold > 100, "performance fixture did not exercise measurement");
  require(unchanged <= cold / 10, "unchanged pass did not reuse measurements");
  require(append <= cold / 4, "tail append remeasured too much unchanged text");
  require(backspace <= cold / 4, "tail backspace remeasured too much unchanged text");
}

int main(void) {
  edits();
  metrics();
  printf("editor-wrap: %zu fresh-layout comparisons passed\n", comparisons);
  performance();
  text_layout_clear_cache();
  puts("editor-wrap: passed editable wrap correctness and measurement reuse");
  return 0;
}
