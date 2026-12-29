#include "grid.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct {
  const char *cursor;
  CssLexeme token;
  const CssNumericContext *context;
} Parser;

static void next(Parser *p) {
  do {
    css_token_next(&p->cursor, &p->token);
  } while (p->token.kind == CSS_TOKEN_WHITESPACE);
}

static int word(const Parser *p, const char *text) {
  return p->token.kind == CSS_TOKEN_IDENT && !p->token.truncated &&
         !strcasecmp(p->token.text, text);
}

static int breadth(Parser *p, CssGridBreadth *out) {
  CssGridBreadth value;
  if (word(p, "auto") || word(p, "min-content") || word(p, "max-content")) {
    value = (CssGridBreadth){0, word(p, "auto")          ? CSS_GRID_AUTO
                                : word(p, "min-content") ? CSS_GRID_MIN_CONTENT
                                                         : CSS_GRID_MAX_CONTENT};
    next(p);
    *out = value;
    return 1;
  }
  if (p->token.kind == CSS_TOKEN_DIMENSION && !p->token.truncated &&
      !strcasecmp(p->token.text, "fr")) {
    if (!isfinite(p->token.number) || p->token.number < 0 || p->token.number > 1e6) {
      return 0;
    }
    value = (CssGridBreadth){p->token.number, CSS_GRID_FR};
    next(p);
    *out = value;
    return 1;
  }
  const char *start = p->token.start, *end = start + p->token.length;
  if (p->token.kind == CSS_TOKEN_FUNCTION) {
    int depth = 1;
    while (depth) {
      next(p);
      if (!p->token.kind || p->token.truncated) {
        return 0;
      }
      if (p->token.kind == CSS_TOKEN_FUNCTION || p->token.kind == '(') {
        depth++;
      } else if (p->token.kind == ')') {
        depth--;
      }
      if (depth > 32) {
        return 0;
      }
      end = p->token.start + p->token.length;
    }
  } else if (p->token.kind != CSS_TOKEN_NUMBER &&
             p->token.kind != CSS_TOKEN_PERCENTAGE &&
             p->token.kind != CSS_TOKEN_DIMENSION) {
    return 0;
  }
  char text[512];
  size_t length = end - start;
  if (length >= sizeof text) {
    return 0;
  }
  memcpy(text, start, length);
  text[length] = 0;
  CssNumeric number;
  if (!css_numeric_read(text, p->context, &number) || number.value < 0 ||
      number.value > 1e6) {
    return 0;
  }
  if (number.unit == CSS_NUM_NUMBER && number.value == 0) {
    number.unit = CSS_NUM_PX;
  }
  if (number.unit != CSS_NUM_PX && number.unit != CSS_NUM_PERCENT) {
    return 0;
  }
  value = (CssGridBreadth){number.value,
                           number.unit == CSS_NUM_PX ? CSS_GRID_PX : CSS_GRID_PERCENT};
  next(p);
  *out = value;
  return 1;
}

static int track(Parser *p, CssGridTrack *out) {
  CssGridTrack result = {0};
  int minmax =
      p->token.kind == CSS_TOKEN_FUNCTION && !strcasecmp(p->token.text, "minmax");
  int fit =
      p->token.kind == CSS_TOKEN_FUNCTION && !strcasecmp(p->token.text, "fit-content");
  if (minmax) {
    next(p);
    if (!breadth(p, &result.min) || result.min.unit == CSS_GRID_FR ||
        p->token.kind != ',') {
      return 0;
    }
    next(p);
    if (!breadth(p, &result.max) || p->token.kind != ')') {
      return 0;
    }
    next(p);
  } else if (fit) {
    next(p);
    if (!breadth(p, &result.max) || result.max.unit > CSS_GRID_PERCENT ||
        p->token.kind != ')') {
      return 0;
    }
    result.min.unit = CSS_GRID_AUTO;
    result.fit = 1;
    next(p);
  } else {
    if (!breadth(p, &result.max)) {
      return 0;
    }
    result.min = result.max;
    if (result.max.unit == CSS_GRID_FR) {
      result.min = (CssGridBreadth){0, CSS_GRID_AUTO};
    }
  }
  *out = result;
  return 1;
}

