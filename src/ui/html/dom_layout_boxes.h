/* Flex containers, grids and tables. */

/* Lays out a box again at its old place in the list; it has the same boxes inside. */
static void lay_out_again(ZxRuntime *r, size_t slot, double x, double y,
                          double available, double height, int shrinks,
                          unsigned depth) {
  size_t count = page.box_count;
  Node *node = page.boxes[slot].node;
  page.box_count = slot;
  lay_out(r, node, x, y, available, height, shrinks, depth);
  page.box_count = count;
}

/* Gives a box the height of what is around it. */
static void stretch_box(ZxRuntime *r, size_t slot, double width, double height,
                        double around, unsigned depth) {
  LayoutBox *box = &page.boxes[slot];
  char display[CSS_VALUE];
  height = limit_size(r, box->node, box, 0, around, height);
  if (height == box->height) {
    return;
  }
  display_of(r, box->node, display);
  if (token_in("flex inline-flex grid inline-grid", display)) {
    page.forced[0] = box->width;
    page.forced[1] = height;
    lay_out_again(r, slot, box->x - box->margin[LEFT], box->y, width, height, 1, depth);
  } else {
    box->height = height;
  }
}

typedef struct {
  Node *node;
  size_t slot;
  double basis, size, least, most, grow, shrink;
  double before, after, across; /* margins along the line, and how high it is */
  int order, fixed, free_before, free_after;
} FlexItem;

/* Shares ROOM among the items of a line. */
static void flex_sizes(FlexItem *items, size_t count, double room) {
  double used = 0;
  for (size_t i = 0; i < count; i++) {
    items[i].size = fmax(items[i].least, fmin(items[i].most, items[i].basis));
    used += items[i].size + items[i].before + items[i].after;
  }
  int grows = used < room;
  for (size_t i = 0; i < count; i++) {
    items[i].fixed = !isfinite(room) || (grows ? items[i].grow : items[i].shrink) <= 0;
  }
  for (;;) {
    double rest = room, whole = 0, factors = 0, wrong = 0;
    for (size_t i = 0; i < count; i++) {
      const FlexItem *item = &items[i];
      rest -= item->before + item->after + (item->fixed ? item->size : item->basis);
      if (!item->fixed) {
        factors += grows ? item->grow : item->shrink;
        whole += grows ? item->grow : item->shrink * item->basis;
      }
    }
    if (factors <= 0) {
      return;
    }
    rest *= fmin(1, factors);
    for (size_t i = 0; i < count; i++) {
      FlexItem *item = &items[i];
      if (!item->fixed) {
        double part = grows ? item->grow : item->shrink * item->basis;
        item->size =
            item->basis + (whole > 0 ? round(rest * part / whole * 64) / 64 : 0);
        wrong += fmax(item->least, fmin(item->most, item->size)) - item->size;
      }
    }
    for (size_t i = 0; i < count; i++) {
      FlexItem *item = &items[i];
      double size = fmax(item->least, fmin(item->most, item->size));
      if (!item->fixed && (wrong == 0 || (size - item->size) * wrong > 0)) {
        item->size = size;
        item->fixed = 1;
      }
    }
  }
}

static double style_number(ZxRuntime *r, Node *node, const char *key) {
  char value[CSS_VALUE];
  style_value(r, node, key, value);
  return ascii_strtod(value, NULL);
}

/* How an item lies across its container: the word of its own, or of the container. */
static void own_align(ZxRuntime *r, Node *node, const char *key, const char *all,
                      char word[CSS_VALUE]) {
  style_value(r, node, key, word);
  if (!strcmp(word, "auto")) {
    snprintf(word, CSS_VALUE, "%s", all);
  }
}

/* The space before the first of COUNT things with REST left over; BETWEEN gets that
 * between two of them. */
static double share_space(const char *word, double rest, size_t count,
                          double *between) {
  *between = 0;
  if (token_in("center", word)) {
    return rest / 2;
  }
  if (token_in("flex-end end right", word)) {
    return rest;
  }
  if (rest <= 0 || !count) {
    return 0;
  }
  if (!strcmp(word, "space-between")) {
    *between = count > 1 ? rest / (double)(count - 1) : 0;
    return 0;
  }
  if (!strcmp(word, "space-around")) {
    *between = rest / (double)count;
    return *between / 2;
  }
  if (!strcmp(word, "space-evenly")) {
    *between = rest / (double)(count + 1);
    return *between;
  }
  return 0;
}

