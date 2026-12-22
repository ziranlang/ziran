#include "select.h"
#include "tree.h"
#include "layout/internal.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct {
  int *nodes;
  int count;
} Rows;

int select_tag(const Node *n, const char *name) {
  return ui_node_tag(n, name);
}

int select_flag(const Node *n, int key) {
  return ui_node_flag(n, key);
}

const char *select_string(const Node *n, int key) {
  const SemAttr *a = ui_node_attribute(n, key);
  return a && a->type == SEM_STRING ? a->str : "";
}

static char *copy(const char *s) {
  char *p = strdup(s);
  if (!p) {
    bundle_fatal("cannot allocate select value");
  }
  return p;
}

char *select_option_text(const char *text) {
  char *out = malloc(strlen(text) + 1);
  if (!out) {
    bundle_fatal("cannot allocate option label");
  }
  size_t used = 0;
  int space = 0;
  for (size_t i = 0; text[i]; i++) {
    char c = text[i];
    if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f') {
      if (used) {
        space = 1;
      }
      continue;
    }
    if (space) {
      out[used++] = ' ';
      space = 0;
    }
    out[used++] = c;
    if (c == '%' && text[i + 1] == '%') {
      i++;
    }
  }
  out[used] = 0;
  return out;
}

static void collect(Bundle *b, int index, int disabled, Rows *rows) {
  Node *n = &b->node[index];
  disabled |= select_flag(n, SEM_DISABLED);
  if (select_tag(n, "option") || select_tag(n, "optgroup")) {
    if (rows->count >= BUNDLE_MAX_NODE) {
      bundle_fatal("too many select options");
    }
    rows->nodes[rows->count++] = index;
    n->select_disabled = disabled;
  }
  if (select_tag(n, "optgroup") || select_tag(n, "select")) {
    for (int i = 0; i < n->nkids; i++) {
      collect(b, n->kids[i], disabled, rows);
    }
  }
}

static Rows options(Bundle *b, int index) {
  static int nodes[BUNDLE_MAX_NODE];
  Rows rows = {.nodes = nodes};
  collect(b, index, 0, &rows);
  return rows;
}

static int enabled(Bundle *b, int index) {
  return select_tag(&b->node[index], "option") && !b->node[index].select_disabled;
}

static int by_id(const Bundle *b, const char *id) {
  if (id) {
    for (int i = 0; i < b->nnode; i++) {
      if (select_tag(&b->node[i], "select") &&
          !strcmp(select_string(&b->node[i], SEM_ID), id)) {
        return i;
      }
    }
  }
  return -1;
}

int select_focused(const SelectMenu *menu, const Bundle *b) {
  return by_id(b, menu->id);
}

static SelectValue *stored(SelectMenu *menu, const char *id) {
  for (size_t i = 0; i < menu->count; i++) {
    if (!strcmp(menu->values[i].id, id)) {
      return &menu->values[i];
    }
  }
  return NULL;
}

int select_many(const Node *n) {
  return n->select_rows && select_flag(n, SEM_MULTIPLE);
}

int select_list(const Bundle *b, int index) {
  while (index >= 0 && b->node[index].select_listed) {
    index = b->node[index].parent;
  }
  return index >= 0 && b->node[index].select_rows ? index : -1;
}

static int occurrence(const Bundle *b, const Rows *rows, int row) {
  const char *value = b->node[rows->nodes[row]].option_value;
  int found = 0;
  for (int i = 0; i < row; i++) {
    const Node *n = &b->node[rows->nodes[i]];
    found += select_tag(n, "option") && !strcmp(n->option_value, value);
  }
  return found;
}

static int picked(const Bundle *b, const Node *n, const SelectValue *saved,
                  const Rows *rows, int row) {
  const Node *option = &b->node[rows->nodes[row]];
  if (n->select_values) {
    for (size_t i = 0; i < n->select_value_count; i++) {
      if (!strcmp(n->select_values[i], option->option_value)) {
        return 1;
      }
    }
    return 0;
  }
  if (ui_node_attribute(n, SEM_VALUE)) {
    return !strcmp(select_string(n, SEM_VALUE), option->option_value);
  }
  if (!saved || !saved->many) {
    return select_flag(option, SEM_SELECTED);
  }
  for (size_t i = 0; i < saved->picked; i++) {
    if (!strcmp(saved->picks[i].value, option->option_value) &&
        saved->picks[i].occurrence == occurrence(b, rows, row)) {
      return 1;
    }
  }
  return 0;
}

