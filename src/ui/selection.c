#include "selection.h"
#include "layout/internal.h"
#include "pointer.h"
#include "text_input.h"
#include "tree.h"
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* The color that text fields use for theirs. */
#define SELECTION_COLOR 0xb4d5fe

/* A stretch of an element's text as the lines show it, and its place in the whole. */
typedef struct {
  int owner;
  size_t part, from, to, at;
  int whole; /* The element with user-select: all around it, or -1. */
} Span;

/* What a line paints of a span. LINE is its place in the scene. */
typedef struct {
  int owner, line, inset, height, rtl;
  size_t at, length, lead; /* LEAD bytes come before the text in what is drawn. */
} Piece;

static struct {
  const Bundle *bundle;
  char *name; /* Finds the element after a change of the tree. */
  int root, end, nodes;
  int all; /* Select everything as soon as the text is known. */
  TextInput text;
  Span *spans;
  size_t span_count, span_room;
  Piece *pieces;
  size_t piece_count, piece_room;
  char *gathered;
  size_t length, room;
  int gap; /* A line break comes before the next text. */
} selection;

static void *grown(void *items, size_t count, size_t *room, size_t size) {
  if (count < *room) {
    return items;
  }
  *room = *room ? *room * 2 : 16;
  items = realloc(items, *room * size);
  if (!items) {
    bundle_fatal("cannot allocate the selection");
  }
  return items;
}

int ui_selectable(const Bundle *b, int index) {
  return b->style[b->node[index].style_id].user_select != USER_SELECT_NONE;
}

int ui_selection_active(void) {
  return selection.name != NULL;
}

void ui_selection_close(void) {
  free(selection.name);
  selection.name = NULL;
  selection.span_count = selection.piece_count = 0;
  selection.all = 0;
  text_input_dispose(&selection.text);
}

int ui_selection_open(const Bundle *b, int index) {
  ui_selection_close();
  if (index < 0 || !ui_selectable(b, index)) {
    return 0;
  }
  while (b->style[b->node[index].style_id].user_select != USER_SELECT_CONTAIN &&
         b->node[index].parent >= 0 && ui_selectable(b, b->node[index].parent)) {
    index = b->node[index].parent;
  }
  selection.bundle = b;
  selection.name = ui_capture_name(b, index);
  return 1;
}

static void append(const char *text, size_t length) {
  while (selection.length + length + 2 > selection.room) {
    selection.room = selection.room ? selection.room * 2 : 256;
    selection.gathered = realloc(selection.gathered, selection.room);
    if (!selection.gathered) {
      bundle_fatal("cannot allocate the selected text");
    }
  }
  if (selection.gap && selection.length) {
    selection.gathered[selection.length++] = '\n';
  }
  selection.gap = 0;
  memcpy(selection.gathered + selection.length, text, length);
  selection.length += length;
  selection.gathered[selection.length] = 0;
}

static void gather(Bundle *b, int index);

static void take(void *context, const LayoutTextRun *run) {
  Bundle *b = context;
  if (run->object >= 0) {
    gather(b, run->object);
    return;
  }
  if (!run->select || run->from == run->to) {
    return;
  }
  append(run->text + run->from, run->to - run->from);
  selection.spans = grown(selection.spans, selection.span_count, &selection.span_room,
                          sizeof *selection.spans);
  selection.spans[selection.span_count++] =
      (Span){run->owner,
             run->part,
             run->from,
             run->to,
             selection.length - (run->to - run->from),
             run->whole};
}

/* Appends the text of element INDEX in the order of the document. Controls keep
 * theirs. */
static void gather(Bundle *b, int index) {
  Node *n = &b->node[index];
  int kind = layout_node_kind(b, n);
  if (!layout_node_visible(b, index) || kind == ELEM_NONE || kind == ELEM_BUTTON ||
      kind == ELEM_INPUT || kind == ELEM_SVG || kind == ELEM_SCENE3D) {
    return;
  }
  int parted = layout_text_parted(n, &b->style[n->style_id]);
  size_t start = 0;
  for (int i = 0; i < n->nkids; i++) {
    int child = n->kids[i];
    const Node *kid = &b->node[child];
    if (layout_line_break(kid)) {
      continue;
    }
    int breaks = parted || layout_breaks_line(b, child);
    if (!breaks && kid->inline_offset) {
      continue; /* The text of this element contains it. */
    }
    if (breaks) {
      layout_text_runs(b, index, start, kid->parent_text_offset, take, b);
      start = kid->parent_text_offset;
      selection.gap = 1;
    }
    gather(b, child);
    selection.gap |= breaks;
  }
  layout_text_runs(b, index, start, n->text_length, take, b);
}