static FlexItem flex_item(ZxRuntime *r, Node *node, int column, int turned,
                          double width, double height, unsigned depth) {
  int before = column ? TOP : LEFT, after = column ? BOTTOM : RIGHT;
  double room = column ? height : width;
  LayoutBox box;
  FlexItem item = {.node = node,
                   .order = (int)style_number(r, node, "order"),
                   .grow = style_number(r, node, "flex-grow"),
                   .shrink = style_number(r, node, "flex-shrink"),
                   .most = INFINITY};
  read_edges(r, node, &box, width);
  if (turned) {
    int other = before;
    before = after;
    after = other;
  }
  item.free_before = !isfinite(box.margin[before]);
  item.free_after = !isfinite(box.margin[after]);
  item.before = or_zero(box.margin[before]);
  item.after = or_zero(box.margin[after]);
  int whole = style_is(r, node, "box-sizing", "border-box");
  double around = whole ? 0 : edges(&box, !column),
         basis = style_length(r, node, "flex-basis", room),
         given = given_size(r, node, &box, !column, room),
         least = style_length(r, node, column ? "min-height" : "min-width", room),
         most = style_length(r, node, column ? "max-height" : "max-width", room);
  basis = isfinite(basis) ? fmax(basis + around, edges(&box, !column)) : given;
  if (!isfinite(basis) && column) {
    size_t slot = page.box_count, later = page.later_count;
    lay_out(r, node, 0, 0, width, height, !style_is(r, node, "width", "auto"), depth);
    basis = page.boxes[slot].height;
    page.box_count = slot;
    page.later_count = later;
  } else if (!isfinite(basis)) {
    basis = natural_width(r, node, width, 0, 0);
  }
  if (isfinite(least)) {
    least += around;
  } else if (style_is(r, node, column ? "overflow-y" : "overflow-x", "visible")) {
    least = column ? fmin(basis, isfinite(given) ? given : basis)
                   : natural_width(r, node, width, 2, 0);
    least = isfinite(given) && !column ? fmin(least, given) : least;
  }
  item.basis = basis;
  item.most = isfinite(most) ? most + around : INFINITY;
  item.least = fmax(edges(&box, !column), or_zero(least));
  return item;
}

