/* The styles that a program reads and writes: `element.style` and what
 * getComputedStyle() gives. */

/* The name of a CSS property for that of a member, such as marginTop. */
static void property_name(const char *member, char key[128]) {
  size_t length = 0;
  if (strchr(member, '-')) {
    snprintf(key, 128, "%s", member);
    return;
  }
  if (!strncasecmp(member, "webkit", 6) && isupper((unsigned char)member[6])) {
    strcpy(key, "-");
    length = 1;
  }
  for (const char *at = member; *at; at++) {
    if (isupper((unsigned char)*at) && !(length == 1 && *key == '-')) {
      key[length++] = '-';
    }
    key[length++] = (char)tolower((unsigned char)*at);
  }
  key[length] = 0;
  if (!strcmp(key, "css-float")) {
    strcpy(key, "float");
  }
}

static int known_property(const char *key) {
  char value[64];
  return custom_name(key) || shorthand_named(key) || initial_value(key, value) ||
         css_supports_declaration(key, "initial");
}

static void current_color(ZxRuntime *r, Node *node, const char *pseudo,
                          char color[CSS_VALUE]) {
  computed_text(r, node, pseudo, "color", color);
}

/* The pixels of a length that depends on where the element is. */
static int used_place(ZxRuntime *r, Node *node, const char *key,
                      char value[CSS_VALUE]) {
  static const char *const sides[] = {"top", "right", "bottom", "left"};
  int horizontal = !strcmp(key, "width"), side = -1;
  int margin = !strncmp(key, "margin-", 7), padding = !strncmp(key, "padding-", 8);
  for (int i = 0; i < 4; i++) {
    side = strcmp(key + (margin ? 7 : padding ? 8 : 0), sides[i]) ? side : i;
  }
  if (side < 0 && !horizontal && strcmp(key, "height")) {
    return 0;
  }
  const LayoutBox *box = layout(r, node);
  double number;
  if (!box) {
    number = used_length(r, node, value, NAN);
    if (!isfinite(number)) {
      return 0;
    }
  } else if (margin || padding) {
    number = (margin ? box->margin : box->padding)[side];
  } else if (side < 0) {
    if (box->inline_level) {
      strcpy(value, "auto");
      return 1;
    }
    number =
        (horizontal ? box->width : box->height) -
        (style_is(r, node, "box-sizing", "border-box") ? 0 : edges(box, horizontal));
  } else if (!box->positioned || style_is(r, node, "position", "sticky")) {
    number = used_length(r, node, value, NAN);
    if (!isfinite(number)) {
      return 0;
    }
  } else if (style_is(r, node, "position", "relative")) {
    int across = side == LEFT || side == RIGHT;
    const LayoutBox *outer = parent(node) ? box_of(parent(node)) : NULL;
    double base =
        !outer ? NAN : (across ? outer->width : outer->height) - edges(outer, across);
    number = used_length(r, node, value, base);
    if (!isfinite(number)) {
      number = -style_length(r, node, sides[(side + 2) % 4], base);
    }
    number = isfinite(number) ? number + 0.0 : 0;
  } else {
    double x = 0, y = 0, width = viewport_size(r, tree_root(node), 1),
           height = viewport_size(r, tree_root(node), 0);
    for (Node *p = parent(node); p; p = parent(p)) {
      const LayoutBox *outer = box_of(p);
      if (outer && outer->positioned && !style_is(r, node, "position", "fixed")) {
        x = outer->x + outer->border[LEFT];
        y = outer->y + outer->border[TOP];
        width = outer->width - outer->border[LEFT] - outer->border[RIGHT];
        height = outer->height - outer->border[TOP] - outer->border[BOTTOM];
        break;
      }
    }
    if (style_is(r, node, "position", "fixed")) {
      y = tree_root(node)->scroll_y;
    }
    number = side == TOP     ? box->y - box->margin[TOP] - y
             : side == LEFT  ? box->x - box->margin[LEFT] - x
             : side == RIGHT ? x + width - box->x - box->width - box->margin[RIGHT]
                             : y + height - box->y - box->height - box->margin[BOTTOM];
  }
  char text[48];
  computed_number(text, sizeof text, number == 0 ? 0 : number);
  snprintf(value, CSS_VALUE, "%spx", text);
  return 1;
}