static void forget_value(SelectValue *value) {
  free(value->value);
  for (size_t i = 0; i < value->picked; i++) {
    free(value->picks[i].value);
  }
  free(value->picks);
  *value = (SelectValue){.id = value->id};
}

static SelectValue *value_slot(SelectMenu *menu, const char *id) {
  SelectValue *value = stored(menu, id);
  if (value) {
    forget_value(value);
    return value;
  }
  SelectValue *values = realloc(menu->values, (menu->count + 1) * sizeof *values);
  if (!values) {
    bundle_fatal("cannot allocate select state");
  }
  menu->values = values;
  value = &values[menu->count++];
  *value = (SelectValue){.id = copy(id)};
  return value;
}

void select_prepare(SelectMenu *menu, Bundle *b) {
  for (int i = 0; i < b->nnode; i++) {
    Node *n = &b->node[i];
    if (select_tag(n, "option")) {
      free(n->option_value);
      free(n->option_label);
      n->option_value = ui_node_attribute(n, SEM_VALUE)
                            ? copy(select_string(n, SEM_VALUE))
                            : select_option_text(n->text);
      n->option_label = ui_node_attribute(n, SEM_LABEL)
                            ? copy(select_string(n, SEM_LABEL))
                            : select_option_text(n->text);
    }
  }
  for (size_t i = 0; i < menu->count;) {
    if (by_id(b, menu->values[i].id) >= 0) {
      i++;
      continue;
    }
    forget_value(&menu->values[i]);
    free(menu->values[i].id);
    memmove(menu->values + i, menu->values + i + 1,
            (menu->count - i - 1) * sizeof *menu->values);
    menu->count--;
  }
  for (int i = 0; i < b->nnode; i++) {
    Node *n = &b->node[i];
    if (!select_tag(n, "select")) {
      continue;
    }
    n->select_open = 0;
    Rows rows = options(b, i);
    n->select_prepared = 1;
    n->select_choice = -1;
    const SemAttr *value = ui_node_attribute(n, SEM_VALUE);
    SelectValue *saved = stored(menu, select_string(n, SEM_ID));
    if (select_many(n)) {
      for (int j = 0; j < rows.count; j++) {
        Node *option = &b->node[rows.nodes[j]];
        option->select_picked =
            select_tag(option, "option") && picked(b, n, saved, &rows, j);
        if (option->select_picked && n->select_choice < 0) {
          n->select_choice = rows.nodes[j];
        }
      }
      continue;
    }
    if (saved && saved->many) {
      saved = NULL;
    }
    int ordinal = 0;
    for (int j = 0; j < rows.count; j++) {
      int at = rows.nodes[j];
      Node *option = &b->node[at];
      if (!select_tag(option, "option")) {
        continue;
      }
      if (value) {
        if (n->select_choice < 0 &&
            !strcmp(option->option_value, select_string(n, SEM_VALUE))) {
          n->select_choice = at;
        }
      } else if (saved) {
        if (!strcmp(option->option_value, saved->value) &&
            (n->select_choice < 0 || ordinal == saved->ordinal)) {
          n->select_choice = at;
        }
      } else if (select_flag(option, SEM_SELECTED)) {
        n->select_choice = at;
      }
      ordinal++;
    }
    if (!value && n->select_choice < 0 && !n->select_rows) {
      for (int j = 0; j < rows.count; j++) {
        if (enabled(b, rows.nodes[j])) {
          n->select_choice = rows.nodes[j];
          break;
        }
      }
    }
    for (int j = 0; j < rows.count; j++) {
      b->node[rows.nodes[j]].select_picked = rows.nodes[j] == n->select_choice;
    }
  }
  if (menu->id && select_focused(menu, b) < 0) {
    free(menu->id);
    menu->id = NULL;
    menu->open = 0;
  }
}

const char *select_label(const Bundle *b, const Node *n) {
  return n->select_choice >= 0 ? b->node[n->select_choice].option_label : "";
}