/* Lays out the items of a flex container. Returns the height that they take. */
static double flex_children(ZxRuntime *r, Node *node, double x, double y, double width,
                            double height, unsigned depth) {
  int column = style_is(r, node, "flex-direction", "column column-reverse");
  int turned = style_is(r, node, "flex-direction", "row-reverse column-reverse");
  int wraps = !style_is(r, node, "flex-wrap", "nowrap");
  double room = column ? height : width,
         gap = above_zero(
             style_length(r, node, column ? "row-gap" : "column-gap", room), 0),
         between_lines =
             above_zero(style_length(r, node, column ? "column-gap" : "row-gap",
                                     column ? width : height),
                        0);
  char display[CSS_VALUE], align[CSS_VALUE], justify[CSS_VALUE], word[CSS_VALUE];
  size_t count = 0, size = 0;
  for (Node *child = shown_first(node); child; child = shown_next(child)) {
    size++;
  }
  FlexItem *items = calloc(size + 1, sizeof *items);
  if (!items) {
    page_error("out of memory");
  }
  for (Node *child = shown_first(node); child; child = shown_next(child)) {
    if (child->html.type == HTML_TEXT && collapsed_text(r, child).heap->length > 1) {
      double up, down, length = text_width(r, child, node, 0);
      text_reach(r, node, &up, &down);
      items[count++] = (FlexItem){.basis = column ? up + down : length,
                                  .most = INFINITY,
                                  .shrink = 1,
                                  .across = column ? length : up + down};
      continue;
    }
    if (child->html.type != HTML_ELEMENT) {
      continue;
    }
    display_of(r, child, display);
    if (!strcmp(display, "none")) {
      continue;
    }
    if (style_is(r, child, "position", "absolute fixed")) {
      place_later(child, x, y);
      continue;
    }
    FlexItem item = flex_item(r, child, column, turned, width, height, depth + 1);
    size_t at = count++;
    for (; at && items[at - 1].order > item.order; at--) {
      items[at] = items[at - 1];
    }
    items[at] = item;
  }
  style_value(r, node, "justify-content", justify);
  style_value(r, node, "align-items", align);
  double line_at = 0, longest = 0;
  size_t lines = 0, starts[64];
  double high[64];
  for (size_t from = 0; from < count && lines < 64;) {
    double used = 0;
    size_t to = from;
    for (; to < count; to++) {
      const FlexItem *item = &items[to];
      double next = fmax(item->least, fmin(item->most, item->basis)) + item->before +
                    item->after + (to > from ? gap : 0);
      if (wraps && lines < 63 && to > from && used + next > room + 0.01) {
        break;
      }
      used += next;
    }
    size_t in = to - from, free_margins = 0;
    double inner = room - gap * (double)(in - 1), rest = inner, across = 0;
    flex_sizes(items + from, in, inner);
    for (size_t i = from; i < to; i++) {
      rest -= items[i].size + items[i].before + items[i].after;
      free_margins += (size_t)(items[i].free_before + items[i].free_after);
    }
    longest = fmax(longest, isfinite(room) ? room : inner - rest);
    rest = isfinite(room) ? rest : 0;
    double between,
        at = share_space(free_margins && rest > 0 ? "" : justify, rest, in, &between);
    if (!isfinite(room)) { /* As long as its contents. */
      rest = 0;
      longest = 0;
      for (size_t i = from; i < to; i++) {
        longest += items[i].size + items[i].before + items[i].after;
      }
      longest += gap * (double)(in - 1);
    }
    for (size_t i = from; i < to; i++) {
      FlexItem *item = &items[i];
      double share = free_margins && rest > 0 ? rest / (double)free_margins : 0;
      at += item->before + (item->free_before ? share : 0);
      double place = turned ? (isfinite(room) ? room : longest) - at - item->size : at;
      item->slot = SIZE_MAX;
      if (item->node) {
        own_align(r, item->node, "align-self", align, word);
        LayoutBox box;
        read_edges(r, item->node, &box, width);
        int stretches = token_in("normal stretch", word) &&
                        isfinite(box.margin[LEFT]) && isfinite(box.margin[RIGHT]);
        page.forced[0] = column ? NAN : item->size;
        page.forced[1] = column ? item->size : NAN;
        item->slot = lay_out(
            r, item->node, column ? x : x + place - or_zero(box.margin[LEFT]),
            column ? y + place : y, width, height, !column || !stretches, depth + 1);
        const LayoutBox *made = &page.boxes[item->slot];
        for (int k = 0; k < 4 && share > 0; k++) {
          int along = column ? k == TOP || k == BOTTOM : k == LEFT || k == RIGHT;
          if (along && !isfinite(box.margin[k])) {
            page.boxes[item->slot].margin[k] = share;
          }
        }
        item->across =
            column ? made->width + margins(made, 1) : made->height + margins(made, 0);
      }
      across = fmax(across, item->across);
      at += item->size + item->after + (item->free_after ? share : 0) + gap + between;
    }
    starts[lines] = from;
    high[lines++] = across;
    from = to;
  }
  /* Where the lines are, and the items in them. */
  double whole = column ? width : height, total = between_lines * (double)(lines - 1),
         spread = 0;
  for (size_t i = 0; i < lines; i++) {
    total += high[i];
  }
  if (lines && isfinite(whole)) {
    style_value(r, node, "align-content", word);
    if (!wraps || lines == 1) {
      high[0] = wraps ? fmax(high[0], whole) : whole;
    } else if (token_in("normal stretch", word) && whole > total) {
      for (size_t i = 0; i < lines; i++) {
        high[i] += (whole - total) / (double)lines;
      }
    } else {
      line_at = share_space(word, whole - total, lines, &spread);
    }
  }
  for (size_t line = 0; line < lines; line++) {
    size_t to = line + 1 < lines ? starts[line + 1] : count;
    for (size_t i = starts[line]; i < to; i++) {
      const FlexItem *item = &items[i];
      if (item->slot == SIZE_MAX) {
        continue;
      }
      LayoutBox *box = &page.boxes[item->slot], own;
      read_edges(r, box->node, &own, width);
      own_align(r, box->node, "align-self", align, word);
      int a = column ? LEFT : TOP, b = column ? RIGHT : BOTTOM;
      int free_a = !isfinite(own.margin[a]), free_b = !isfinite(own.margin[b]);
      if (!column && token_in("normal stretch", word) && !free_a && !free_b &&
          !isfinite(given_size(r, box->node, box, 0, height))) {
        stretch_box(r, item->slot, width, high[line] - margins(box, 0), height,
                    depth + 1);
        box = &page.boxes[item->slot];
      }
      double rest = high[line] - margins(box, column) -
                    (column ? box->width : box->height),
             by = 0;
      if (free_a || free_b) {
        by = free_a ? fmax(0, rest) / (free_b ? 2 : 1) : 0;
      } else if (!strcmp(word, "center")) {
        by = rest / 2;
      } else if (token_in("flex-end end self-end", word)) {
        by = rest;
      }
      by += line_at + (column ? 0 : box->margin[TOP]);
      shift_boxes(item->slot, box->last, column ? by : 0, column ? 0 : by);
    }
    line_at += high[line] + between_lines + spread;
  }
  free(items);
  return column ? longest : lines ? line_at - between_lines - spread : 0;
}