void ui_selection_begin(Bundle *b) {
  if (!selection.name || b != selection.bundle) {
    return;
  }
  selection.root = ui_capture_find(b, selection.name);
  if (selection.root < 0 || !ui_selectable(b, selection.root)) {
    ui_selection_close();
    return;
  }
  selection.end = selection.root + 1;
  while (selection.end < b->nnode &&
         ui_node_contains(b, selection.root, selection.end)) {
    selection.end++;
  }
  selection.nodes = b->nnode;
  selection.span_count = selection.piece_count = selection.length = 0;
  selection.gap = 0;
  append("", 0);
  gather(b, selection.root);
  TextInput *text = &selection.text;
  if (text->value) {
    /* Text can come after what is selected, but not change before its end. */
    size_t kept = text->cursor > text->anchor ? text->cursor : text->anchor;
    if (strncmp(text->value, selection.gathered, kept)) {
      ui_selection_close();
      return;
    }
  }
  text_input_sync(text, selection.gathered);
  if (selection.all) {
    text->anchor = 0;
    text->cursor = selection.length;
    selection.all = 0;
  }
}

int ui_selection_touches(const Bundle *b, int index) {
  return selection.name && b == selection.bundle && index < selection.end &&
         (index >= selection.root || ui_node_contains(b, index, selection.root));
}

static void bounds(size_t *low, size_t *high) {
  const TextInput *text = &selection.text;
  *low = text->cursor < text->anchor ? text->cursor : text->anchor;
  *high = text->cursor < text->anchor ? text->anchor : text->cursor;
}

/* That of the text around, when it has its own. */
static unsigned long selection_color(const Bundle *b, int index) {
  for (; index >= 0; index = b->node[index].parent) {
    if (b->node[index].selection_style & 4) {
      return b->node[index].selection_bg;
    }
  }
  return SELECTION_COLOR;
}

void ui_selection_piece(Bundle *b, int owner, size_t part, TextLayout *layout,
                        const TextPiece *piece, size_t lead, int x, int y, int height,
                        int top) {
  const size_t from = piece->start, length = piece->end - piece->start;
  if (!selection.name || b != selection.bundle || !length) {
    return;
  }
  if (owner >= selection.nodes) {
    /* The direct text of a flex box beside elements is laid out as an own item. */
    part = b->node[owner].parent_text_offset;
    owner = b->node[owner].parent;
  }
  if (owner < selection.root || owner >= selection.end) {
    return;
  }
  const Span *span = selection.spans;
  const Span *end = span + selection.span_count;
  while (span < end && !(span->owner == owner && span->part == part &&
                         from >= span->from && from + length <= span->to)) {
    span++;
  }
  if (span == end) {
    return;
  }
  size_t at = span->at + from - span->from, low, high;
  bounds(&low, &high);
  low = low > at ? low - at : 0;
  high = high > at ? high - at : 0;
  high = high < length ? high : length;
  if (low < high) {
    int width;
    const int left = text_layout_span(layout, piece, from + low, from + high, &width);
    layout_add_rect(b, x + left - piece->x, y, width, height, selection_color(b, owner),
                    0, 0, 0);
  }
  selection.pieces = grown(selection.pieces, selection.piece_count,
                           &selection.piece_room, sizeof *selection.pieces);
  selection.pieces[selection.piece_count++] =
      (Piece){owner, b->scene.ntext, top, height, piece->rtl, at, length, lead};
}

static size_t after(const char *s, size_t at) {
  do {
    at++;
  } while (((unsigned char)s[at] & 0xc0) == 0x80 || (s[at] && text_joins(s, at)));
  return at;
}

static int line_width(const AppText *line) {
  return text_font_width((TextFont){line->font, line->size, line->weight, line->italic,
                                    line->letter_spacing},
                         line->text);
}

/* Where the byte AT of a piece begins when WIDTH is that of all it draws. */
static int place_x(const AppText *line, const Piece *piece, size_t at, int width) {
  const TextFont font = {line->font, line->size, line->weight, line->italic,
                         line->letter_spacing};
  const int before =
      at == piece->length ? width : text_part_width(font, line->text, piece->lead + at);
  return line->x + (piece->rtl ? width - before : before);
}