static int list(Parser *p, CssGridTracks *out, int repeat) {
  while (p->token.kind && p->token.kind != ')') {
    if (p->token.kind == CSS_TOKEN_FUNCTION && !strcasecmp(p->token.text, "repeat")) {
      if (repeat) {
        return 0;
      }
      next(p);
      if (p->token.kind != CSS_TOKEN_NUMBER || !p->token.integer ||
          p->token.number < 1 || p->token.number > CSS_GRID_TRACKS) {
        return 0;
      }
      unsigned count = p->token.number;
      next(p);
      if (p->token.kind != ',') {
        return 0;
      }
      next(p);
      CssGridTracks body = {0};
      if (!list(p, &body, 1) || !body.count || p->token.kind != ')' ||
          count * body.count > CSS_GRID_TRACKS - out->count) {
        return 0;
      }
      next(p);
      for (unsigned i = 0; i < count; i++) {
        memcpy(out->tracks + out->count, body.tracks, body.count * sizeof *body.tracks);
        out->count += body.count;
      }
    } else {
      if (out->count == CSS_GRID_TRACKS || !track(p, &out->tracks[out->count])) {
        return 0;
      }
      out->count++;
    }
  }
  return out->count > 0;
}

int css_grid_read(const char *text, const CssNumericContext *context,
                  CssGridTracks *out) {
  if (!text || !context || !out || strlen(text) >= sizeof out->text) {
    return 0;
  }
  Parser p = {.cursor = text, .context = context};
  next(&p);
  CssGridTracks result = {0};
  result.context = *context;
  if (word(&p, "none")) {
    next(&p);
  } else if (!list(&p, &result, 0)) {
    return 0;
  }
  if (p.token.kind) {
    return 0;
  }
  strcpy(result.text, text);
  *out = result;
  return 1;
}

static CssGridTracks *lists;

const CssGridTracks *css_grid_intern(const char *text,
                                     const CssNumericContext *context) {
  for (CssGridTracks *list = lists; list; list = list->next) {
    if (!strcmp(list->text, text) && list->context.em == context->em &&
        list->context.rem == context->rem &&
        list->context.viewport_width == context->viewport_width &&
        list->context.viewport_height == context->viewport_height) {
      return list;
    }
  }
  CssGridTracks parsed;
  if (!css_grid_read(text, context, &parsed)) {
    return NULL;
  }
  CssGridTracks *entry = malloc(sizeof *entry);
  if (!entry) {
    return NULL;
  }
  *entry = parsed;
  entry->next = lists;
  lists = entry;
  return entry;
}

void css_grid_reset(void) {
  while (lists) {
    CssGridTracks *next = lists->next;
    free(lists);
    lists = next;
  }
}

static double size(CssGridBreadth value, double available, double min, double max) {
  switch (value.unit) {
  case CSS_GRID_PX:
    return value.value;
  case CSS_GRID_PERCENT:
    return available >= 0 ? available * value.value / 100 : min;
  case CSS_GRID_MAX_CONTENT:
    return max;
  default:
    return min;
  }
}