void select_focus(SelectMenu *menu, Bundle *b, int index, int open) {
  const char *id = select_string(&b->node[index], SEM_ID);
  if (!menu->id || strcmp(menu->id, id)) {
    free(menu->id);
    menu->id = copy(id);
  }
  Rows rows = options(b, index);
  menu->hot = -1;
  for (int i = 0; i < rows.count; i++) {
    if (rows.nodes[i] == b->node[index].select_choice) {
      menu->hot = i;
    }
  }
  menu->top = 0;
  menu->remainder = 0;
  menu->anchor = menu->hot;
  menu->marked = 0;
  menu->open = open;
  menu->reveal = 1;
  free(menu->prefix);
  menu->prefix = NULL;
}

void select_store(SelectMenu *menu, Bundle *b, int option) {
  int index = select_focused(menu, b);
  if (index < 0) {
    return;
  }
  Node *n = &b->node[index];
  if (!ui_node_attribute(n, SEM_VALUE)) {
    SelectValue *value = value_slot(menu, select_string(n, SEM_ID));
    value->value = copy(b->node[option].option_value);
    Rows rows = options(b, index);
    for (int i = 0; i < rows.count && rows.nodes[i] != option; i++) {
      if (select_tag(&b->node[rows.nodes[i]], "option")) {
        value->ordinal++;
      }
    }
  }
  Rows rows = options(b, index);
  menu->hot = -1;
  for (int i = 0; i < rows.count; i++) {
    if (rows.nodes[i] == option) {
      menu->hot = i;
    }
  }
  menu->open = 0;
}

int select_pick(SelectMenu *menu, Bundle *b, int option, SelectMode mode) {
  int index = select_focused(menu, b), at = -1, changed = 0;
  if (index < 0) {
    return 0;
  }
  Rows rows = options(b, index);
  for (int i = 0; i < rows.count; i++) {
    if (rows.nodes[i] == option) {
      at = i;
    }
  }
  if (at < 0 || !enabled(b, option)) {
    return 0;
  }
  if (mode != SELECT_RANGE || menu->anchor < 0 || menu->anchor >= rows.count) {
    menu->anchor = at;
  }
  int first = menu->anchor < at ? menu->anchor : at, last = menu->anchor + at - first;
  for (int i = 0; i < rows.count; i++) {
    Node *n = &b->node[rows.nodes[i]];
    if (!enabled(b, rows.nodes[i])) {
      continue;
    }
    int pick =
        mode == SELECT_TOGGLE ? n->select_picked ^ (i == at) : i >= first && i <= last;
    changed |= pick != n->select_picked;
    n->select_picked = pick;
  }
  menu->hot = at;
  menu->marked = 0;
  return changed;
}

void select_store_picks(SelectMenu *menu, Bundle *b) {
  int index = select_focused(menu, b);
  if (index < 0 || ui_node_attribute(&b->node[index], SEM_VALUE)) {
    return;
  }
  Rows rows = options(b, index);
  SelectValue *value = value_slot(menu, select_string(&b->node[index], SEM_ID));
  value->many = 1;
  value->picks = calloc(rows.count ? (size_t)rows.count : 1, sizeof *value->picks);
  if (!value->picks) {
    bundle_fatal("cannot allocate select state");
  }
  for (int i = 0; i < rows.count; i++) {
    const Node *n = &b->node[rows.nodes[i]];
    if (n->select_picked) {
      value->picks[value->picked++] =
          (SelectPick){copy(n->option_value), occurrence(b, &rows, i)};
    }
  }
}

int select_active(SelectMenu *menu, Bundle *b) {
  int index = select_focused(menu, b);
  if (index < 0 || !b->node[index].select_rows) {
    return index;
  }
  Rows rows = options(b, index);
  return menu->hot >= 0 && menu->hot < rows.count ? rows.nodes[menu->hot] : index;
}

static void paint(Bundle *b, int kind, int index) {
  if (b->scene.npaint >= MAX_PAINT) {
    bundle_fatal("too many UI paint commands");
  }
  b->scene.paint[b->scene.npaint++] = (AppPaint){.kind = kind, .index = index};
}

static void rectangle(Bundle *b, int x, int y, int w, int h, unsigned long color,
                      int border) {
  if (b->scene.nrect >= MAX_RECT) {
    bundle_fatal("too many UI rectangles");
  }
  int i = b->scene.nrect++;
  b->scene.rect[i] = (AppRect){.x = x,
                               .y = y,
                               .w = w,
                               .h = h,
                               .color = color,
                               .border = border,
                               .border_color = 0x888888};
  paint(b, PaintRect, i);
}

