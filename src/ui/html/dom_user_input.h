/* What the user does with the page. A page never makes its own input: the host names a
 * file or pipe in ZIRAN_HTML_INPUT, and each line of it is one action:
 *
 *   move X Y          moves the mouse to a place in the window
 *   down, up          presses or releases the main button
 *   key NAME          presses a key; Escape also gives up a drag
 *   languages A,B     changes the languages that the user prefers
 *   wait MS           lets the page run
 *
 * The page stays open until the file ends or the pipe closes. */
#include <fcntl.h>
#include <poll.h>

enum {
  INPUT_POLL_MS = 10,
  DRAG_TURN_MS = 350,
  DRAG_DISTANCE = 3,
  ACTIVATION_MS = 5000
};

/* The parts of the state that are values of the page. */
enum {
  INPUT_OVER,    /* below the mouse */
  INPUT_PRESSED, /* where the button went down */
  INPUT_SOURCE,  /* what is being dragged */
  INPUT_CHOSEN,  /* the immediate user selection */
  INPUT_TARGET,  /* the current target element */
  INPUT_ITEMS,   /* the drag data store */
  INPUT_RANGE,   /* the dragged selection */
  INPUT_FIELD,   /* the text control with the dragged selection */
  INPUT_SLOTS
};

static struct {
  int file, state; /* 0 before the first look, 1 while open, -1 at the end */
  char line[256];
  size_t used;
  double ready, turn, activation;
  double x, y, press_x, press_y;
  int buttons, tried, dragging;
  size_t from, to; /* the dragged part of a text control */
  char operation[8], allowed[16];
  char languages[256];
  unsigned generation;
} user_input;

typedef struct {
  Node *node;
  double x, y;
} Hit;

static ZxValue *input_values(ZxRuntime *r) {
  return host_state(r).heap->items[HOST_INPUT].heap->items;
}

static Node *input_node(ZxRuntime *r, int slot) {
  return zx_userdata_data(input_values(r)[slot], &node_class);
}

static Node *node_page(Node *node) {
  Node *doc = tree_root(node);
  while (doc->shadow_host.type == ZX_USERDATA) {
    doc = tree_root(unwrap(doc->shadow_host));
  }
  return doc;
}

/* The element at a place of the window, in the innermost frame that is there. */
static Hit hit_test(ZxRuntime *r, Node *doc, double x, double y) {
  Hit hit = {NULL, x, y};
  while (x >= 0 && y >= 0 && x < viewport_size(r, doc, 1) &&
         y < viewport_size(r, doc, 0)) {
    page_open();
    ZxValue found = hit_elements(r, doc, x, y + doc->scroll_y, 0);
    if (!found.heap->length) {
      page_close();
      break;
    }
    hit = (Hit){unwrap(found.heap->items[0]), x, y};
    const LayoutBox *box = box_of(hit.node);
    if (!element_in(hit.node, "iframe") || !box ||
        hit.node->content.type != ZX_USERDATA) {
      page_close();
      break;
    }
    x -= box->x + box->border[LEFT] + box->padding[LEFT];
    y -= box->y - doc->scroll_y + box->border[TOP] + box->padding[TOP];
    page_close();
    doc = unwrap(hit.node->content);
  }
  return hit;
}

/* Dispatches EVENT while its page is the one that runs. */
static int send_input(ZxRuntime *r, Node *node, ZxValue event, int click) {
  ZxValue *state = host_state(r).heap->items;
  ZxValue live[] = {state[0], event, node->self};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  state[0] = node_page(node)->self;
  int done = click ? send_click(r, node, event) : dispatch_event(r, node->self, event);
  state[0] = live[0];
  r->roots = roots.parent;
  return done;
}

static ZxValue mouse_event(ZxRuntime *r, const char *class, const char *type, Hit hit,
                           Node *related) {
  ZxValue event = new_event(r, class, type), window = node_page(hit.node)->window;
  int pointer = !strcmp(class, "PointerEvent"), moves = strstr(type, "move") != NULL;
  int own = strstr(type, "enter") || strstr(type, "leave"),
      drag = !strcmp(class, "DragEvent");
  set_part(r, event, "bubbles", zx_boolean(drag || !own));
  set_part(r, event, "cancelable", zx_boolean(drag || !own));
  set_part(r, event, "composed", zx_boolean(drag || !own));
  set_part(r, event, "view", window.type == ZX_USERDATA ? window : zx_null());
  set_part(r, event, "clientX", zx_number(hit.x));
  set_part(r, event, "clientY", zx_number(hit.y));
  set_part(r, event, "screenX", zx_number(hit.x));
  set_part(r, event, "screenY", zx_number(hit.y));
  set_part(r, event, "buttons", zx_number(user_input.buttons));
  set_part(r, event, "relatedTarget", handle(related));
  if (pointer) {
    set_part(r, event, "pointerId", zx_number(1));
    set_part(r, event, "pointerType", zx_utf8(r, "mouse"));
    set_part(r, event, "isPrimary", zx_boolean(1));
    set_part(r, event, "pressure", zx_number(user_input.buttons ? 0.5 : 0));
    set_part(r, event, "button", zx_number(moves ? -1 : 0));
  }
  return event;
}