int css_grid_resolve(const CssGridTracks *list, double available, double gap,
                     const double *min_content, const double *max_content, double *out,
                     unsigned capacity) {
  if (!list || !out || list->count > CSS_GRID_TRACKS || list->count > capacity ||
      !isfinite(available) || !isfinite(gap) || gap < 0 || gap > 1e6 ||
      available > 1e9) {
    return 0;
  }
  double values[CSS_GRID_TRACKS], limits[CSS_GRID_TRACKS], fraction[CSS_GRID_TRACKS];
  unsigned count = list->count;
  double used = count ? gap * (count - 1) : 0;
  for (unsigned i = 0; i < count; i++) {
    double min = min_content ? min_content[i] : 0,
           max = max_content ? max_content[i] : min;
    if (!isfinite(min) || !isfinite(max) || min < 0 || max < min || max > 1e9) {
      return 0;
    }
    const CssGridTrack *track = &list->tracks[i];
    values[i] = size(track->min, available, min, max);
    limits[i] = size(track->max, available, min, max);
    if (track->max.unit == CSS_GRID_AUTO ||
        (track->max.unit == CSS_GRID_PERCENT && available < 0)) {
      limits[i] = max;
    }
    if (track->fit) {
      limits[i] = fmin(limits[i], max);
    }
    limits[i] = fmax(values[i], limits[i]);
    fraction[i] = track->max.unit == CSS_GRID_FR ? track->max.value : 0;
    used += values[i];
  }
  if (available < 0) {
    double flex = 0;
    for (unsigned i = 0; i < count; i++) {
      double max = max_content ? max_content[i] : values[i];
      if (fraction[i] > 0) {
        flex = fmax(flex, fmax(values[i], max) / fmax(1, fraction[i]));
      } else {
        values[i] = limits[i];
      }
    }
    for (unsigned i = 0; i < count; i++) {
      if (fraction[i] > 0) {
        values[i] = fmax(values[i], flex * fraction[i]);
      }
    }
  } else {
    double free = fmax(0, available - used);
    for (unsigned round = 0; round < count; round++) {
      unsigned growing = 0;
      for (unsigned i = 0; i < count; i++) {
        if (!fraction[i] && limits[i] > values[i] + 1e-9) {
          growing++;
        }
      }
      if (!growing || free <= 1e-9) {
        break;
      }
      double share = free / growing;
      for (unsigned i = 0; i < count; i++) {
        if (!fraction[i]) {
          double add = fmin(share, fmax(0, limits[i] - values[i]));
          values[i] += add;
          free -= add;
        }
      }
    }
    unsigned char frozen[CSS_GRID_TRACKS] = {0};
    for (unsigned round = 0; round <= count; round++) {
      double total = 0, room = available - (count ? gap * (count - 1) : 0);
      for (unsigned i = 0; i < count; i++) {
        if (fraction[i] > 0 && !frozen[i]) {
          total += fraction[i];
        } else {
          room -= values[i];
        }
      }
      double flex = fmax(0, room) / fmax(1, total);
      int retry = 0;
      for (unsigned i = 0; i < count; i++) {
        if (fraction[i] > 0 && !frozen[i] && values[i] > flex * fraction[i]) {
          frozen[i] = 1;
          retry = 1;
        }
      }
      if (retry) {
        continue;
      }
      for (unsigned i = 0; i < count; i++) {
        if (fraction[i] > 0 && !frozen[i]) {
          values[i] = flex * fraction[i];
        }
      }
      break;
    }
    used = count ? gap * (count - 1) : 0;
    unsigned stretch = 0;
    for (unsigned i = 0; i < count; i++) {
      used += values[i];
      if (list->tracks[i].max.unit == CSS_GRID_AUTO && !list->tracks[i].fit) {
        stretch++;
      }
    }
    if (stretch && used < available) {
      for (unsigned i = 0; i < count; i++) {
        if (list->tracks[i].max.unit == CSS_GRID_AUTO && !list->tracks[i].fit) {
          values[i] += (available - used) / stretch;
        }
      }
    }
  }
  memcpy(out, values, count * sizeof *out);
  return 1;
}

int css_grid_line(const char *text, short *out) {
  Parser p = {.cursor = text};
  next(&p);
  if (word(&p, "auto")) {
    next(&p);
    if (p.token.kind) {
      return 0;
    }
    *out = 0;
    return 1;
  }
  int span = word(&p, "span");
  if (span) {
    next(&p);
  }
  if (p.token.kind != CSS_TOKEN_NUMBER || !p.token.integer || !p.token.number ||
      p.token.number < (span ? 1 : -(CSS_GRID_TRACKS + 1)) ||
      p.token.number > CSS_GRID_TRACKS + (span ? 0 : 1)) {
    return 0;
  }
  int number = p.token.number;
  next(&p);
  if (!span && word(&p, "span")) {
    span = 1;
    next(&p);
    if (number < 1 || number > CSS_GRID_TRACKS) {
      return 0;
    }
  }
  if (p.token.kind) {
    return 0;
  }
  *out = number + (span ? CSS_GRID_SPAN : 0);
  return 1;
}