static void computed_shorthand(ZxRuntime *r, Node *node, const char *pseudo,
                               const Shorthand *shorthand, char value[CSS_VALUE]) {
  char names[MAX_PARTS][64];
  char(*parts)[CSS_VALUE] = malloc(MAX_PARTS * sizeof *parts);
  const char *v[MAX_PARTS];
  if (!parts) {
    page_error("out of memory");
  }
  size_t count = part_names(shorthand, names);
  for (size_t i = 0; i < count; i++) {
    computed_text(r, node, pseudo, names[i], parts[i]);
    v[i] = parts[i];
  }
  if (!strcmp(shorthand->name, "text-decoration")) {
    current_color(r, node, pseudo, value);
    v[3] = strcmp(v[3], value) ? v[3] : "currentcolor";
  }
  if (!join_shorthand(shorthand, v, 1, value, CSS_VALUE)) {
    *value = 0;
  }
  free(parts);
}

/* Whether an element isn't part of a line, whatever its `display` says. */
static int stands_alone(ZxRuntime *r, Node *node) {
  char display[CSS_VALUE] = "";
  if (parent(node) && parent(node)->html.type == HTML_ELEMENT) {
    display_of(r, parent(node), display);
  }
  return style_is(r, node, "position", "absolute fixed") ||
         !style_is(r, node, "float", "none") || element_in(node, "html") ||
         token_in("flex inline-flex grid inline-grid", display);
}