/* A pointer event and the mouse event that goes with it. Returns whether the page let
 * the mouse event do what it is for. */
static int mouse_pair(ZxRuntime *r, const char *name, Hit hit, Node *related) {
  char type[32];
  snprintf(type, sizeof type, "pointer%s", name);
  send_input(r, hit.node, mouse_event(r, "PointerEvent", type, hit, related), 0);
  if (!strcmp(name, "cancel")) {
    return 1;
  }
  snprintf(type, sizeof type, "mouse%s", name);
  ZxValue event = mouse_event(r, "MouseEvent", type, hit, related);
  if (!strcmp(name, "down") || !strcmp(name, "up")) {
    set_part(r, event, "detail", zx_number(1));
  }
  return send_input(r, hit.node, event, 0);
}

/* Tells the elements that the mouse went out of or into. */
static void mouse_over(ZxRuntime *r, Hit hit) {
  Node *old = input_node(r, INPUT_OVER);
  if (old == hit.node) {
    return;
  }
  input_values(r)[INPUT_OVER] = handle(hit.node);
  int same = old && hit.node && node_page(old) == node_page(hit.node);
  Node *common = same ? range_common(old, hit.node) : NULL;
  if (old) {
    Hit left = {old, hit.x, hit.y};
    mouse_pair(r, "out", left, same ? hit.node : NULL);
    for (Node *n = old; n && n != common; n = parent(n)) {
      if (n->html.type == HTML_ELEMENT) {
        left.node = n;
        mouse_pair(r, "leave", left, same ? hit.node : NULL);
      }
    }
  }
  if (!hit.node) {
    return;
  }
  mouse_pair(r, "over", hit, same ? old : NULL);
  Node *path[256];
  size_t depth = 0;
  for (Node *n = hit.node; n && n != common && depth < 256; n = parent(n)) {
    if (n->html.type == HTML_ELEMENT) {
      path[depth++] = n;
    }
  }
  while (depth) {
    mouse_pair(r, "enter", (Hit){path[--depth], hit.x, hit.y}, same ? old : NULL);
  }
}

/* What dropEffect says before the page answers. */
static const char *default_effect(ZxRuntime *r) {
  const char *allowed = user_input.allowed;
  Node *source = input_node(r, INPUT_SOURCE);
  if (!strcmp(allowed, "uninitialized")) {
    return input_values(r)[INPUT_FIELD].type == ZX_USERDATA       ? "move"
           : element_in(source, "a") && attribute(source, "href") ? "link"
                                                                  : "copy";
  }
  return token_in("none move", allowed) ? allowed
         : !strncmp(allowed, "link", 4) ? "link"
                                        : "copy";
}

/* Fires the drag-and-drop event NAME. EFFECT gets what the page chose for it. */
static int drag_event(ZxRuntime *r, const char *name, Hit hit, Node *related,
                      char effect[8]) {
  int start = !strcmp(name, "dragstart"), end = !strcmp(name, "dragend");
  int mode = start                   ? TRANSFER_WRITE
             : !strcmp(name, "drop") ? TRANSFER_READ
                                     : TRANSFER_PROTECTED;
  ZxValue window = node_page(hit.node)->window;
  if (window.type != ZX_USERDATA) {
    return 1;
  }
  ZxValue phase = zx_number(mode), store = zx_array(r, &phase, 1);
  ZxValue transfer = transfer_new(r, window.heap->items[0].heap->items[1],
                                  input_values(r)[INPUT_ITEMS], store);
  ZxValue own = transfer.heap->items[0].heap->items[2];
  ZxValue event = mouse_event(r, "DragEvent", name, hit, related);
  ZxValue live[] = {store, transfer, event, own};
  ZxRoots roots = {r->roots, live, 4};
  r->roots = &roots;
  int over = token_in("dragenter dragover", name);
  put(r, own, "dropEffect",
      zx_utf8(r, over                           ? default_effect(r)
                 : end || !strcmp(name, "drop") ? user_input.operation
                                                : "none"));
  put(r, own, "effectAllowed", zx_utf8(r, user_input.allowed));
  set_part(r, event, "dataTransfer", transfer);
  if (end || !strcmp(name, "dragleave")) {
    set_part(r, event, "cancelable", zx_boolean(0));
  }
  int done = send_input(r, hit.node, event, 0);
  char value[32];
  member_name(field(r, own, "dropEffect"), value);
  if (effect) {
    snprintf(effect, 8, "%s", value);
  }
  if (start) {
    member_name(field(r, own, "effectAllowed"), value);
    snprintf(user_input.allowed, sizeof user_input.allowed, "%s", value);
  }
  store.heap->items[0] = zx_number(TRANSFER_CLOSED);
  r->roots = roots.parent;
  return done;
}

