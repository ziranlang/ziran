/* The POSIX DOM host already measures advances in logical order. FriBidi
 * supplies visual order and embedding levels. Keep the UTF-16 stops unchanged
 * so DOM endpoints remain valid on both sides of a directional boundary. */
#include <fribidi/fribidi.h>

static int text_rtl(ZxRuntime *r, Node *node) {
  char direction[CSS_VALUE];
  cascaded_style(r, node, NULL, "direction", direction);
  return !strcmp(*direction ? direction : direction_of(r, node), "rtl");
}

static void bidi_line(const LayoutBox *line, ZxValue text, int rtl) {
  static _Thread_local __typeof__(fribidi_log2vis) *reorder;
  if (!reorder) {
    void *library = dlopen("libfribidi.so.0", RTLD_NOW | RTLD_LOCAL);
    if (!library || !(reorder = dlsym(library, "fribidi_log2vis"))) {
      page_error("DOM bidirectional text requires FriBidi");
    }
  }
  size_t start = line->stop_start, count = line->stop_end - start - 1;
  if (count > INT_MAX) {
    page_error("DOM line too long");
  }
  FriBidiChar *chars = calloc(count, sizeof *chars);
  FriBidiStrIndex *visual = calloc(count, sizeof *visual);
  FriBidiLevel *levels = calloc(count, sizeof *levels);
  if (!chars || !visual || !levels) {
    free(chars);
    free(visual);
    free(levels);
    page_error("out of memory");
  }
  for (size_t i = 0; i < count; i++) {
    size_t at = page.stops[start + i].offset;
    unsigned c = text.heap->text[at];
    if (c >= 0xd800 && c <= 0xdbff && at + 1 < text.heap->length) {
      unsigned low = text.heap->text[at + 1];
      if (low >= 0xdc00 && low <= 0xdfff) {
        c = 0x10000 + ((c - 0xd800) << 10) + low - 0xdc00;
      }
    }
    chars[i] = c;
  }
  FriBidiParType base = rtl ? FRIBIDI_PAR_RTL : FRIBIDI_PAR_LTR;
  int ok = reorder(chars, (int)count, &base, NULL, NULL, visual, levels);
  double x = 0;
  for (size_t i = 0; ok && i < count;) {
    size_t lo = visual[i], hi = lo + 1;
    while (lo && levels[lo - 1] == levels[visual[i]]) {
      lo--;
    }
    while (hi < count && levels[hi] == levels[lo]) {
      hi++;
    }
    double width = page.stops[start + hi].x - page.stops[start + lo].x;
    page.runs = page_grow(page.runs, page.run_count, &page.run_room, sizeof *page.runs);
    page.runs[page.run_count++] = (TextRun){start + lo, start + hi, x, levels[lo] & 1};
    x += width;
    i += hi - lo;
  }
  free(chars);
  free(visual);
  free(levels);
  if (!ok) {
    page_error("cannot resolve DOM text direction");
  }
}

static void text_runs(ZxRuntime *r, Node *node, Node *text, size_t first_box) {
  int rtl = text_rtl(r, node);
  ZxValue data = zx_void();
  for (size_t i = 0; i < text->html.data_length; i++) {
    if (rtl || (unsigned char)text->html.data[i] >= 0x80) {
      data = text_content(r, text);
      break;
    }
  }
  for (size_t i = first_box; i < page.box_count; i++) {
    LayoutBox *line = &page.boxes[i];
    line->run_start = page.run_count;
    if (data.type != ZX_VOID) {
      bidi_line(line, data, rtl);
    } else {
      page.runs =
          page_grow(page.runs, page.run_count, &page.run_room, sizeof *page.runs);
      page.runs[page.run_count++] =
          (TextRun){line->stop_start, line->stop_end - 1, 0, 0};
    }
    line->run_end = page.run_count;
  }
}

static double run_x(const TextRun *run, size_t index) {
  double coordinate = page.stops[index].x;
  return run->x + (run->rtl ? page.stops[run->last].x - coordinate
                            : coordinate - page.stops[run->first].x);
}