/* The value of the property KEY that a computed style shows. */
static void computed_text(ZxRuntime *r, Node *node, const char *pseudo, const char *key,
                          char value[CSS_VALUE]) {
  char name[64];
  physical_name(key, name);
  key = name;
  if (custom_name(key)) {
    if (!custom_value(r, node, key, value, 0)) {
      *value = 0;
    }
    return;
  }
  const Shorthand *shorthand = shorthand_named(key);
  if (shorthand && shorthand->kind != SHORT_GROUP) {
    computed_shorthand(r, node, pseudo, shorthand, value);
    if (*value || shorthand->kind != SHORT_BORDER_IMAGE) {
      return;
    }
  }
  Node *origin = cascaded_style(r, node, pseudo, key, value);
  int given = *value != 0;
  ComputedBox box = {.font_size = font_size_of(r, node, pseudo)};
  if (!strcmp(key, "font-size")) {
    computed_number(value, CSS_VALUE, box.font_size);
    strcat(value, "px");
    return;
  }
  if (!strcmp(key, "font-size-adjust") && *value) {
    computed_font_adjust(r, origin, origin == node ? pseudo : NULL, value);
  }
  if (!given) {
    if (!strcmp(key, "display")) {
      strcpy(value, pseudo ? (!strcmp(pseudo, "file-selector-button") ? "inline-block"
                                                                      : "inline")
                           : default_display(node));
    } else if (!strcmp(key, "direction")) {
      strcpy(value, direction_of(r, node));
    } else if (!strcmp(key, "appearance") &&
               element_in(node, "input button select textarea meter progress")) {
      strcpy(value, "auto");
    } else if (!strcmp(key, "unicode-bidi") && !pseudo &&
               is_block(default_display(node))) {
      strcpy(value, "isolate");
    } else {
      strcpy(value, computed_initial(key));
    }
  }
  if (!strcmp(key, "display") && !pseudo && !strncmp(value, "inline", 6) &&
      stands_alone(r, node)) {
    static const char *const outer[][2] = {{"inline", "block"},
                                           {"inline-block", "block"},
                                           {"inline-flex", "flex"},
                                           {"inline-grid", "grid"},
                                           {"inline-table", "table"}};
    for (size_t i = 0; i < sizeof outer / sizeof *outer; i++) {
      if (!strcmp(value, outer[i][0])) {
        strcpy(value, outer[i][1]);
        break;
      }
    }
  }
  if (!pseudo && used_place(r, node, key, value)) {
    return;
  }
  if (!strcmp(key, "font-weight")) {
    double outer = 400;
    if (token_in("bolder lighter", value)) {
      char around[CSS_VALUE];
      Node *p = pseudo ? node : parent(node);
      if (p && p->html.type == HTML_ELEMENT) {
        computed_text(r, p, NULL, key, around);
        outer = ascii_strtod(around, NULL);
      }
      int bold = !strcmp(value, "bolder");
      strcpy(value, bold ? (outer < 350   ? "400"
                            : outer < 550 ? "700"
                                          : "900")
                         : (outer < 550   ? "100"
                            : outer < 750 ? "400"
                                          : "700"));
    }
    strcpy(value, !strcmp(value, "bold")     ? "700"
                  : !strcmp(value, "normal") ? "400"
                                             : value);
    return;
  }
  if (!strcmp(key, "line-height")) {
    char *unit, text[48];
    double number = ascii_strtod(value, &unit);
    if (strcmp(value, "normal")) {
      number = unit != value && !*unit
                   ? number * box.font_size
                   : used_length(r, origin, value, font_size_of(r, origin, NULL));
      computed_number(text, sizeof text, number);
      snprintf(value, CSS_VALUE, "%spx", text);
    }
    return;
  }
  if (!strncmp(key, "border-", 7) && computed_ends_with(key, "-width") &&
      strcmp(key, "border-image-width")) {
    char style[64], kind[CSS_VALUE];
    snprintf(style, sizeof style, "%.*sstyle", (int)strlen(key) - 5, key);
    cascaded_style(r, node, pseudo, style, kind);
    if (!*kind || token_in("none hidden", kind)) {
      strcpy(value, "0px");
      return;
    }
  }
  if (!strcmp(key, "min-width") || !strcmp(key, "min-height")) {
    strcpy(value, strcmp(value, "auto") ? value : "0px");
  }
  if (!strcmp(key, "vertical-align") && !strcmp(value, "inherit")) {
    strcpy(value, "middle");
  }
  if (!strcmp(key, "text-align") && !strcmp(value, "-internal-center")) {
    strcpy(value, "center");
  }
  if (!strcmp(key, "content") && !strcmp(value, "normal") && pseudo &&
      token_in("before after", pseudo)) {
    strcpy(value, "none");
  }
  if (!strcmp(key, "content") && !strncasecmp(value, "attr(", 5) &&
      value[strlen(value) - 1] == ')') {
    value[strlen(value) - 1] = 0;
    const char *text = attribute(node, trim(value + 5));
    char quoted[CSS_VALUE];
    snprintf(quoted, sizeof quoted, "\"%.500s\"", text ? text : "");
    strcpy(value, quoted);
    return;
  }
  if (!strcmp(key, "text-emphasis-style")) {
    char mode[CSS_VALUE];
    computed_text(r, node, pseudo, "writing-mode", mode);
    box.vertical = !strncmp(mode, "vertical-", 9) || !strncmp(mode, "sideways-", 9);
  }
  if (computed_needs_box(key)) {
    const LayoutBox *place = pseudo ? NULL : layout(r, node);
    if (!place && !pseudo && computed_ends_with(key, "-origin")) {
      return;
    }
    int flat = !place || place->inline_level;
    box.width = flat ? 0 : place->width;
    box.height = flat ? 0 : place->height;
  }
  char color[CSS_VALUE];
  if (strcmp(key, "color") &&
      (computed_mentions(value, "currentcolor") || !strcmp(key, "caret-color") ||
       token_in("text-emphasis column-rule row-rule rule", key))) {
    if (!strcmp(key, "caret-color") && !strcmp(value, "auto")) {
      strcpy(value, "currentcolor");
    }
    current_color(r, node, pseudo, color);
    box.current_color = color;
  }
  if (given || box.current_color || strcmp(key, "transform")) {
    computed_serialize(key, value, CSS_VALUE, &box);
  }
  unsigned rgb, alpha;
  if (token_in("color background-color", key) &&
      css_color(value, NULL, NULL, &rgb, &alpha)) {
    if (alpha == 255) {
      snprintf(value, CSS_VALUE, "rgb(%u, %u, %u)", rgb >> 16, rgb >> 8 & 255,
               rgb & 255);
    } else {
      ascii_snprintf(value, CSS_VALUE, "rgba(%u, %u, %u, %.3g)", rgb >> 16,
                     rgb >> 8 & 255, rgb & 255, opacity_of(alpha));
    }
  }
}