/* The place in the text of a control that is nearest to a place of the window. */
static size_t field_offset(ZxRuntime *r, Hit hit) {
  Node *node = hit.node, *doc = node_page(node);
  ZxValue text = control_value(r, node);
  size_t length = text.heap->length, best = 0;
  ZxRoots roots = {r->roots, &text, 1};
  r->roots = &roots;
  page_open();
  layout(r, doc);
  const LayoutBox *box = box_of(node);
  cairo_t *cr = box ? text_font(r, node, NULL, 1) : NULL;
  if (cr) {
    int lines = element_in(node, "textarea");
    double x = hit.x - box->x - box->border[LEFT] - box->padding[LEFT];
    double y = hit.y + doc->scroll_y - box->y - box->border[TOP] - box->padding[TOP];
    double room = box->width - edges(box, 1), line = text_line(r, node);
    double left = lines ? fmax(0, floor(y / line)) : 0;
    hb_font_t *face = shape_font(cr, font_size_of(r, node, NULL));
    const uint16_t *units = text.heap->text;
    for (size_t start = 0;; left--) {
      /* A line ends at a break, or before the word that does not fit. */
      size_t end = start, space = 0;
      while (end < length && units[end] != '\n') {
        if (lines && end > start && shape_word(face, units, start, end + 1, 0) > room) {
          break;
        }
        end++;
        space = units[end - 1] == ' ' ? end : space;
      }
      int hard = end < length && units[end] == '\n';
      size_t after = hard ? end + 1 : end;
      if (end < length && !hard && space > start) {
        end = after = space;
      }
      if (left < 1 || after >= length) {
        double nearest = INFINITY;
        for (size_t i = start; i <= end; i++) {
          double away =
              fabs(x - (i > start ? shape_word(face, units, start, i, 0) : 0));
          if (away < nearest) {
            nearest = away;
            best = i;
          }
        }
        break;
      }
      start = after;
    }
    shaper.font_destroy(face);
    raster.destroy(cr);
  }
  page_close();
  r->roots = roots.parent;
  return best;
}

static int text_target(Node *node) {
  return editable(node) || element_in(node, "textarea") ||
         (element_in(node, "input") &&
          token_in("text search tel url email password number", input_type(node)));
}

/* The text of the drag data store, or undefined. */
static ZxValue dragged_text(ZxRuntime *r) {
  ZxValue items = input_values(r)[INPUT_ITEMS], plain = zx_utf8(r, "text/plain");
  for (size_t i = 0; i < items.heap->length; i++) {
    ZxValue *record = items.heap->items[i].heap->items;
    if (record[1].type == ZX_STRING && zx_same_value(record[0], plain)) {
      return record[1];
    }
  }
  return zx_void();
}

static int input_change(ZxRuntime *r, Node *node, const char *type, const char *kind,
                        ZxValue text) {
  ZxValue event = new_event(r, "InputEvent", type);
  int before = !strcmp(type, "beforeinput");
  set_part(r, event, "bubbles", zx_boolean(1));
  set_part(r, event, "composed", zx_boolean(1));
  set_part(r, event, "cancelable", zx_boolean(before));
  set_part(r, event, "inputType", zx_utf8(r, kind));
  set_part(r, event, "data", text);
  return send_input(r, node, event, 0);
}

/* Changes a part of the text of a control. */
static void field_edit(ZxRuntime *r, Node *node, size_t from, size_t to, ZxValue text,
                       const char *select) {
  if (selectable_text(node)) {
    ZxValue edit[] = {node->self, zx_utf8(r, "setRangeText")};
    ZxValue args[] = {text, zx_number((double)from), zx_number((double)to),
                      zx_utf8(r, select)};
    zx_call(r, zx_native_closure(r, edit_range, edit, 2), args, 4);
  } else {
    set_control_value(r, node, zx_join_strings(r, control_value(r, node), text));
  }
}