/* Negative lines count back from the end of the explicit grid. */
static int line_from_start(int line, unsigned tracks) {
  if (line >= 0) {
    return line;
  }
  int counted = (int)tracks + 2 + line;
  return counted < 1 ? 1 : counted;
}

static void axis(const short lines[2], unsigned tracks, int *start, unsigned *span) {
  int a = line_from_start(lines[0], tracks), b = line_from_start(lines[1], tracks);
  unsigned length = a > CSS_GRID_SPAN   ? a - CSS_GRID_SPAN
                    : b > CSS_GRID_SPAN ? b - CSS_GRID_SPAN
                                        : 1;
  if (a > CSS_GRID_SPAN) {
    a = 0;
  }
  if (b > CSS_GRID_SPAN) {
    b = 0;
  }
  if (a && b) {
    if (a > b) {
      int swap = a;
      a = b;
      b = swap;
    }
    length = b > a ? (unsigned)(b - a) : 1;
  }
  *start = a ? a - 1 : b ? b - 1 - (int)length : -1;
  *span = length;
  if (*start < 0 && b) {
    *start = 0;
  }
}

static int room(unsigned char occupied[CSS_GRID_TRACKS][CSS_GRID_TRACKS], unsigned x,
                unsigned y, unsigned w, unsigned h, int mark) {
  if (x >= CSS_GRID_TRACKS || y >= CSS_GRID_TRACKS || w > CSS_GRID_TRACKS - x ||
      h > CSS_GRID_TRACKS - y) {
    return 0;
  }
  if (!mark) {
    for (unsigned r = y; r < y + h; r++) {
      for (unsigned c = x; c < x + w; c++) {
        if (occupied[r][c]) {
          return 0;
        }
      }
    }
  }
  if (mark) {
    for (unsigned r = y; r < y + h; r++) {
      for (unsigned c = x; c < x + w; c++) {
        occupied[r][c] = 1;
      }
    }
  }
  return 1;
}