/* What a style object holds. */
enum { STYLE_NODE, STYLE_COMPUTED, STYLE_PART };

static const char *style_part(ZxValue style, char part[64]) {
  member_name(list_state(style)[STYLE_PART], part);
  return *part ? part + strspn(part, ":") : NULL;
}

/* Elements outside a document have no computed styles. */
static int in_page(Node *node) {
  while (parent(node)) {
    node = parent(node);
  }
  return node->html.type == HTML_DOCUMENT || node->shadow_host.type != ZX_VOID;
}

static void rule_declarations(ZxRuntime *, ZxValue, Declarations *);
static void store_rule(ZxValue, ZxValue);

/* The declarations that a style object writes: those of an element or of a rule. */
static void own_declarations(ZxRuntime *r, ZxValue style, Declarations *list) {
  const ZxValue *state = list_state(style);
  Node *node = zx_userdata_data(state[STYLE_NODE], &node_class);
  if (!node) {
    rule_declarations(r, state[STYLE_NODE], list);
  } else if (!zx_truth(state[STYLE_COMPUTED])) {
    declarations_read(list, attribute(node, "style"));
  }
}

/* The value of the property KEY of a style object. */
static ZxValue read_style(ZxRuntime *r, ZxValue style, const char *key) {
  Node *node = zx_userdata_data(list_state(style)[STYLE_NODE], &node_class);
  char value[CSS_VALUE * 2] = "", part[64];
  int important = 0;
  key = plain_property(key);
  if (zx_truth(list_state(style)[STYLE_COMPUTED])) {
    if (known_property(key) && in_page(node)) {
      page_open();
      computed_text(r, node, style_part(style, part), key, value);
      page_close();
    }
    return zx_utf8(r, value);
  }
  Declarations list = {0};
  own_declarations(r, style, &list);
  const Shorthand *shorthand = shorthand_named(key);
  const Declaration *own = declaration_named(&list, key);
  if (own) {
    snprintf(value, sizeof value, "%s", own->pending ? "" : own->value);
  } else if (shorthand &&
             !declared_shorthand(&list, shorthand, value, sizeof value, &important)) {
    *value = 0;
  }
  declarations_free(&list);
  return zx_utf8(r, value);
}

static void store_style(ZxRuntime *r, ZxValue style, Declarations *list) {
  ZxValue owner = list_state(style)[STYLE_NODE], text = declarations_text(r, list);
  Node *node = zx_userdata_data(owner, &node_class);
  declarations_free(list);
  if (!node) {
    store_rule(owner, text);
    return;
  }
  const char *old = attribute(node, "style");
  char *now = zx_to_utf8(r, text);
  int same = old && !strcmp(old, now);
  free(now);
  if (!same) {
    write_attribute(r, node, "style", text, 0);
  }
}

static int remove_property(Declarations *list, const char *key) {
  char names[MAX_PARTS][64];
  const Shorthand *shorthand = shorthand_named(key);
  size_t count = shorthand ? part_names(shorthand, names) : 0;
  int removed = declaration_remove(list, key);
  for (size_t i = 0; i < count; i++) {
    removed |= declaration_remove(list, names[i]);
  }
  return removed;
}

/* Refuses to change computed styles. HOW is what the program does. */
static void need_own_style(ZxRuntime *r, ZxValue style, const char *how,
                           const char *key) {
  if (zx_truth(list_state(style)[STYLE_COMPUTED])) {
    char message[256], part[80] = "";
    if (key) {
      snprintf(part, sizeof part, "the '%.60s' property is ", key);
    }
    snprintf(message, sizeof message,
             "Failed to %s 'CSSStyleDeclaration': These styles are computed, and "
             "therefore %sread-only.",
             how, part);
    dom_exception(r, "NoModificationAllowedError", message);
  }
}