/* The place between two characters nearest to X and Y, on a line at that height if
 * there is one. INSIDE receives the start of the character that the point is on. */
static size_t nearest(const Bundle *b, int x, int y, size_t *inside) {
  long best = LONG_MAX;
  const Piece *found = NULL;
  int found_x = 0;
  for (size_t i = 0; i < selection.piece_count; i++) {
    const Piece *piece = &selection.pieces[i];
    if (piece->line >= b->scene.ntext) {
      continue;
    }
    const AppText *line = &b->scene.text[piece->line];
    int lx, ly;
    if (!ui_node_local_point(b, piece->owner, x, y, &lx, &ly)) {
      continue;
    }
    int top = line->y - piece->inset, bottom = top + piece->height;
    int right = line->x + line_width(line);
    long down = ly < top ? top - ly : ly >= bottom ? ly - bottom + 1 : 0;
    long aside = lx < line->x ? line->x - lx : lx > right ? lx - right : 0;
    long far = down * 100000 + aside;
    if (far < best) {
      best = far;
      found = piece;
      found_x = lx;
    }
  }
  if (!found) {
    *inside = 0;
    return 0;
  }
  const AppText *line = &b->scene.text[found->line];
  const int whole = line_width(line), rtl = found->rtl;
  const char *text = line->text + found->lead;
  size_t at = 0;
  int from = place_x(line, found, 0, whole);
  *inside = found->at;
  while (at < found->length) {
    size_t next = after(text, at);
    next = next < found->length ? next : found->length;
    const int to = place_x(line, found, next, whole), middle = from + (to - from) / 2;
    *inside = found->at + at;
    if (rtl ? found_x > middle : found_x < middle) {
      break;
    }
    at = next;
    if (rtl ? found_x > to : found_x < to) {
      break;
    }
    from = to;
  }
  return found->at + at;
}

/* What user-select: all marks is selected as a whole. */
static void widen(void) {
  TextInput *text = &selection.text;
  size_t low, high;
  bounds(&low, &high);
  int backwards = text->cursor < text->anchor;
  for (size_t i = 0; i < selection.span_count;) {
    int whole = selection.spans[i].whole;
    size_t from = selection.spans[i].at, to = from;
    for (; i < selection.span_count && selection.spans[i].whole == whole; i++) {
      to = selection.spans[i].at + selection.spans[i].to - selection.spans[i].from;
    }
    int touched = low == high ? low >= from && low <= to : low < to && high > from;
    if (whole >= 0 && touched) {
      low = low < from ? low : from;
      high = high > to ? high : to;
      text->anchor = backwards ? high : low;
      text->cursor = backwards ? low : high;
    }
  }
}

void ui_selection_point(const Bundle *b, int x, int y, int extend, int unit) {
  if (!selection.name || !selection.text.value) {
    return;
  }
  size_t inside, at = nearest(b, x, y, &inside);
  text_input_point(&selection.text, unit == TEXT_INPUT_CHARACTER ? at : inside, extend,
                   unit);
  widen();
}

int ui_selection_drag(const Bundle *b, int x, int y) {
  if (!selection.name || !selection.text.value) {
    return 0;
  }
  size_t cursor = selection.text.cursor, anchor = selection.text.anchor;
  size_t inside, at = nearest(b, x, y, &inside);
  text_input_drag(&selection.text, selection.text.drag_unit ? inside : at);
  widen();
  return cursor != selection.text.cursor || anchor != selection.text.anchor;
}

int ui_selection_word(const Bundle *b, int x, int y) {
  if (!selection.name || !selection.text.value) {
    return 0;
  }
  TextInput *text = &selection.text;
  size_t inside, start, end;
  nearest(b, x, y, &inside);
  text_input_unit(text, inside, TEXT_INPUT_WORD, &start, &end);
  if (text_input_blank(text, start, end) && start) {
    /* A press between two words means the one before. */
    inside = start - 1;
    text_input_unit(text, inside, TEXT_INPUT_WORD, &start, &end);
  }
  if (text_input_blank(text, start, end)) {
    return 0;
  }
  text_input_point(text, inside, 0, TEXT_INPUT_WORD);
  widen();
  return 1;
}

/* Finds where the character before (LAST) or after byte AT is shown. */
static const Piece *piece_at(const Bundle *b, size_t at, int last) {
  for (size_t i = 0; i < selection.piece_count; i++) {
    const Piece *piece = &selection.pieces[i];
    if (piece->line < b->scene.ntext &&
        (last ? piece->at < at && at <= piece->at + piece->length
              : piece->at <= at && at < piece->at + piece->length)) {
      return piece;
    }
  }
  return NULL;
}