void select_paint(SelectMenu *menu, Bundle *b) {
  for (int i = 0; i < b->nnode; i++) {
    b->node[i].select_visible = 0;
    b->node[i].select_open = 0;
  }
  int index = select_focused(menu, b);
  if (index < 0 || !menu->open) {
    return;
  }
  Node *field = &b->node[index];
  AppClip anchor = ui_node_window_box(b, index);
  if (select_flag(field, SEM_DISABLED) || anchor.w <= 0 || anchor.h <= 0) {
    menu->open = 0;
    return;
  }
  Rows rows = options(b, index);
  if (!rows.count) {
    menu->open = 0;
    return;
  }
  AppButton *button = NULL;
  for (int i = 0; i < b->scene.nbutton; i++) {
    if (b->scene.button[i].kind == 4 && b->scene.button[i].arg == index) {
      button = &b->scene.button[i];
      break;
    }
  }
  if (!button) {
    menu->open = 0;
    return;
  }
  menu->row = button->h < 24 ? 24 : button->h;
  int below = b->scene.h - anchor.y - anchor.h, above = anchor.y;
  if (below < 0) {
    below = 0;
  }
  if (above < 0) {
    above = 0;
  }
  int down = below >= above || rows.count * menu->row + 2 <= below;
  int room = down ? below : above;
  int visible = (room - 2) / menu->row;
  if (visible > 12) {
    visible = 12;
  }
  if (visible < 1) {
    visible = 1;
    down = 1;
    menu->row =
        b->scene.h > 2 && b->scene.h - 2 < menu->row ? b->scene.h - 2 : menu->row;
  }
  if (visible > rows.count) {
    visible = rows.count;
  }
  menu->w = anchor.w > b->scene.w ? b->scene.w : anchor.w;
  menu->h = visible * menu->row + 2;
  menu->x = anchor.x;
  if (menu->x + menu->w > b->scene.w) {
    menu->x = b->scene.w - menu->w;
  }
  if (menu->x < 0) {
    menu->x = 0;
  }
  menu->y = down ? anchor.y + anchor.h : anchor.y - menu->h;
  if (menu->y + menu->h > b->scene.h) {
    menu->y = b->scene.h - menu->h;
  }
  if (menu->y < 0) {
    menu->y = 0;
  }
  if (menu->hot >= rows.count) {
    menu->hot = rows.count - 1;
  }
  if (menu->top < 0) {
    menu->top = 0;
  }
  if (menu->top > rows.count - visible) {
    menu->top = rows.count - visible;
  }
  if (menu->hot >= 0 && menu->reveal) {
    if (menu->hot < menu->top) {
      menu->top = menu->hot;
    }
    if (menu->hot >= menu->top + visible) {
      menu->top = menu->hot - visible + 1;
    }
  }
  menu->reveal = 0;
  field->select_open = 1;
  unsigned long bg =
      layout_field_background(&b->style[field->style_id], button->foreground);
  rectangle(b, menu->x, menu->y, menu->w, menu->h, bg, 1);
  int height =
      platform_text_height(button->font, button->size, button->weight, button->italic);
  for (int i = menu->top; i < menu->top + visible; i++) {
    int at = rows.nodes[i];
    Node *option = &b->node[at];
    int group = select_tag(option, "optgroup");
    int y = menu->y + 1 + (i - menu->top) * menu->row;
    option->select_visible = 1;
    option->x = menu->x + 1;
    option->y = y;
    option->w = menu->w - 2;
    option->h = menu->row;
    int hot_row = i == menu->hot && !group;
    if (hot_row) {
      rectangle(b, menu->x + 1, y, menu->w - 2, menu->row, 0x2563eb, 0);
    }
    if (b->scene.ntext >= MAX_TEXT) {
      bundle_fatal("too many UI text lines");
    }
    int t = b->scene.ntext++;
    b->scene.text[t] =
        (AppText){.text = (char *)(group ? select_string(option, SEM_LABEL)
                                         : option->option_label),
                  .x = menu->x + 8,
                  .y = y + (menu->row - height) / 2,
                  .size = button->size,
                  .font = button->font,
                  .weight = group ? 1 : button->weight,
                  .italic = button->italic,
                  .color = option->select_disabled ? 0x888888
                           : hot_row               ? 0xffffff
                                                   : button->foreground,
                  .clip_x = menu->x + 1,
                  .clip_y = y,
                  .clip_w = menu->w - 2,
                  .clip_h = menu->row};
    paint(b, PaintText, t);
  }
  if (rows.count > visible && menu->w > 6) {
    int track = menu->h - 2, thumb = track * visible / rows.count;
    if (thumb < 8) {
      thumb = 8;
    }
    if (thumb > track) {
      thumb = track;
    }
    rectangle(b, menu->x + menu->w - 5,
              menu->y + 1 + (track - thumb) * menu->top / (rows.count - visible), 3,
              thumb, 0x888888, 0);
  }
  for (int i = 0; i < rows.count; i++) {
    Node *group = &b->node[rows.nodes[i]];
    if (!select_tag(group, "optgroup")) {
      continue;
    }
    for (int j = 0; j < group->nkids; j++) {
      Node *child = &b->node[group->kids[j]];
      if (!child->select_visible) {
        continue;
      }
      if (!group->select_visible) {
        group->x = child->x;
        group->y = child->y;
        group->w = child->w;
        group->h = child->h;
      } else if (child->y + child->h > group->y + group->h) {
        group->h = child->y + child->h - group->y;
      }
      group->select_visible = 1;
    }
  }
}