static void write_style(ZxRuntime *r, ZxValue style, const char *key, ZxValue value,
                        int important) {
  char *text =
      zx_to_utf8(r, value.type == ZX_NULL ? zx_utf8(r, "") : zx_text(r, value));
  Declarations list = {0}, given = {0};
  key = plain_property(key);
  own_declarations(r, style, &list);
  int changed;
  if (!text[strspn(text, " \t\r\n\f")]) {
    changed = remove_property(&list, key);
  } else {
    changed = !strchr(text, '!') && declare(&given, key, text, important);
    /* A new value may change whether a shorthand is stored whole or split. */
    if (changed && shorthand_named(key) && given.count) {
      if (given.items[0].whole) {
        remove_property(&list, key);
      } else {
        declaration_remove(&list, key);
      }
    }
    for (size_t i = 0; i < given.count; i++) {
      const Declaration *d = &given.items[i];
      Declaration *old = declaration_named(&list, d->name);
      if (old) {
        free(old->value);
        old->value = css_copy(d->value);
        old->pending = d->pending;
        old->important = d->important;
      } else {
        declaration_add(&list, d->name, d->value, d->important);
        list.items[list.count - 1].pending = d->pending;
      }
    }
  }
  declarations_free(&given);
  free(text);
  if (changed) {
    store_style(r, style, &list);
  } else {
    declarations_free(&list);
  }
}

/* The names of a style object's properties, or the one with this number. */
static size_t style_names(ZxRuntime *r, ZxValue style, size_t number, char name[64]) {
  size_t count = 0;
  *name = 0;
  if (zx_truth(list_state(style)[STYLE_COMPUTED])) {
    for (const char *at = in_page(unwrap(list_state(style)[STYLE_NODE])) ? css_initial
                                                                         : "";
         *at; at += strcspn(at, ";") + 1) {
      if (count++ == number) {
        snprintf(name, 64, "%.*s", (int)strcspn(at, ":"), at);
      }
    }
    return count;
  }
  Declarations list = {0};
  own_declarations(r, style, &list);
  count = list.count;
  if (number < count) {
    snprintf(name, 64, "%s", list.items[number].name);
  }
  declarations_free(&list);
  return count;
}

/* Whether a style object has the member NAME, and if it is a property its KEY. */
static int style_member(const char *name, char key[128]) {
  property_name(name, key);
  return token_in("cssText length parentRule", name) ||
         known_property(plain_property(key));
}

static ZxValue style_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  ZxValue style = args[0], key = args[1];
  char name[64] = "", property[128];
  double index = key.type == ZX_NUMBER ? key.number : -1;
  if (key.type != ZX_NUMBER) {
    member_name(key, name);
    index = named_index(name);
  }
  if (count == 3) {
    if (!strcmp(name, "cssText")) {
      Declarations list = {0};
      need_own_style(r, style, "set the 'cssText' property on", NULL);
      char *text = zx_to_utf8(r, zx_text(r, args[2]));
      declarations_read(&list, text);
      free(text);
      store_style(r, style, &list);
    } else if (index < 0 && !token_in("length parentRule", name) &&
               style_member(name, property)) {
      char how[128];
      snprintf(how, sizeof how, "set a named property '%s' on", name);
      need_own_style(r, style, how, property);
      write_style(r, style, property, args[2], 0);
    } else if (index < 0) {
      write_own(r, &style.heap->items[2], key, args[2]);
    }
    return zx_void();
  }
  if (index >= 0) {
    size_t length = style_names(r, style, (size_t)index, name);
    return index < (double)length ? zx_utf8(r, name) : zx_void();
  }
  if (!strcmp(name, "length")) {
    return zx_number((double)style_names(r, style, SIZE_MAX, name));
  }
  if (!strcmp(name, "cssText")) {
    Declarations list = {0};
    own_declarations(r, style, &list);
    ZxValue text = declarations_text(r, &list);
    declarations_free(&list);
    return text;
  }
  if (!strcmp(name, "parentRule")) {
    ZxValue owner = list_state(style)[STYLE_NODE];
    return zx_userdata_data(owner, &node_class) ? zx_null() : owner;
  }
  return key.type == ZX_STRING && style_member(name, property)
             ? read_style(r, style, property)
             : zx_void();
}