int css_grid_place(CssGridItem *items, unsigned count, unsigned *columns,
                   unsigned *rows, unsigned flow) {
  if (!items || !columns || !rows || *columns > CSS_GRID_TRACKS ||
      *rows > CSS_GRID_TRACKS || count > CSS_GRID_TRACKS * CSS_GRID_TRACKS ||
      flow > 3) {
    return 0;
  }
  if (!count) {
    return 1;
  }
  /* Auto-placed single cells fill the grid without holes in either density
   * mode. Check the full extent before writing so failures leave it intact. */
  unsigned automatic = 0;
  while (automatic < count) {
    const CssGridItem *item = &items[automatic];
    if (item->column[0] || item->column[1] || item->row[0] || item->row[1]) {
      break;
    }
    automatic++;
  }
  if (automatic == count) {
    unsigned *major = flow & 1 ? rows : columns;
    unsigned *minor = flow & 1 ? columns : rows;
    unsigned across = *major ? *major : 1;
    unsigned required = (count + across - 1) / across;
    if (required > CSS_GRID_TRACKS) {
      return 0;
    }
    unsigned x = 0, y = 0;
    for (unsigned i = 0; i < count; i++) {
      items[i].x = flow & 1 ? y : x;
      items[i].y = flow & 1 ? x : y;
      items[i].width = items[i].height = 1;
      if (++x == across) {
        x = 0;
        y++;
      }
    }
    *major = across;
    if (*minor < required) {
      *minor = required;
    }
    return 1;
  }
  for (unsigned i = 0; i < count; i++) {
    for (unsigned axis = 0; axis < 2; axis++) {
      const short *lines = axis ? items[i].row : items[i].column;
      for (unsigned end = 0; end < 2; end++) {
        int value = lines[end];
        if (value < -(CSS_GRID_TRACKS + 1) ||
            (value > CSS_GRID_TRACKS + 1 &&
             (value <= CSS_GRID_SPAN || value > CSS_GRID_SPAN + CSS_GRID_TRACKS))) {
          return 0;
        }
      }
    }
  }
  CssGridItem *placed = malloc((count ? count : 1) * sizeof *placed);
  int *xs = malloc((count ? count : 1) * sizeof *xs),
      *ys = malloc((count ? count : 1) * sizeof *ys);
  if (!placed || !xs || !ys) {
    free(placed);
    free(xs);
    free(ys);
    return 0;
  }
  unsigned cols = flow & 1 ? *rows : *columns, rs = flow & 1 ? *columns : *rows;
  const unsigned explicit_cols = cols, explicit_rows = rs;
  if (!cols) {
    cols = 1;
  }
  if (!rs) {
    rs = 1;
  }
  unsigned char occupied[CSS_GRID_TRACKS][CSS_GRID_TRACKS] = {0};
  for (unsigned i = 0; i < count; i++) {
    placed[i] = items[i];
    axis(flow & 1 ? items[i].row : items[i].column, explicit_cols, &xs[i],
         &placed[i].width);
    axis(flow & 1 ? items[i].column : items[i].row, explicit_rows, &ys[i],
         &placed[i].height);
    if (xs[i] >= 0 && (unsigned)xs[i] + placed[i].width > cols) {
      cols = xs[i] + placed[i].width;
    }
    if (ys[i] >= 0 && (unsigned)ys[i] + placed[i].height > rs) {
      rs = ys[i] + placed[i].height;
    }
    if (placed[i].width > cols) {
      cols = placed[i].width;
    }
    if (cols > CSS_GRID_TRACKS || rs > CSS_GRID_TRACKS) {
      goto invalid;
    }
  }
  for (unsigned i = 0; i < count; i++) {
    if (xs[i] >= 0 && ys[i] >= 0) {
      if (!room(occupied, xs[i], ys[i], placed[i].width, placed[i].height, 1)) {
        goto invalid;
      }
      placed[i].x = xs[i];
      placed[i].y = ys[i];
    }
  }
  /* Items locked to a row precede fully automatic row-major placement. */
  for (unsigned i = 0; i < count; i++) {
    if (xs[i] < 0 && ys[i] >= 0) {
      unsigned x = 0;
      while (!room(occupied, x, ys[i], placed[i].width, placed[i].height, 0)) {
        if (++x == CSS_GRID_TRACKS) {
          goto invalid;
        }
      }
      room(occupied, x, ys[i], placed[i].width, placed[i].height, 1);
      placed[i].x = x;
      placed[i].y = ys[i];
      if (x + placed[i].width > cols) {
        cols = x + placed[i].width;
      }
    }
  }
  unsigned cursor_x = 0, cursor_y = 0;
  for (unsigned i = 0; i < count; i++) {
    if (ys[i] < 0) {
      unsigned x = flow & 2 ? 0 : cursor_x, y = flow & 2 ? 0 : cursor_y;
      if (xs[i] >= 0) {
        if ((unsigned)xs[i] < x) {
          y++;
        }
        x = xs[i];
      }
      for (;;) {
        if (x + placed[i].width > cols) {
          x = 0;
          y++;
          if (xs[i] >= 0) {
            x = xs[i];
          }
        }
        if (y >= CSS_GRID_TRACKS) {
          goto invalid;
        }
        if (room(occupied, x, y, placed[i].width, placed[i].height, 0)) {
          break;
        }
        if (xs[i] >= 0) {
          y++;
        } else {
          x++;
        }
      }
      room(occupied, x, y, placed[i].width, placed[i].height, 1);
      placed[i].x = x;
      placed[i].y = y;
      if (y + placed[i].height > rs) {
        rs = y + placed[i].height;
      }
      cursor_x = x;
      cursor_y = y;
    }
  }
  for (unsigned i = 0; i < count; i++) {
    if (flow & 1) {
      unsigned swap = placed[i].x;
      placed[i].x = placed[i].y;
      placed[i].y = swap;
      swap = placed[i].width;
      placed[i].width = placed[i].height;
      placed[i].height = swap;
    }
    items[i] = placed[i];
  }
  *columns = flow & 1 ? rs : cols;
  *rows = flow & 1 ? cols : rs;
  free(placed);
  free(xs);
  free(ys);
  return 1;
invalid:
  free(placed);
  free(xs);
  free(ys);
  return 0;
}