/* A column or row of a grid: at least BASE, GROW shares of what is left, or as large as
 * its contents. */
typedef struct {
  double size, grow, at;
  int content;
} Track;

enum { TRACKS = 64 };

typedef struct {
  Node *node;
  size_t slot;
  int start[2], span[2]; /* of columns and rows; a start of -1 is automatic */
} GridItem;

static Track track_of(ZxRuntime *r, Node *node, const char *text, double room) {
  char *end;
  double number = ascii_strtod(text, &end);
  if (end != text && !strcmp(end, "fr")) {
    return (Track){.grow = number};
  }
  double size = unit(used_length(r, node, text, room));
  return isfinite(size) ? (Track){.size = size} : (Track){.content = 1};
}

static size_t read_tracks(ZxRuntime *r, Node *node, const char *text, double room,
                          double gap, Track *tracks, size_t count) {
  Piece pieces[TRACKS];
  size_t many = css_pieces(text, pieces, TRACKS);
  int named = 0;
  for (size_t i = 0; i < many && count < TRACKS; i++) {
    char piece[CSS_VALUE], *comma;
    snprintf(piece, sizeof piece, "%.*s", (int)pieces[i].length, pieces[i].at);
    size_t length = strlen(piece);
    if (*piece == '[' || named) { /* the name of a line */
      named = piece[length - 1] != ']';
      continue;
    }
    if (token_in("none subgrid masonry", piece)) {
      return count;
    }
    if ((!strncmp(piece, "repeat(", 7) || !strncmp(piece, "minmax(", 7)) &&
        (comma = strchr(piece, ','))) {
      piece[length - 1] = *comma = 0;
      comma += 1 + strspn(comma + 1, " ");
      if (*piece == 'm') {
        Track least = track_of(r, node, trim(piece + 7), room),
              most = track_of(r, node, trim(comma), room);
        most.size =
            most.grow || most.content ? least.size : fmax(least.size, most.size);
        tracks[count++] = most;
        continue;
      }
      double times = ascii_strtod(piece + 7, NULL);
      if (!strncmp(piece + 7, "auto-f", 6)) {
        Track some[TRACKS];
        size_t in = read_tracks(r, node, comma, room, gap, some, 0);
        double size = 0;
        for (size_t k = 0; k < in; k++) {
          size += some[k].size + gap;
        }
        times = isfinite(room) && size > 0 ? fmax(1, floor((room + gap) / size)) : 1;
      }
      for (int k = 0; k < (int)times; k++) {
        count = read_tracks(r, node, comma, room, gap, tracks, count);
      }
    } else {
      tracks[count++] = track_of(r, node, piece, room);
    }
  }
  return count;
}

/* The place of the area NAME in the strings of grid-template-areas. */
static int grid_area(const char *areas, const char *name, GridItem *item) {
  int row = -1, found = 0, last[2] = {0, 0};
  for (const char *at = strchr(areas, '"'); at; at = strchr(at + 1, '"')) {
    int column = 0;
    row++;
    for (at++; *at && *at != '"';) {
      size_t space = strspn(at, " "), length = strcspn(at + space, " \"");
      at += space;
      if (length == strlen(name) && !strncmp(at, name, length)) {
        if (!found++) {
          item->start[0] = column;
          item->start[1] = row;
        }
        last[0] = column;
        last[1] = row;
      }
      column += length != 0;
      at += length;
    }
    if (!*at) {
      break;
    }
  }
  for (int k = 0; k < 2 && found; k++) {
    item->span[k] = last[k] - item->start[k] + 1;
  }
  return found != 0;
}