static ZxValue style_method(ZxRuntime *r, ZxValue style, const char *name,
                            const ZxValue *args, size_t count) {
  static const char *const type = "CSSStyleDeclaration";
  char key[64], text[64];
  if (!strcmp(name, "values")) {
    return zx_list_iterator(r, style, 0, 1);
  }
  need_arguments(r, type, name, count, !strcmp(name, "setProperty") ? 2 : 1);
  if (!strcmp(name, "item")) {
    style_names(r, style, (size_t)fmax(0, collection_index(r, args[0])), key);
    return zx_utf8(r, key);
  }
  member_name(zx_text(r, args[0]), key);
  for (char *c = key; *c && !custom_name(key); c++) {
    *c = (char)tolower((unsigned char)*c);
  }
  if (!strcmp(name, "getPropertyValue")) {
    return read_style(r, style, key);
  }
  if (!strcmp(name, "getPropertyPriority")) {
    Declarations list = {0};
    char value[CSS_VALUE * 2];
    int important = 0;
    own_declarations(r, style, &list);
    const Declaration *own = declaration_named(&list, plain_property(key));
    const Shorthand *shorthand = shorthand_named(plain_property(key));
    if (own) {
      important = own->important;
    } else if (!shorthand ||
               !declared_shorthand(&list, shorthand, value, sizeof value, &important)) {
      important = 0;
    }
    declarations_free(&list);
    return zx_utf8(r, important ? "important" : "");
  }
  if (!strcmp(name, "removeProperty")) {
    need_own_style(r, style, "execute 'removeProperty' on", key);
    /* The universal reset stays a single declaration in the style attribute. */
    ZxValue old = shorthand_named(plain_property(key)) || !strcmp(key, "all")
                      ? zx_utf8(r, "")
                      : read_style(r, style, key);
    write_style(r, style, key, zx_utf8(r, ""), 0);
    return old;
  }
  *text = 0;
  need_own_style(r, style, "execute 'setProperty' on", key);
  if (count > 2 && args[2].type != ZX_VOID && args[2].type != ZX_NULL) {
    member_name(zx_text(r, args[2]), text);
  }
  if ((!*text || !strcasecmp(text, "important")) &&
      known_property(plain_property(key))) {
    write_style(r, style, key, args[1], *text != 0);
  }
  return zx_void();
}

/* The name of a style object's member for a property. */
static void member_of(const char *key, char name[64]) {
  size_t length = 0;
  for (; *key && length < 63; key++) {
    if (*key == '-' && key[1]) {
      name[length++] = (char)toupper((unsigned char)*++key);
    } else {
      name[length++] = *key;
    }
  }
  name[length] = 0;
  if (!strncmp(name, "Webkit", 6)) {
    *name = 'w';
  }
}

static int by_name(const void *a, const void *b) {
  return strcmp(a, b);
}

/* The keys of a style object: its numbers, then every property. */
static ZxValue style_keys(ZxRuntime *r, ZxValue style) {
  enum { SHORTHANDS = sizeof shorthands / sizeof *shorthands };

  static _Thread_local char(*names)[64];
  static _Thread_local size_t known;
  if (!names && !(names = calloc(1024, sizeof *names))) {
    zx_error("out of memory");
  }
  ZxValue keys = zx_array(r, NULL, 0);
  size_t count = style_names(r, style, SIZE_MAX, names[known]);
  for (size_t i = 0; i < count; i++) {
    push(r, keys, zx_text(r, zx_number((double)i)));
  }
  if (!known) {
    for (const char *at = css_initial; *at; at += strcspn(at, ";") + 1) {
      char key[64];
      snprintf(key, sizeof key, "%.*s", (int)strcspn(at, ":"), at);
      member_of(key, names[known++]);
    }
    for (size_t i = 0; i < SHORTHANDS; i++) {
      member_of(shorthands[i].name, names[known++]);
    }
    qsort(names, known, sizeof *names, by_name);
  }
  for (size_t i = 0; i < known; i++) {
    push(r, keys, zx_utf8(r, names[i]));
  }
  own_keys(r, style, keys);
  return keys;
}