static int piece_x(const Bundle *b, const Piece *piece, size_t at) {
  const AppText *line = &b->scene.text[piece->line];
  return place_x(line, piece, at - piece->at, line_width(line));
}

int ui_selection_ends(const Bundle *b, SelectionEnd ends[2]) {
  if (!selection.name || b != selection.bundle || !selection.text.value) {
    return 0;
  }
  size_t place[2];
  bounds(&place[0], &place[1]);
  if (place[0] == place[1]) {
    return 0;
  }
  for (int i = 0; i < 2; i++) {
    const Piece *piece = piece_at(b, place[i], i);
    ends[i] = (SelectionEnd){0};
    if (!piece) {
      continue; /* Its line is not shown. */
    }
    const Node *n = &b->node[piece->owner];
    float x = piece_x(b, piece, place[i]);
    float top = b->scene.text[piece->line].y - piece->inset;
    float bottom = top + piece->height, matrix[6];
    ends[i].shown = !n->clipped                                                 ? 1
                    : bottom <= n->clip.y || x < n->clip.x                      ? 0
                    : top >= n->clip.y + n->clip.h || x > n->clip.x + n->clip.w ? 2
                                                                                : 1;
    float x_top = x, x_bottom = x;
    if (ui_node_window_transform(b, piece->owner, matrix)) {
      x_top = matrix[0] * x + matrix[2] * top + matrix[4];
      x_bottom = matrix[0] * x + matrix[2] * bottom + matrix[4];
      float down = matrix[1] * x + matrix[3] * bottom + matrix[5];
      top = matrix[1] * x + matrix[3] * top + matrix[5];
      bottom = down;
    }
    ends[i].x = (int)lroundf((x_top + x_bottom) / 2);
    ends[i].top = (int)lroundf(top);
    ends[i].bottom = (int)lroundf(bottom);
  }
  return 1;
}

int ui_selection_grip(const Bundle *b, int last, int x, int y, int taken) {
  /* How far the finger is from the end that jumped to the border of a word. */
  static int ahead, within;
  if (!selection.name || !selection.text.value) {
    return 0;
  }
  if (taken) {
    ahead = within = 0;
  }
  TextInput *text = &selection.text;
  size_t place[2], inside, start, end;
  bounds(&place[0], &place[1]);
  size_t before = place[last], at = nearest(b, x, y, &inside);
  int outwards = last ? at > before : at < before;
  if (outwards && !within) {
    text_input_unit(text, last && at ? at - 1 : at, TEXT_INPUT_WORD, &start, &end);
    if (text_input_blank(text, start, end)) {
      /* Between two words the end stays at the nearer one. */
      end = start = last ? start : end;
      if (last ? start <= before : start >= before) {
        return 0;
      }
    }
    size_t half = start + (end - start) / 2, border = last ? end : start;
    if (last ? at < half : at > half) {
      return 0;
    }
    at = border;
    const Piece *piece = piece_at(b, at, last);
    ahead = piece ? piece_x(b, piece, at) - x : 0;
  } else if (!outwards) {
    /* The finger pulls the end along from where it took it. */
    at = nearest(b, x + ahead, y, &inside);
    if (last ? at >= before : at <= before) {
      return 0;
    }
    text_input_unit(text, at, TEXT_INPUT_WORD, &start, &end);
    within = at != start;
  } else {
    text_input_unit(text, at, TEXT_INPUT_WORD, &start, &end);
    within = at != start && text->value[at];
  }
  size_t other = place[!last];
  if (last ? at <= other : at >= other) {
    at = other;
    if (last) {
      at = after(text->value, at);
    } else {
      size_t next = 0;
      for (size_t i = 0; i < other; i = after(text->value, i)) {
        next = i;
      }
      at = next;
    }
  }
  if (at == before) {
    return 0;
  }
  text_input_place(text, last ? at : place[1], last ? place[0] : at);
  text->drag_unit = 0;
  widen();
  return 1;
}

void ui_selection_all(void) {
  selection.all = 1;
}

char *ui_selection_text(void) {
  if (!selection.name || !selection.text.value ||
      selection.text.cursor == selection.text.anchor) {
    return NULL;
  }
  return text_input_selected(&selection.text);
}