static GridItem grid_item(ZxRuntime *r, Node *node, const char *areas,
                          const size_t given[2]) {
  static const char *const keys[2][2] = {{"grid-column-start", "grid-column-end"},
                                         {"grid-row-start", "grid-row-end"}};
  GridItem item = {.node = node, .start = {-1, -1}, .span = {1, 1}};
  char value[CSS_VALUE];
  style_value(r, node, "grid-row-start", value);
  if (isalpha((unsigned char)*value) && !token_in("auto span", value) &&
      strncmp(value, "span ", 5) && grid_area(areas, value, &item)) {
    return item;
  }
  for (int k = 0; k < 2; k++) {
    int line[2] = {0, 0}, span = 0;
    for (int end = 0; end < 2; end++) {
      style_value(r, node, keys[k][end], value);
      if (!strncmp(value, "span ", 5)) {
        span = atoi(value + 5);
      } else {
        line[end] = atoi(value);
        line[end] += line[end] < 0 ? (int)given[k] + 2 : 0;
      }
    }
    if (line[0] > 0 && line[1] > 0) {
      item.start[k] = (line[0] < line[1] ? line[0] : line[1]) - 1;
      span = abs(line[1] - line[0]);
    } else if (line[0] > 0) {
      item.start[k] = line[0] - 1;
    } else if (line[1] > 0) {
      item.start[k] = line[1] - 1 - (span > 0 ? span : 1);
    }
    item.span[k] = span > 0 ? span : 1;
    item.span[k] = item.span[k] > TRACKS ? TRACKS : item.span[k];
    item.start[k] = item.start[k] >= TRACKS ? TRACKS - 1 : item.start[k];
  }
  return item;
}

static int grid_free(const uint64_t *used, int major, int minor, int majors,
                     int minors) {
  if (minor + minors > TRACKS || major + majors > TRACKS) {
    return 0;
  }
  uint64_t mask = (minors >= 64 ? ~0ull : (1ull << minors) - 1) << minor;
  for (int i = 0; i < majors; i++) {
    if (used[major + i] & mask) {
      return 0;
    }
  }
  return 1;
}

/* Finds a place for the items that have none, row by row or column by column. */
static void place_items(GridItem *items, size_t count, size_t tracks, int columns,
                        int dense) {
  uint64_t used[TRACKS * 2] = {0};
  int n = columns, m = !columns, major = 0, minor = 0, limit = tracks ? (int)tracks : 1;
  /* N is the direction in which the items follow each other. */
  for (int pass = 0; pass < 2; pass++) {
    for (size_t i = 0; i < count; i++) {
      GridItem *item = &items[i];
      if ((item->start[0] >= 0 && item->start[1] >= 0) != !pass) {
        continue;
      }
      int span = item->span[n] > limit ? limit : item->span[n];
      if (pass) {
        int a = dense || item->start[m] >= 0 ? 0 : major, b = dense ? 0 : minor;
        a = item->start[m] >= 0 ? item->start[m] : a;
        b = item->start[m] >= 0 ? 0 : b;
        if (item->start[n] >= 0) {
          a += item->start[m] < 0 && item->start[n] < b;
          b = item->start[n];
        }
        while (!grid_free(used, a, b, item->span[m], span) ||
               (item->start[n] < 0 && b + span > limit && b > 0)) {
          if (item->start[n] >= 0 || ++b + span > limit) {
            b = item->start[n] >= 0 ? b : 0;
            if (item->start[m] >= 0) {
              b = limit++;
            } else if (++a >= TRACKS) {
              a = TRACKS - 1;
              break;
            }
          }
          if (b >= TRACKS) {
            b = TRACKS - 1;
            break;
          }
        }
        item->start[m] = a;
        item->start[n] = b;
        major = a;
        minor = b;
      }
      for (int k = 0; k < item->span[m] && item->start[m] + k < TRACKS; k++) {
        used[item->start[m] + k] |= (span >= 64 ? ~0ull : (1ull << span) - 1)
                                    << item->start[n];
      }
    }
  }
}

/* Gives the tracks their sizes and places in ROOM. */
static double size_tracks(Track *tracks, size_t count, double room, double gap,
                          const char *justify) {
  double used = gap * (double)(count ? count - 1 : 0), shares = 0, between = 0;
  size_t contents = 0;
  for (size_t i = 0; i < count; i++) {
    used += tracks[i].grow && isfinite(room) ? 0 : tracks[i].size;
    shares += tracks[i].grow;
    contents += (size_t)tracks[i].content;
  }
  double rest = isfinite(room) ? room - used : 0, at = 0;
  if (rest > 0 && shares > 0) {
    int settled = 0;
    while (!settled) { /* A track that needs more than its share gets that. */
      settled = 1;
      for (size_t i = 0; i < count; i++) {
        double share = rest * tracks[i].grow / fmax(1, shares);
        if (tracks[i].grow && tracks[i].size > share) {
          rest -= tracks[i].size;
          shares -= tracks[i].grow;
          tracks[i].grow = 0;
          settled = 0;
        }
      }
    }
    for (size_t i = 0; i < count; i++) {
      tracks[i].size = tracks[i].grow ? unit(rest * tracks[i].grow / fmax(1, shares))
                                      : tracks[i].size;
    }
  } else if (rest > 0 && contents && token_in("normal stretch", justify)) {
    for (size_t i = 0; i < count; i++) {
      tracks[i].size += tracks[i].content ? rest / (double)contents : 0;
    }
  } else {
    at = share_space(justify, rest, count, &between);
  }
  for (size_t i = 0; i < count; i++) {
    tracks[i].at = at;
    at += tracks[i].size + gap + between;
  }
  return count ? at - gap - between : 0;
}