static int style_operation(ZxRuntime *r, int operation, const ZxValue *args,
                           size_t count, ZxValue *result) {
  char name[64], key[128];
  if (operation == ZX_OPERATION_OWN_KEYS) {
    *result = style_keys(r, args[0]);
    return 1;
  }
  if (operation == ZX_OPERATION_OWN_PROPERTY && count > 1 && !zx_is_symbol(args[1])) {
    ZxValue pair[] = {args[0], zx_text(r, args[1])};
    member_name(pair[1], name);
    int shown =
        named_index(name) >= 0 ||
        (style_member(name, key) && !token_in("cssText length parentRule", name));
    ZxValue value =
        shown ? style_access(r, args[0].heap->items[0], pair, 2) : zx_void();
    if (value.type == ZX_VOID) {
      return 0;
    }
    *result = property_of(r, value, !zx_truth(list_state(args[0])[STYLE_COMPUTED]), 1);
    return 1;
  }
  if (operation != ZX_OPERATION_HAS || count < 2 || args[1].type != ZX_STRING) {
    return 0;
  }
  member_name(args[1], name);
  double index = named_index(name);
  *result = zx_boolean(
      index >= 0 ? index < (double)style_names(r, args[0], SIZE_MAX, key)
                 : style_member(name, key) || list_member(r, args[0], args[1]) ||
                       zx_has(r,
                              args[0].heap->items[2].type == ZX_OBJECT
                                  ? args[0].heap->items[2]
                                  : zx_object(r, NULL, NULL, 0),
                              args[1]));
  return 1;
}

/* The styles of OWNER, an element or a rule. */
static ZxValue style_object(ZxRuntime *r, ZxValue owner, int computed, ZxValue pseudo) {
  ZxValue state[] = {owner, zx_boolean(computed),
                     pseudo.type == ZX_STRING ? pseudo : zx_utf8(r, "")};
  return zx_userdata(r, &list_classes[STYLE_DECLARATION], NULL,
                     zx_native_closure(r, style_access, state, 3));
}

static ZxValue computed_style(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  need_arguments(r, "Window", "getComputedStyle", count, 1);
  Node *node = zx_userdata_data(args[0], &node_class);
  if (!node || node->html.type != HTML_ELEMENT) {
    failed(r, "TypeError", "Window", "getComputedStyle",
           "parameter 1 is not of type 'Element'.");
  }
  return style_object(r, node->self, 1, count > 1 ? args[1] : zx_void());
}

static ZxValue supports_css(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  need_arguments(r, "CSS", "supports", count, 1);
  char *text = zx_to_utf8(r, zx_text(r, args[0]));
  int fits;
  if (count > 1) {
    char *value = zx_to_utf8(r, zx_text(r, args[1]));
    for (char *c = text; *c && !custom_name(text); c++) {
      *c = (char)tolower((unsigned char)*c);
    }
    fits = !strchr(value, '!') && supports_condition(text, value, NULL);
    free(value);
  } else {
    size_t size = strlen(text) + 3;
    char *whole = malloc(size);
    if (!whole) {
      zx_error("out of memory");
    }
    snprintf(whole, size, "(%s)", text);
    fits = css_supports_matches(text, supports_condition, NULL) ||
           css_supports_matches(whole, supports_condition, NULL);
    free(whole);
  }
  free(text);
  return zx_boolean(fits);
}

/* CSS.escape(text): the text as a name in a selector. */
static ZxValue escape_css(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  need_arguments(r, "CSS", "escape", count, 1);
  ZxValue text = zx_text(r, args[0]);
  const uint16_t *units = text.heap->text;
  size_t length = text.heap->length, size = 0;
  uint16_t *out = malloc((length * 8 + 1) * sizeof *out);
  if (!out) {
    zx_error("out of memory");
  }
  for (size_t i = 0; i < length; i++) {
    unsigned c = units[i];
    int digit = c >= '0' && c <= '9', first = i == 0 || (i == 1 && units[0] == '-');
    if (!c) {
      out[size++] = 0xFFFD;
    } else if (c < 0x20 || c == 0x7F || (digit && first)) {
      char code[8];
      snprintf(code, sizeof code, "\\%x ", c);
      for (const char *p = code; *p; p++) {
        out[size++] = (uint16_t)*p;
      }
    } else {
      int plain = c >= 0x80 || digit || (c | 32) - 'a' < 26 || c == '_' ||
                  (c == '-' && length > 1);
      if (!plain) {
        out[size++] = '\\';
      }
      out[size++] = (uint16_t)c;
    }
  }
  ZxValue result = zx_string(r, out, size);
  free(out);
  return result;
}