/* Hover and click use the same full-width rows, including the scroll offset. */
static int option_at(const SelectMenu *menu, Bundle *b, int x, int y, int *option) {
  if (x < menu->x || x >= menu->x + menu->w || y <= menu->y ||
      y >= menu->y + menu->h - 1 || menu->row <= 0) {
    return -1;
  }
  int index = select_focused(menu, b);
  if (index < 0) {
    return -1;
  }
  Rows rows = options(b, index);
  int row = menu->top + (y - menu->y - 1) / menu->row;
  if (row < 0 || row >= rows.count || !enabled(b, rows.nodes[row])) {
    return -1;
  }
  *option = rows.nodes[row];
  return row;
}

int select_hover(SelectMenu *menu, Bundle *b, int x, int y) {
  int option;
  int row = menu->open ? option_at(menu, b, x, y, &option) : -1;
  if (row < 0 || row == menu->hot) {
    return 0;
  }
  menu->hot = row;
  return 1;
}

int select_click(SelectMenu *menu, Bundle *b, int x, int y, int *option) {
  if (!menu->open) {
    return 0;
  }
  if (x >= menu->x && x < menu->x + menu->w && y >= menu->y && y < menu->y + menu->h) {
    return option_at(menu, b, x, y, option) >= 0 ? 2 : 1;
  }
  menu->open = 0;
  return 1;
}

static int step(Bundle *b, Rows *rows, int current, int direction, int edge) {
  if (edge) {
    for (int i = direction < 0 ? 0 : rows->count - 1; i >= 0 && i < rows->count;
         i -= direction) {
      if (enabled(b, rows->nodes[i])) {
        return i;
      }
    }
    return current;
  }
  int start = current < 0 ? (direction > 0 ? -1 : rows->count) : current;
  for (int i = start + direction; i >= 0 && i < rows->count; i += direction) {
    if (enabled(b, rows->nodes[i])) {
      return i;
    }
  }
  return current;
}

static int prefix_match(const char *label, const char *prefix) {
  for (size_t i = 0; prefix[i]; i++) {
    unsigned char a = label[i], c = prefix[i];
    if (!a) {
      return 0;
    }
    if (a >= 'A' && a <= 'Z') {
      a += 32;
    }
    if (c >= 'A' && c <= 'Z') {
      c += 32;
    }
    if (a != c) {
      return 0;
    }
  }
  return 1;
}

/* A key moved the highlight. A list box and a closed field choose that option too,
 * unless the key only looks for the next one to add. */
static int moved(SelectMenu *menu, Bundle *b, const Rows *rows, int many,
                 SelectMode mode, int *option) {
  menu->reveal = 1;
  if (menu->open || menu->hot < 0) {
    return 1;
  }
  *option = rows->nodes[menu->hot];
  if (many && mode == SELECT_TOGGLE) {
    menu->marked = 1;
    return 1;
  }
  return !many ? 2 : select_pick(menu, b, *option, mode) ? 3 : 1;
}