static double spanned(const Track *tracks, int start, int span) {
  const Track *last = &tracks[start + span - 1];
  return last->at + last->size - tracks[start].at;
}

/* Lays out the items of a grid. Returns the height of its rows. */
static double grid_children(ZxRuntime *r, Node *node, double x, double y, double width,
                            double height, unsigned depth) {
  Track tracks[2][TRACKS * 2] = {{{0}}};
  char value[CSS_VALUE], areas[CSS_VALUE], word[CSS_VALUE];
  double gaps[] = {above_zero(style_length(r, node, "column-gap", width), 0),
                   above_zero(style_length(r, node, "row-gap", height), 0)};
  size_t given[2], many[2], count = 0, size = 0;
  style_value(r, node, "grid-template-columns", value);
  given[0] = read_tracks(r, node, value, width, gaps[0], tracks[0], 0);
  style_value(r, node, "grid-template-rows", value);
  given[1] = read_tracks(r, node, value, height, gaps[1], tracks[1], 0);
  style_value(r, node, "grid-template-areas", areas);
  if (*areas == '"') {
    GridItem all = {.span = {1, 1}};
    size_t rows = 0, columns = 0;
    for (const char *at = strchr(areas, '"'); at; at = strchr(at + 1, '"')) {
      size_t words = 0;
      for (at++; *at && *at != '"'; words++) {
        at += strspn(at, " ");
        at += strcspn(at, " \"");
      }
      columns = words > columns ? words : columns;
      rows++;
      if (!*at) {
        break;
      }
    }
    (void)all;
    size_t want[] = {columns, rows};
    for (int k = 0; k < 2; k++) {
      for (; given[k] < want[k] && given[k] < TRACKS; given[k]++) {
        tracks[k][given[k]].content = 1;
      }
    }
  }
  for (Node *child = shown_first(node); child; child = shown_next(child)) {
    size++;
  }
  GridItem *items = calloc(size + 1, sizeof *items);
  if (!items) {
    page_error("out of memory");
  }
  for (Node *child = shown_first(node); child; child = shown_next(child)) {
    if (child->html.type != HTML_ELEMENT) {
      continue;
    }
    display_of(r, child, value);
    if (style_is(r, child, "position", "absolute fixed") && strcmp(value, "none")) {
      place_later(child, x, y);
    } else if (strcmp(value, "none")) {
      items[count++] = grid_item(r, child, areas, given);
    }
  }
  style_value(r, node, "grid-auto-flow", value);
  int columns = !strncmp(value, "column", 6);
  place_items(items, count, given[columns], columns, strstr(value, "dense") != NULL);
  for (int k = 0; k < 2; k++) {
    style_value(r, node, k ? "grid-auto-rows" : "grid-auto-columns", value);
    many[k] = given[k];
    for (size_t i = 0; i < count; i++) {
      size_t end = (size_t)(items[i].start[k] + items[i].span[k]);
      for (; many[k] < end; many[k]++) {
        tracks[k][many[k]] = track_of(r, node, value, k ? height : width);
      }
    }
  }
  for (size_t i = 0; i < count; i++) {
    Track *track = &tracks[0][items[i].start[0]];
    if (items[i].span[0] == 1 && (track->content || track->grow)) {
      LayoutBox box;
      read_edges(r, items[i].node, &box, width);
      track->size =
          fmax(track->size, natural_width(r, items[i].node, width, track->grow > 0, 0) +
                                margins(&box, 1));
    }
  }
  style_value(r, node, "justify-content", value);
  size_tracks(tracks[0], many[0], width, gaps[0], value);
  char justify[CSS_VALUE], align[CSS_VALUE];
  style_value(r, node, "justify-items", justify);
  style_value(r, node, "align-items", align);
  if (token_in("legacy", justify)) {
    strcpy(justify, "normal");
  }
  for (size_t i = 0; i < count; i++) {
    GridItem *item = &items[i];
    double room = spanned(tracks[0], item->start[0], item->span[0]);
    LayoutBox box;
    read_edges(r, item->node, &box, room);
    own_align(r, item->node, "justify-self", justify, word);
    int stretches = token_in("normal stretch", word) && !replaced(item->node);
    item->slot = lay_out(r, item->node, x + tracks[0][item->start[0]].at, y, room, NAN,
                         !stretches, depth + 1);
    LayoutBox *made = &page.boxes[item->slot];
    double rest = room - made->width - margins(made, 1), by = 0, between;
    if (!stretches) {
      int a = !isfinite(box.margin[LEFT]), b = !isfinite(box.margin[RIGHT]);
      by = a || b ? (a ? rest / (b ? 2 : 1) : 0) : share_space(word, rest, 1, &between);
    }
    shift_boxes(item->slot, made->last, by, 0);
    Track *track = &tracks[1][item->start[1]];
    if (item->span[1] == 1 && (track->content || track->grow)) {
      track->size = fmax(track->size, made->height + margins(made, 0));
    }
  }
  style_value(r, node, "align-content", value);
  double whole = size_tracks(tracks[1], many[1], height, gaps[1], value);
  for (size_t i = 0; i < count; i++) {
    const GridItem *item = &items[i];
    double room = spanned(tracks[1], item->start[1], item->span[1]), between;
    LayoutBox *made = &page.boxes[item->slot], own;
    read_edges(r, item->node, &own, width);
    own_align(r, item->node, "align-self", align, word);
    int a = !isfinite(own.margin[TOP]), b = !isfinite(own.margin[BOTTOM]);
    if (token_in("normal stretch", word) && !a && !b && !replaced(item->node) &&
        !isfinite(given_size(r, item->node, made, 0, room))) {
      stretch_box(r, item->slot, spanned(tracks[0], item->start[0], item->span[0]),
                  room - margins(made, 0), room, depth + 1);
      made = &page.boxes[item->slot];
    }
    double rest = room - made->height - margins(made, 0),
           by = a || b ? (a ? rest / (b ? 2 : 1) : 0)
                       : share_space(word, rest, 1, &between);
    shift_boxes(item->slot, made->last, 0,
                tracks[1][item->start[1]].at + made->margin[TOP] + by);
  }
  free(items);
  return whole;
}

