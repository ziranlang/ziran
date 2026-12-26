/* The POSIX DOM host already measures advances in logical order. FriBidi
 * supplies visual order and embedding levels. Keep the UTF-16 stops unchanged
 * so DOM endpoints remain valid on both sides of a directional boundary. */
#include <fribidi/fribidi.h>

static int text_rtl(ZxRuntime *r, Node *node) {
  char direction[CSS_VALUE];
  cascaded_style(r, node, NULL, "direction", direction);
  return !strcmp(*direction ? direction : direction_of(r, node), "rtl");
}

static int run_order(const void *left, const void *right) {
  const TextRun *a = left, *b = right;
  return (a->x > b->x) - (a->x < b->x);
}

/* Resolve neighboring inline Text nodes together. A visual run has one
 * owner even when its embedding level continues across a DOM boundary. */
static void bidi_group(size_t first, size_t limit, int rtl) {
  size_t count = 0;
  int complex = rtl;
  for (size_t i = first; i < limit; i++) {
    LayoutBox *box = &page.boxes[i];
    if (!box->stop_end) {
      continue;
    }
    count += box->stop_end - box->stop_start - 1;
    for (size_t j = box->stop_start; j + 1 < box->stop_end; j++) {
      complex |= page.stops[j].scalar >= 128;
    }
  }
  if (!count) {
    return;
  }
  if (!complex) {
    for (size_t i = first; i < limit; i++) {
      LayoutBox *box = &page.boxes[i];
      if (!box->stop_end) {
        continue;
      }
      box->run_start = page.run_count;
      page.runs =
          page_grow(page.runs, page.run_count, &page.run_room, sizeof *page.runs);
      page.runs[page.run_count++] = (TextRun){box->stop_start, box->stop_end - 1, 0, 0};
      box->run_end = page.run_count;
    }
    return;
  }
  static _Thread_local __typeof__(fribidi_log2vis) *reorder;
  if (!reorder) {
    void *library = dlopen("libfribidi.so.0", RTLD_NOW | RTLD_LOCAL);
    if (!library || !(reorder = dlsym(library, "fribidi_log2vis"))) {
      page_error("DOM bidirectional text requires FriBidi");
    }
  }
  if (count > INT_MAX) {
    page_error("DOM line too long");
  }
  FriBidiChar *chars = calloc(count, sizeof *chars);
  FriBidiStrIndex *visual = calloc(count, sizeof *visual);
  FriBidiLevel *levels = calloc(count, sizeof *levels);
  double *places = calloc(count, sizeof *places);
  if (!chars || !visual || !levels || !places) {
    free(chars);
    free(visual);
    free(levels);
    free(places);
    page_error("out of memory");
  }
  size_t at = 0;
  for (size_t i = first; i < limit; i++) {
    LayoutBox *box = &page.boxes[i];
    for (size_t j = box->stop_start; j + 1 < box->stop_end; j++) {
      chars[at++] = page.stops[j].scalar;
    }
  }
  FriBidiParType base = rtl ? FRIBIDI_PAR_RTL : FRIBIDI_PAR_LTR;
  int ok = reorder(chars, (int)count, &base, NULL, visual, NULL, levels);
  if (ok) {
    at = 0;
    for (size_t i = first; i < limit; i++) {
      LayoutBox *box = &page.boxes[i];
      for (size_t j = box->stop_start; j + 1 < box->stop_end; j++) {
        places[visual[at++]] = page.stops[j + 1].x - page.stops[j].x;
      }
    }
    double x = page.boxes[first].x;
    for (size_t i = 0; i < count; i++) {
      double width = places[i];
      places[i] = x;
      x += width;
    }
    at = 0;
    for (size_t i = first; i < limit; i++) {
      LayoutBox *box = &page.boxes[i];
      if (!box->stop_end) {
        continue;
      }
      box->run_start = page.run_count;
      double left = INFINITY, right = -INFINITY;
      for (size_t j = box->stop_start; j + 1 < box->stop_end;) {
        size_t lo = j, begin = at;
        do {
          j++;
          at++;
        } while (j + 1 < box->stop_end && levels[at] == levels[begin]);
        double origin = places[visual[begin]];
        for (size_t m = begin + 1; m < at; m++) {
          origin = fmin(origin, places[visual[m]]);
        }
        page.runs =
            page_grow(page.runs, page.run_count, &page.run_room, sizeof *page.runs);
        page.runs[page.run_count++] = (TextRun){lo, j, origin, levels[begin] & 1};
        left = fmin(left, origin);
        right = fmax(right, origin + page.stops[j].x - page.stops[lo].x);
      }
      box->run_end = page.run_count;
      box->x = left;
      box->width = right - left;
      for (size_t j = box->run_start; j < box->run_end; j++) {
        page.runs[j].x -= left;
      }
      if (box->run_end > box->run_start + 1) {
        qsort(page.runs + box->run_start, box->run_end - box->run_start,
              sizeof *page.runs, run_order);
      }
    }
  }
  free(chars);
  free(visual);
  free(levels);
  free(places);
  if (!ok) {
    page_error("cannot resolve DOM text direction");
  }
}

static void bidi_line(const Flow *flow) {
  size_t first = SIZE_MAX;
  double right = 0;
  for (size_t i = flow->first; i < page.box_count;) {
    LayoutBox *box = &page.boxes[i];
    int inline_box = box->line == LINE_OPEN || box->line == LINE_TEXT;
    if (first != SIZE_MAX &&
        (!inline_box || (box->stop_end && fabs(box->x - right) > 0.01))) {
      bidi_group(first, i, flow->rtl);
      first = SIZE_MAX;
    }
    if (box->stop_end) {
      if (first == SIZE_MAX) {
        first = i;
      }
      right = box->x + box->width;
    }
    i = !inline_box && box->last > i ? box->last : i + 1;
  }
  if (first != SIZE_MAX) {
    bidi_group(first, page.box_count, flow->rtl);
  }
  /* A reordered child also moves its enclosing inline hit target. */
  for (size_t i = page.box_count; i-- > flow->first;) {
    LayoutBox *box = &page.boxes[i];
    if (box->line != LINE_TEXT || box->stop_end || box->last <= i + 1) {
      continue;
    }
    double left = INFINITY, right_edge = -INFINITY;
    for (size_t j = i + 1; j < box->last;) {
      LayoutBox *child = &page.boxes[j];
      left = fmin(left, child->x);
      right_edge = fmax(right_edge, child->x + child->width);
      j = child->last > j ? child->last : j + 1;
    }
    box->x = left - box->border[LEFT] - box->padding[LEFT];
    box->width = right_edge - box->x + box->border[RIGHT] + box->padding[RIGHT];
  }
}

static double run_x(const TextRun *run, size_t index) {
  double coordinate = page.stops[index].x;
  return run->x + (run->rtl ? page.stops[run->last].x - coordinate
                            : coordinate - page.stops[run->first].x);
}