int select_key(SelectMenu *menu, Bundle *b, unsigned long key, const char *text,
               SelectMode mode, int *option) {
  int index = select_focused(menu, b);
  if (index < 0) {
    return 0;
  }
  if (select_flag(&b->node[index], SEM_DISABLED)) {
    menu->open = 0;
    return 0;
  }
  if (key == 0xff1b && menu->open) {
    menu->open = 0;
    return 1;
  }
  if (key == 0xff09 || key == 0xfe20) {
    menu->open = 0;
    return 0;
  }
  Rows rows = options(b, index);
  int listed = b->node[index].select_rows, many = select_many(&b->node[index]);
  if (many && mode == SELECT_TOGGLE && (key == 'a' || key == 'A')) {
    int changed = 0;
    for (int i = 0; i < rows.count; i++) {
      if (enabled(b, rows.nodes[i]) && !b->node[rows.nodes[i]].select_picked) {
        b->node[rows.nodes[i]].select_picked = changed = 1;
      }
    }
    return changed ? 3 : 1;
  }
  if (listed && key == 0xff0d) {
    return 0;
  }
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  long long ms = (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
  /* A space within a typed name belongs to the name. */
  int space = key == 0x20 && !(menu->prefix && *menu->prefix && text && *text == ' ' &&
                               ms - menu->typed_at <= 1000);
  if (listed && space) {
    if (menu->hot < 0 || menu->hot >= rows.count ||
        !enabled(b, rows.nodes[menu->hot])) {
      return 1;
    }
    *option = rows.nodes[menu->hot];
    return !many ? 2 : select_pick(menu, b, *option, SELECT_TOGGLE) ? 3 : 1;
  }
  if (key == 0xff0d || space) {
    if (menu->open && menu->hot >= 0 && menu->hot < rows.count &&
        enabled(b, rows.nodes[menu->hot])) {
      *option = rows.nodes[menu->hot];
      return 2;
    }
    menu->open = 1;
    menu->reveal = 1;
    return 1;
  }
  if (key == 0xff52 || key == 0xff54 || key == 0xff50 || key == 0xff57 ||
      key == 0xff55 || key == 0xff56) {
    int direction = key == 0xff52 || key == 0xff50 || key == 0xff55 ? -1 : 1;
    int count =
        key != 0xff55 && key != 0xff56 ? 1
        : listed
            ? (listed > 2 ? listed - 1 : 1)
            : (menu->row > 0 && menu->h / menu->row > 1 ? menu->h / menu->row - 1 : 8);
    for (int i = 0; i < count; i++) {
      menu->hot = step(b, &rows, menu->hot, direction, key == 0xff50 || key == 0xff57);
    }
    return moved(menu, b, &rows, many, mode, option);
  }
  if (text && *text && (unsigned char)*text >= 32) {
    if (ms - menu->typed_at > 1000) {
      free(menu->prefix);
      menu->prefix = NULL;
    }
    int repeat = menu->prefix && !strcmp(menu->prefix, text);
    size_t a = menu->prefix && !repeat ? strlen(menu->prefix) : 0, n = strlen(text);
    char *p = realloc(menu->prefix, a + n + 1);
    if (!p) {
      bundle_fatal("cannot allocate select search");
    }
    memcpy(p + a, text, n + 1);
    menu->prefix = p;
    menu->typed_at = ms;
    int current = menu->hot;
    for (int i = 0; i < rows.count; i++) {
      int row = (current + (repeat || a == 0 ? i + 1 : i) + rows.count) % rows.count,
          at = rows.nodes[row];
      if (enabled(b, at) && prefix_match(b->node[at].option_label, p)) {
        menu->hot = row;
        break;
      }
    }
    return moved(menu, b, &rows, many, SELECT_ONLY, option);
  }
  return 0;
}

int select_scroll(SelectMenu *menu, int pixels) {
  if (!menu->open) {
    return 0;
  }
  menu->remainder += pixels;
  int row = menu->row > 0 ? menu->row : 24;
  menu->top += menu->remainder / row;
  menu->remainder %= row;
  return 1;
}

void select_dispose(SelectMenu *menu) {
  free(menu->id);
  free(menu->prefix);
  for (size_t i = 0; i < menu->count; i++) {
    forget_value(&menu->values[i]);
    free(menu->values[i].id);
  }
  free(menu->values);
  *menu = (SelectMenu){0};
}