/* Tables: each column is as wide as its widest cell. */

static int is_row(ZxRuntime *r, Node *node) {
  char display[CSS_VALUE];
  if (node->html.type != HTML_ELEMENT) {
    return 0;
  }
  display_of(r, node, display);
  return !strcmp(display, "table-row") ? 1
         : token_in("table-row-group table-header-group table-footer-group", display)
             ? 2
             : 0;
}

static size_t cell_span(Node *cell) {
  double span = number_attr(cell, "colspan", 1);
  return span >= 1 && span < TRACKS ? (size_t)span : 1;
}

static size_t read_columns(ZxRuntime *r, Node *node, double room, double spacing,
                           Track *columns, size_t count, unsigned depth) {
  for (Node *row = shown_first(node); row; row = shown_next(row)) {
    int kind = is_row(r, row);
    if (kind == 2) {
      count = read_columns(r, row, room, spacing, columns, count, depth);
    }
    size_t at = 0;
    for (Node *cell = kind == 1 ? shown_first(row) : NULL; cell && at < TRACKS;
         cell = shown_next(cell)) {
      if (cell->html.type != HTML_ELEMENT || style_is(r, cell, "display", "none")) {
        continue;
      }
      LayoutBox box;
      read_edges(r, cell, &box, room);
      size_t span = cell_span(cell), end = at + span > TRACKS ? TRACKS : at + span;
      double given = given_size(r, cell, &box, 1, room),
             size = natural_width(r, cell, room, 0, depth + 1) -
                    spacing * (double)(end - at - 1),
             have = 0;
      for (size_t k = at; k < end; k++) {
        columns[k].content |= k >= count;
        have += columns[k].size;
      }
      for (size_t k = at; k < end && size > have; k++) {
        columns[k].size += (size - have) / (double)(end - at);
      }
      if (isfinite(given) && span == 1) {
        columns[at].content = 0;
      }
      at = end;
      count = at > count ? at : count;
    }
  }
  return count;
}

static void cell_spacing(ZxRuntime *r, Node *table, double spacing[2]) {
  int collapse = style_is(r, table, "border-collapse", "collapse");
  spacing[0] =
      collapse ? 0 : style_length(r, table, "-webkit-border-horizontal-spacing", 0);
  spacing[1] =
      collapse ? 0 : style_length(r, table, "-webkit-border-vertical-spacing", 0);
}