/* Puts dropped text at the place of the mouse. */
static void drop_text(ZxRuntime *r, Hit hit, ZxValue text) {
  Node *node = hit.node, *doc = node_page(node);
  ZxValue place[] = {zx_number(hit.x), zx_number(hit.y)};
  ZxValue which[] = {doc->self, zx_boolean(1)}, live[] = {text, zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  if (!disabled(node) && !attribute(node, "readonly") &&
      input_change(r, node, "beforeinput", "insertFromDrop", text)) {
    if (element_in(node, "input textarea")) {
      size_t at = field_offset(r, hit);
      field_edit(r, node, at, at, text, "select");
      if (node == input_node(r, INPUT_FIELD) && at <= user_input.from) {
        user_input.from += text.heap->length;
        user_input.to += text.heap->length;
      }
    } else {
      live[1] = zx_call(r, zx_native_closure(r, caret_from_point, which, 2), place, 2);
      Node *inserted = text_node(r, text);
      if (live[1].type == ZX_USERDATA &&
          mutation_within(unwrap(list_state(live[1])[0]), node)) {
        range_insert(r, list_state(live[1]), inserted);
      } else {
        insert_node(r, node, inserted, NULL, NULL);
      }
    }
    input_change(r, node, "input", "insertFromDrop", text);
  }
  r->roots = roots.parent;
}

/* Ends the drag. Nothing drops if the user or the page has GIVEN UP. */
static void drag_finish(ZxRuntime *r, Hit hit, int given_up) {
  ZxValue *state = input_values(r);
  Node *target = input_node(r, INPUT_TARGET), *source = input_node(r, INPUT_SOURCE);
  char *operation = user_input.operation;
  Node *field = input_node(r, INPUT_FIELD);
  if (field && field == target && !given_up) {
    size_t at = field_offset(r, (Hit){target, hit.x, hit.y});
    given_up = at >= user_input.from && at <= user_input.to; /* back where it was */
  }
  int dropped = !given_up && target && strcmp(operation, "none");
  Hit at = {target, hit.x, hit.y};
  if (!dropped) {
    if (target) {
      drag_event(r, "dragleave", at, NULL, NULL);
    }
    strcpy(operation, "none");
  } else {
    char effect[8];
    if (!drag_event(r, "drop", at, NULL, effect)) {
      strcpy(operation, effect);
    } else if (text_target(target) && dragged_text(r).type == ZX_STRING) {
      drop_text(r, at, dragged_text(r));
    } else {
      strcpy(operation, "none");
    }
  }
  if (source) {
    drag_event(r, "dragend", (Hit){source, hit.x, hit.y}, NULL, NULL);
  }
  ZxValue range = state[INPUT_RANGE];
  Node *start =
      range.type == ZX_USERDATA ? parent(endpoint(list_state(range), 0).node) : NULL;
  if (dropped && target && text_target(target) && !strcmp(operation, "move") && start &&
      editable(start) &&
      input_change(r, start, "beforeinput", "deleteByDrag", zx_null())) {
    range_contents(r, list_state(range), 0, 1);
    input_change(r, start, "input", "deleteByDrag", zx_null());
  }
  if (dropped && target && text_target(target) && !strcmp(operation, "move") && field &&
      !disabled(field) && !attribute(field, "readonly") &&
      input_change(r, field, "beforeinput", "deleteByDrag", zx_null())) {
    field_edit(r, field, user_input.from, user_input.to, zx_utf8(r, ""), "preserve");
    input_change(r, field, "input", "deleteByDrag", zx_null());
  }
  user_input.dragging = 0;
  for (int i = INPUT_PRESSED; i < INPUT_SLOTS; i++) {
    state[i] = zx_void();
  }
}

/* One round of the drag: what the source, the chosen element and the target hear. */
static void drag_turn(ZxRuntime *r, Hit hit) {
  ZxValue *state = input_values(r);
  Node *source = input_node(r, INPUT_SOURCE);
  char *operation = user_input.operation;
  user_input.turn = monotonic_ms() + DRAG_TURN_MS;
  if (!drag_event(r, "drag", (Hit){source, hit.x, hit.y}, NULL, NULL)) {
    strcpy(operation, "none");
    drag_finish(r, hit, 1);
    return;
  }
  Node *old = input_node(r, INPUT_TARGET), *chosen = hit.node;
  int changed = !zx_same_value(state[INPUT_CHOSEN], handle(chosen));
  state[INPUT_CHOSEN] = handle(chosen);
  if (changed && chosen != old) {
    Node *target = NULL;
    if (chosen) {
      Node *body = page_body(node_page(chosen));
      if (!drag_event(r, "dragenter", hit, old, NULL) ||
          (text_target(chosen) && dragged_text(r).type == ZX_STRING)) {
        target = chosen;
      } else if (chosen == body) {
        target = old;
      } else {
        target = body;
        Hit at = {body ? body : node_page(chosen), hit.x, hit.y};
        drag_event(r, "dragenter", at, old, NULL);
      }
    }
    state[INPUT_TARGET] = handle(target);
    if (old && old != target) {
      drag_event(r, "dragleave", (Hit){old, hit.x, hit.y}, target, NULL);
    }
  }
  Node *target = input_node(r, INPUT_TARGET);
  if (!target) {
    strcpy(operation, "none");
    return;
  }
  char effect[8];
  if (drag_event(r, "dragover", (Hit){target, hit.x, hit.y}, NULL, effect)) {
    int text = text_target(target) && dragged_text(r).type == ZX_STRING;
    strcpy(operation, !text ? "none"
                      : state[INPUT_RANGE].type == ZX_USERDATA ||
                              state[INPUT_FIELD].type == ZX_USERDATA
                          ? "move"
                          : "copy");
    return;
  }
  const char *allowed = user_input.allowed;
  int any = token_in("uninitialized all", allowed);
  int fits = !strcmp(effect, "copy") ? any || !strncmp(allowed, "copy", 4)
             : !strcmp(effect, "link")
                 ? any || !strncmp(allowed, "link", 4) || !strcmp(allowed, "copyLink")
             : !strcmp(effect, "move")
                 ? any || token_in("move copyMove linkMove", allowed)
                 : 0;
  strcpy(operation, fits ? effect : "none");
}

static void drag_item(ZxRuntime *r, const char *type, ZxValue text) {
  ZxValue record[] = {zx_utf8(r, type), text};
  push(r, input_values(r)[INPUT_ITEMS], zx_array(r, record, 2));
}

/* The selection of the page, if the button went down on it. */
static ZxValue pressed_selection(ZxRuntime *r, Hit press) {
  Node *doc = node_page(press.node);
  ZxValue range =
      doc->selection.type == ZX_USERDATA ? list_state(doc->selection)[1] : zx_null();
  if (range.type != ZX_USERDATA) {
    return zx_void();
  }
  ZxValue *points = list_state(range);
  if (!compare_points(endpoint(points, 0), endpoint(points, 1))) {
    return zx_void();
  }
  ZxValue rects = range_rects(r, endpoint(points, 0), endpoint(points, 1), RANGE_RECTS);
  double count = field(r, rects, "length").number;
  for (double i = 0; i < count; i++) {
    ZxValue rect = zx_get(r, rects, zx_number(i));
    if (press.x >= field(r, rect, "left").number &&
        press.x < field(r, rect, "right").number &&
        press.y >= field(r, rect, "top").number &&
        press.y < field(r, rect, "bottom").number) {
      return range;
    }
  }
  return zx_void();
}

static int draggable(Node *node) {
  const char *value = attribute(node, "draggable");
  if (value && (!strcasecmp(value, "true") || !strcasecmp(value, "false"))) {
    return !strcasecmp(value, "true");
  }
  return element_in(node, "img") || (element_in(node, "a") && attribute(node, "href"));
}

/* Adds the microdata and the addresses of the dragged nodes: of the source, or of all
 * that a selection has a part of. Microdata goes along only if there is some. */
static void drag_nodes(ZxRuntime *r, Node *source, ZxValue range) {
  char *json = NULL;
  size_t size = 0;
  FILE *out = open_memstream(&json, &size);
  if (!out) {
    zx_error("out of memory");
  }
  int selected = range.type == ZX_USERDATA, items = 0;
  Node *doc = node_page(source);
  ZxValue urls = zx_void();
  ZxRoots roots = {r->roots, &urls, 1};
  r->roots = &roots;
  fputs("{\"items\":[", out);
  for (Node *n = selected ? first(doc) : source; n; n = following(doc, n)) {
    if (n->html.type != HTML_ELEMENT) {
      continue;
    }
    if (selected) {
      Boundary a = endpoint(list_state(range), 0), b = endpoint(list_state(range), 1),
               here = {n, 0};
      if (!mutation_within(a.node, n) && !mutation_within(b.node, n) &&
          (compare_points(here, a) < 0 || compare_points(here, b) >= 0)) {
        continue;
      }
    }
    if (micro_top(n)) {
      fputs(items++ ? "," : "", out);
      micro_item(r, out, n, NULL);
    }
    const char *link = element_in(n, "a")     ? attribute(n, "href")
                       : element_in(n, "img") ? attribute(n, "src")
                                              : NULL;
    ZxValue url =
        link ? try_url(r, zx_utf8(r, link), document_base(r, tree_root(n))) : zx_null();
    if (url.type == ZX_STRING) {
      urls = urls.type == ZX_STRING
                 ? zx_join_strings(r, zx_join_strings(r, urls, zx_utf8(r, "\r\n")), url)
                 : url;
    }
    if (!selected) {
      break;
    }
  }
  fputs("]}", out);
  fclose(out);
  if (items) {
    drag_item(r, "application/microdata+json", zx_utf8(r, json));
  }
  free(json);
  if (urls.type == ZX_STRING) {
    drag_item(r, "text/uri-list", urls);
  }
  r->roots = roots.parent;
}

static void drag_begin(ZxRuntime *r, Hit hit) {
  ZxValue *state = input_values(r);
  Hit press = {input_node(r, INPUT_PRESSED), user_input.press_x, user_input.press_y};
  user_input.tried = 1;
  if (!press.node || node_page(press.node)->html.type != HTML_DOCUMENT) {
    return;
  }
  ZxValue range = pressed_selection(r, press);
  Node *source = press.node;
  int field = selectable_text(source) &&
              source->selection_start < source->selection_end &&
              !(element_in(source, "input") && !strcmp(input_type(source), "password"));
  if (field) {
    size_t at = field_offset(r, press);
    field = at >= source->selection_start && at < source->selection_end;
  }
  if (field) {
    user_input.from = source->selection_start;
    user_input.to = source->selection_end;
  } else if (range.type == ZX_USERDATA) {
    ZxValue *points = list_state(range);
    Node *root = range_common(unwrap(points[0]), unwrap(points[2]));
    Node *stop = range_limit(root, endpoint(points, 1), 1);
    source = range_limit(root, endpoint(points, 0), 0);
    while (source && source != stop && source->html.type != HTML_TEXT) {
      source = following(root, source);
    }
  } else {
    while (source && !(source->html.type == HTML_ELEMENT && draggable(source))) {
      source = parent(source);
    }
  }
  if (!source) {
    return;
  }
  state[INPUT_SOURCE] = source->self;
  state[INPUT_RANGE] = field ? zx_void() : range;
  state[INPUT_FIELD] = field ? source->self : zx_void();
  state[INPUT_ITEMS] = zx_array(r, NULL, 0);
  state[INPUT_CHOSEN] = zx_void();
  state[INPUT_TARGET] = zx_null();
  strcpy(user_input.allowed, "uninitialized");
  strcpy(user_input.operation, "none");
  if (field) {
    ZxValue text = control_value(r, source);
    drag_item(r, "text/plain",
              zx_string(r, text.heap->text + user_input.from,
                        user_input.to - user_input.from));
  } else if (range.type == ZX_USERDATA) {
    ZxValue *points = list_state(range);
    drag_item(r, "text/plain",
              range_string(r, endpoint(points, 0), endpoint(points, 1)));
  }
  drag_nodes(r, source, state[INPUT_RANGE]);
  if (!drag_event(r, "dragstart", (Hit){source, press.x, press.y}, NULL, NULL)) {
    state[INPUT_SOURCE] = state[INPUT_ITEMS] = state[INPUT_RANGE] = state[INPUT_FIELD] =
        zx_void();
    return;
  }
  user_input.dragging = 1;
  int buttons = user_input.buttons;
  user_input.buttons = 0;
  ZxValue cancel =
      mouse_event(r, "PointerEvent", "pointercancel", (Hit){source, 0, 0}, NULL);
  set_part(r, cancel, "cancelable", zx_boolean(0));
  send_input(r, source, cancel, 0);
  user_input.buttons = buttons;
  state[INPUT_OVER] = zx_void();
  drag_turn(r, hit);
}

static void input_moved(ZxRuntime *r, Node *doc) {
  Hit hit = hit_test(r, doc, user_input.x, user_input.y);
  if (user_input.dragging) {
    drag_turn(r, hit);
    return;
  }
  mouse_over(r, hit);
  if (hit.node) {
    mouse_pair(r, "move", hit, NULL);
  }
  if (user_input.buttons && !user_input.tried &&
      hypot(user_input.x - user_input.press_x, user_input.y - user_input.press_y) >
          DRAG_DISTANCE) {
    drag_begin(r, hit);
  }
}

static void input_pressed(ZxRuntime *r, Node *top) {
  Hit hit = hit_test(r, top, user_input.x, user_input.y);
  user_input.buttons = 1;
  user_input.tried = 0;
  user_input.press_x = hit.x;
  user_input.press_y = hit.y;
  input_values(r)[INPUT_PRESSED] = handle(hit.node);
  if (!hit.node) {
    return;
  }
  for (Node *doc = node_page(hit.node);; doc = node_page(unwrap(doc->frame))) {
    doc->transient_activation = doc->sticky_activation = 1;
    if (doc->frame.type != ZX_USERDATA) {
      break;
    }
  }
  user_input.activation = monotonic_ms() + ACTIVATION_MS;
  if (!mouse_pair(r, "down", hit, NULL)) {
    return;
  }
  Node *focus = hit.node;
  while (focus && !(focus->html.type == HTML_ELEMENT && focusable(focus))) {
    focus = parent(focus);
  }
  Node *old = focus_leaf(node_page(hit.node));
  if (focus) {
    focus_with_ring(r, focus, 1, 0);
  } else if (old) {
    focus_with_ring(r, old, 0, 0);
  }
}

static void input_released(ZxRuntime *r, Node *doc) {
  Hit hit = hit_test(r, doc, user_input.x, user_input.y);
  user_input.buttons = 0;
  if (user_input.dragging) {
    drag_finish(r, hit, 0);
    return;
  }
  Node *pressed = input_node(r, INPUT_PRESSED);
  input_values(r)[INPUT_PRESSED] = zx_void();
  if (!hit.node) {
    return;
  }
  mouse_pair(r, "up", hit, NULL);
  if (!pressed || node_page(pressed) != node_page(hit.node)) {
    return;
  }
  Node *clicked = range_common(pressed, hit.node);
  if (clicked && clicked->html.type == HTML_ELEMENT && !disabled(clicked)) {
    hit.node = clicked;
    ZxValue event = mouse_event(r, "PointerEvent", "click", hit, NULL);
    set_part(r, event, "detail", zx_number(1));
    send_input(r, clicked, event, 1);
  }
}

static void input_key(ZxRuntime *r, Node *doc, const char *name) {
  if (user_input.dragging) {
    if (!strcmp(name, "Escape")) {
      drag_finish(r, hit_test(r, doc, user_input.x, user_input.y), 1);
    }
    return;
  }
  const char *types[] = {"keydown", "keyup"};
  for (int i = 0; i < 2; i++) {
    Node *target = focus_leaf(doc);
    target = target ? target : page_body(doc);
    if (!target) {
      return;
    }
    ZxValue event = new_event(r, "KeyboardEvent", types[i]);
    set_part(r, event, "bubbles", zx_boolean(1));
    set_part(r, event, "cancelable", zx_boolean(1));
    set_part(r, event, "composed", zx_boolean(1));
    set_part(r, event, "view", doc->window);
    set_part(r, event, "key", zx_utf8(r, name));
    send_input(r, target, event, 0);
  }
}

/* What STATE of a navigator says of the languages, after the user chose others. */
static ZxValue preferred_languages(ZxRuntime *r, ZxValue state, const char *name) {
  if (field(r, state, "generation").number != user_input.generation) {
    ZxValue list = zx_array(r, NULL, 0);
    ZxRoots roots = {r->roots, &list, 1};
    r->roots = &roots;
    for (const char *at = user_input.languages; *at;) {
      size_t length = strcspn(at, ",");
      push(r, list, zx_utf8_bytes(r, at, length));
      at += length + (at[length] == ',');
    }
    put(r, state, "language", list.heap->items[0]);
    put(r, state, "languages", frozen_list(r, list));
    put(r, state, "generation", zx_number(user_input.generation));
    r->roots = roots.parent;
  }
  return field(r, state, name);
}

/* Each realm hears of new languages on its next turn. */
static int languages_changed(ZxRuntime *r) {
  ZxValue *state = host_state(r).heap->items;
  if (state[HOST_LANGUAGES].number == user_input.generation) {
    return 0;
  }
  state[HOST_LANGUAGES] = zx_number(user_input.generation);
  if (state[0].type != ZX_USERDATA) { /* a worker */
    ZxValue scope = field(r, state[0], "defaultView");
    if (scope.type != ZX_VOID) {
      dispatch_event(r, scope, new_event(r, "Event", "languagechange"));
    }
    return 1;
  }
  ZxValue documents = live_documents(r);
  ZxRoots roots = {r->roots, &documents, 1};
  r->roots = &roots;
  for (size_t i = 0; i < documents.heap->length; i++) {
    Node *doc = unwrap(documents.heap->items[i]);
    if (!doc->closed && doc->window.type == ZX_USERDATA) {
      document_load_event(r, doc, doc->window, "languagechange");
    }
  }
  r->roots = roots.parent;
  return 1;
}

/* Does what LINE says. */
static void input_line(ZxRuntime *r, Node *doc, const char *line) {
  double x, y;
  char word[8];
  int end = 0;
  if (!*line) {
    return;
  }
  if (sscanf(line, "move %lf %lf%n", &x, &y, &end) == 2 && !line[end]) {
    user_input.x = x;
    user_input.y = y;
    input_moved(r, doc);
  } else if (!strcmp(line, "down") && !user_input.buttons) {
    input_pressed(r, doc);
  } else if (!strcmp(line, "up") && user_input.buttons) {
    input_released(r, doc);
  } else if (!strncmp(line, "key ", 4) && line[4]) {
    input_key(r, doc, line + 4);
  } else if (!strncmp(line, "languages ", 10) && line[10]) {
    snprintf(user_input.languages, sizeof user_input.languages, "%s", line + 10);
    user_input.generation++;
  } else if (sscanf(line, "%7s %lf%n", word, &x, &end) == 2 && !line[end] &&
             !strcmp(word, "wait") && x >= 0) {
    user_input.ready = monotonic_ms() + x;
  } else {
    zx_error("ZIRAN_HTML_INPUT: cannot do \"%s\"", line);
  }
}

/* Reads one more line, if there is one. */
static int input_read(char line[sizeof user_input.line]) {
  for (;;) {
    char *stop = memchr(user_input.line, '\n', user_input.used);
    if (stop || (user_input.state < 0 && user_input.used)) {
      size_t length = stop ? (size_t)(stop - user_input.line) : user_input.used;
      size_t taken = length + (stop != NULL);
      memcpy(line, user_input.line, length);
      line[length] = 0;
      user_input.used -= taken;
      memmove(user_input.line, user_input.line + taken, user_input.used);
      return 1;
    }
    if (user_input.state < 0) {
      return 0;
    }
    if (user_input.used == sizeof user_input.line - 1) {
      zx_error("ZIRAN_HTML_INPUT: a line is too long");
    }
    struct pollfd wait = {.fd = user_input.file, .events = POLLIN};
    if (poll(&wait, 1, 0) <= 0) {
      return 0;
    }
    ssize_t got = read(user_input.file, user_input.line + user_input.used,
                       sizeof user_input.line - 1 - user_input.used);
    if (got > 0) {
      user_input.used += (size_t)got;
    } else if (!got || errno != EINTR) {
      close(user_input.file);
      user_input.state = -1;
    }
  }
}

static void input_open(void) {
  const char *path = getenv("ZIRAN_HTML_INPUT");
  user_input.state = -1;
  if (path && *path) {
    user_input.file = open(path, O_RDONLY | O_CLOEXEC);
    if (user_input.file < 0) {
      zx_error("ZIRAN_HTML_INPUT: cannot open %s: %s", path, strerror(errno));
    }
    user_input.state = 1;
  }
}

/* The time in ms until the next look, 0 after something was done, or infinity. */
static double input_changed(ZxRuntime *r, double now, int run) {
  ZxValue *state = host_state(r).heap->items;
  Node *doc = zx_userdata_data(state[0], &node_class);
  if (doc && doc->window.type == ZX_USERDATA && !user_input.state) {
    input_open();
  }
  if (state[HOST_LANGUAGES].number != user_input.generation) {
    return run ? !languages_changed(r) : 0;
  }
  if (!doc) { /* A worker listens as long as there is a user. */
    return user_input.state > 0 ? INPUT_POLL_MS : INFINITY;
  }
  if (user_input.activation && now >= user_input.activation) {
    user_input.activation = 0;
    ZxValue documents = live_documents(r);
    for (size_t i = 0; i < documents.heap->length; i++) {
      unwrap(documents.heap->items[i])->transient_activation = 0;
    }
  }
  if (user_input.state < 0 && !user_input.used && !user_input.dragging) {
    return INFINITY;
  }
  if (!run) {
    return now < user_input.ready ? fmin(user_input.ready - now, INPUT_POLL_MS) : 0;
  }
  if (state[HOST_INPUT].type == ZX_VOID) {
    state[HOST_INPUT] = zx_array(r, NULL, 0);
    for (int i = 0; i < INPUT_SLOTS; i++) {
      push(r, state[HOST_INPUT], zx_void());
    }
  }
  char line[sizeof user_input.line];
  if (now >= user_input.ready && input_read(line)) {
    input_line(r, doc, line);
    return 0;
  }
  if (user_input.dragging) {
    Hit hit = hit_test(r, doc, user_input.x, user_input.y);
    if (user_input.state < 0 && !user_input.used) { /* The user is gone. */
      drag_finish(r, hit, 1);
      return 0;
    }
    if (now >= user_input.turn) {
      drag_turn(r, hit);
      return 0;
    }
  }
  return INPUT_POLL_MS;
}