/* The width of the columns of a table with the space around them. */
static double table_width(ZxRuntime *r, Node *table, double room, unsigned depth) {
  Track columns[TRACKS] = {{0}};
  double spacing[2], width;
  cell_spacing(r, table, spacing);
  size_t count = read_columns(r, table, room, spacing[0], columns, 0, depth);
  width = count ? spacing[0] : 0;
  for (size_t i = 0; i < count; i++) {
    width += columns[i].size + spacing[0];
  }
  return width;
}

/* Lays out a row of a table at Y. Returns its height. */
static double table_row(ZxRuntime *r, Node *row, double x, double y, double width,
                        const Track *columns, size_t count, double spacing,
                        unsigned depth) {
  size_t slot = new_box(r, row), at = 0;
  LayoutBox box;
  read_edges(r, row, &box, width);
  double height = or_zero(given_size(r, row, &box, 0, NAN));
  for (Node *cell = shown_first(row); cell && at < count; cell = shown_next(cell)) {
    if (cell->html.type != HTML_ELEMENT || style_is(r, cell, "display", "none")) {
      continue;
    }
    size_t span = cell_span(cell);
    span = at + span > count ? count - at : span;
    page.forced[0] = spanned(columns, (int)at, (int)span);
    size_t made =
        lay_out(r, cell, x + columns[at].at, y, page.forced[0], NAN, 1, depth);
    page.boxes[made].x = x + columns[at].at;
    if (number_attr(cell, "rowspan", 1) <= 1) {
      height = fmax(height, page.boxes[made].height);
    }
    at += span;
  }
  for (size_t i = slot + 1; i < page.box_count; i = page.boxes[i].last) {
    LayoutBox *cell = &page.boxes[i];
    double rest = height - cell->height;
    char align[CSS_VALUE];
    computed_text(r, cell->node, NULL, "vertical-align", align);
    if (rest > 0) {
      shift_boxes(i + 1, cell->last, 0,
                  !strcmp(align, "middle")   ? rest / 2
                  : !strcmp(align, "bottom") ? rest
                                             : 0);
      cell->height = height;
    }
  }
  LayoutBox *made = &page.boxes[slot];
  made->x = x + spacing;
  made->y = y;
  made->width = width - 2 * spacing;
  made->height = height;
  made->last = page.box_count;
  return height;
}

static double table_rows(ZxRuntime *r, Node *node, double x, double y, double width,
                         const Track *columns, size_t count, const double spacing[2],
                         unsigned depth) {
  double top = y;
  for (Node *child = shown_first(node); child; child = shown_next(child)) {
    int kind = is_row(r, child);
    if (kind == 1) {
      y += table_row(r, child, x, y, width, columns, count, spacing[0], depth + 1) +
           spacing[1];
    } else if (kind == 2) {
      size_t slot = new_box(r, child);
      double height = table_rows(r, child, x, y, width, columns, count, spacing, depth);
      LayoutBox *made = &page.boxes[slot];
      made->x = x + spacing[0];
      made->y = y;
      made->width = width - 2 * spacing[0];
      made->height = fmax(0, height - spacing[1]);
      made->last = page.box_count;
      y += height;
    } else if (child->html.type == HTML_ELEMENT &&
               style_is(r, child, "display", "table-caption")) {
      size_t slot = lay_out(r, child, x, y, width, NAN, 0, depth + 1);
      y += page.boxes[slot].height;
    }
  }
  return y - top;
}

/* Lays out the rows of a table. Returns their height. */
static double table_children(ZxRuntime *r, Node *table, double x, double y,
                             double width, unsigned depth) {
  Track columns[TRACKS] = {{0}};
  double spacing[2], used, rest, auto_size = 0, all = 0;
  cell_spacing(r, table, spacing);
  size_t count = read_columns(r, table, width, spacing[0], columns, 0, depth);
  used = spacing[0];
  for (size_t i = 0; i < count; i++) {
    used += columns[i].size + spacing[0];
    all += columns[i].size;
    auto_size += columns[i].content ? columns[i].size : 0;
  }
  rest = width - used;
  double at = spacing[0];
  for (size_t i = 0; i < count; i++) {
    double share = auto_size > 0
                       ? (columns[i].content ? columns[i].size / auto_size : 0)
                   : all > 0 ? columns[i].size / all
                             : 1 / (double)count;
    columns[i].size = fmax(0, columns[i].size + rest * share);
    columns[i].at = at;
    at += columns[i].size + spacing[0];
  }
  double height =
      table_rows(r, table, x, y + spacing[1], width, columns, count, spacing, depth);
  return height ? height + spacing[1] : 0;
}
