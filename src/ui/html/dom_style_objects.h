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
    double x = 0, y = 0, width = viewport_size(r, shown_root(node), 1),
           height = viewport_size(r, shown_root(node), 0);
    for (Node *p = shown_parent(node); p; p = shown_parent(p)) {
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
      y = shown_root(node)->scroll_y;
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

static void wa_css_update(ZxRuntime *, Node *);
static void wa_transition(ZxRuntime *, Node *, const char *, const char *);
static int animation_style(ZxRuntime *, Node *, const char *, const char *,
                           char[CSS_VALUE]);

/* The value of the property KEY that a computed style shows. */
/* Writes a color as rgb(…) or rgba(…). */
static void color_words(char value[CSS_VALUE]) {
  unsigned rgb, alpha;
  if (!css_color(value, NULL, NULL, &rgb, &alpha)) {
    return;
  }
  if (alpha == 255) {
    snprintf(value, CSS_VALUE, "rgb(%u, %u, %u)", rgb >> 16, rgb >> 8 & 255, rgb & 255);
  } else {
    ascii_snprintf(value, CSS_VALUE, "rgba(%u, %u, %u, %.3g)", rgb >> 16,
                   rgb >> 8 & 255, rgb & 255, opacity_of(alpha));
  }
}

static void computed_text(ZxRuntime *r, Node *node, const char *pseudo, const char *key,
                          char value[CSS_VALUE]) {
  char name[64];
  if (animation_style(r, node, pseudo, key, value)) {
    return;
  }
  physical_name(key, name);
  key = name;
  if (custom_name(key)) {
    if (!custom_value(r, node, key, value, 0)) {
      *value = 0;
    }
    ZxValue known = registered_property(r, node, key);
    if (known.type == ZX_ARRAY &&
        zx_same_value(known.heap->items[0], zx_utf8(r, "<color>"))) {
      color_words(value);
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
  if (token_in("color background-color", key)) {
    color_words(value);
  }
}

/* What a style object holds. */
enum { STYLE_NODE, STYLE_COMPUTED, STYLE_PART, STYLE_INLINE_MAP, STYLE_COMPUTED_MAP };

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
      wa_css_update(r, node);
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
  int changed, paper = !strcmp(key, "size");
  for (char *c = text; paper && *c; c++) {
    *c = (char)tolower((unsigned char)*c);
  }
  if (!text[strspn(text, " \t\r\n\f")]) {
    changed = remove_property(&list, key);
  } else {
    changed = !strchr(text, '!') && declare(&given, key, text, important);
    if (paper && !changed && list_class(list_state(style)[STYLE_NODE]) == PAGE_RULE &&
        !text[strcspn(text, ";{}!")]) {
      declaration_add(&given, key, text, important);
      changed = 1;
    }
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
    Node *node = zx_userdata_data(list_state(style)[STYLE_NODE], &node_class);
    int observe = node && node->style_observed && in_page(node) &&
                  known_property(key) && !shorthand_named(key) &&
                  strncmp(key, "transition", 10) && strncmp(key, "animation", 9);
    char before[CSS_VALUE];
    if (observe) {
      page_open();
      style_value(r, node, key, before);
      page_close();
    }
    store_style(r, style, &list);
    if (observe) {
      wa_transition(r, node, key, before);
    }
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
  return token_in("cssText length parentRule size", name) ||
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
/* Whether VALUE is the style of a rule @position-try. */
static int style_of_position(ZxValue value) {
  return list_class(value) == STYLE_DECLARATION &&
         list_class(list_state(value)[STYLE_NODE]) == POSITION_RULE;
}

static ZxValue style_object(ZxRuntime *r, ZxValue owner, int computed, ZxValue pseudo) {
  ZxValue state[] = {owner, zx_boolean(computed),
                     pseudo.type == ZX_STRING ? pseudo : zx_utf8(r, ""), zx_void(),
                     zx_void()};
  return zx_userdata(r, &list_classes[STYLE_DECLARATION], NULL,
                     zx_native_closure(r, style_access, state, 5));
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
/* CSS.registerProperty({name, syntax, inherits, initialValue}) */
static ZxValue register_property(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  static const char *const type = "CSS", *const method = "registerProperty";
  need_arguments(r, type, method, count, 1);
  ZxValue inherits = init_field(r, args[0], "inherits", zx_void());
  if (inherits.type == ZX_VOID) {
    failed(r, "TypeError", type, method,
           "Failed to read the 'inherits' property from 'PropertyDefinition': Required "
           "member is undefined.");
  }
  ZxValue first = init_field(r, args[0], "initialValue", zx_void()),
          named = init_field(r, args[0], "name", zx_void()),
          syntax = zx_text(r, init_field(r, args[0], "syntax", zx_utf8(r, "*")));
  if (named.type == ZX_VOID) {
    failed(r, "TypeError", type, method,
           "Failed to read the 'name' property from 'PropertyDefinition': Required "
           "member is undefined.");
  }
  ZxValue doc = fn.heap->items[0], all = field(r, doc, "[[properties]]");
  char *name = zx_to_utf8(r, zx_text(r, named)), *kind = zx_to_utf8(r, syntax);
  char *value = first.type == ZX_VOID ? NULL : zx_to_utf8(r, zx_text(r, first));
  const char *why = NULL, *error = "SyntaxError";
  if (!custom_name(name) || strlen(name) < 3) {
    why = "Custom property names must start with '--'.";
  } else if (all.type == ZX_OBJECT && field(r, all, name).type != ZX_VOID) {
    why = "The name provided has already been registered.";
    error = "InvalidModificationError";
  } else if (css_syntax_accepts("", kind) < 0) {
    why = "The syntax provided is not a valid custom property syntax.";
  } else if (!value && strcmp(kind, "*")) {
    why = "An initial value must be provided if the syntax is not '*'";
  } else if (value && css_syntax_accepts(value, kind) != 1) {
    why = "The initial value provided does not parse for the given syntax.";
  }
  if (!why) {
    if (all.type != ZX_OBJECT) {
      all = zx_object(r, NULL, NULL, 0);
      put(r, doc, "[[properties]]", all);
    }
    ZxValue parts[] = {syntax, zx_boolean(zx_truth(inherits)),
                       value ? zx_utf8(r, value) : zx_void()};
    put(r, all, name, zx_array(r, parts, 3));
    properties_registered = 1;
    layout_touched(r);
  }
  free(name);
  free(kind);
  free(value);
  if (why) {
    failed(r, error, type, method, why);
  }
  return zx_void();
}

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

/* CSS Typed OM. Keep the operands as objects: editing a CSSUnitValue must
 * affect subsequent serialization of every expression containing it. */
enum {
  OM_STYLE,
  OM_NUMERIC,
  OM_UNIT,
  OM_MATH,
  OM_SUM,
  OM_PRODUCT,
  OM_MIN,
  OM_MAX,
  OM_NEGATE,
  OM_INVERT,
  OM_CLAMP,
  OM_ARRAY,
  OM_KEYWORD,
  OM_IMAGE,
  OM_VARIABLE,
  OM_UNPARSED,
  OM_COMPONENT,
  OM_TRANSLATE,
  OM_SCALE,
  OM_ROTATE,
  OM_SKEW,
  OM_SKEWX,
  OM_SKEWY,
  OM_PERSPECTIVE,
  OM_MATRIX,
  OM_TRANSFORM,
  OM_READONLY,
  OM_MAP,
  OM_COUNT
};

static const struct {
  const char *name;
  int parent, arity;
} om_classes[] = {{"CSSStyleValue", -1, 0},
                  {"CSSNumericValue", OM_STYLE, 0},
                  {"CSSUnitValue", OM_NUMERIC, 2},
                  {"CSSMathValue", OM_NUMERIC, 0},
                  {"CSSMathSum", OM_MATH, 0},
                  {"CSSMathProduct", OM_MATH, 0},
                  {"CSSMathMin", OM_MATH, 0},
                  {"CSSMathMax", OM_MATH, 0},
                  {"CSSMathNegate", OM_MATH, 1},
                  {"CSSMathInvert", OM_MATH, 1},
                  {"CSSMathClamp", OM_MATH, 3},
                  {"CSSNumericArray", -1, 0},
                  {"CSSKeywordValue", OM_STYLE, 1},
                  {"CSSImageValue", OM_STYLE, 0},
                  {"CSSVariableReferenceValue", -1, 1},
                  {"CSSUnparsedValue", OM_STYLE, 1},
                  {"CSSTransformComponent", -1, 0},
                  {"CSSTranslate", OM_COMPONENT, 2},
                  {"CSSScale", OM_COMPONENT, 2},
                  {"CSSRotate", OM_COMPONENT, 1},
                  {"CSSSkew", OM_COMPONENT, 2},
                  {"CSSSkewX", OM_COMPONENT, 1},
                  {"CSSSkewY", OM_COMPONENT, 1},
                  {"CSSPerspective", OM_COMPONENT, 1},
                  {"CSSMatrixComponent", OM_COMPONENT, 1},
                  {"CSSTransformValue", OM_STYLE, 1},
                  {"StylePropertyMapReadOnly", -1, 0},
                  {"StylePropertyMap", OM_READONLY, 0}};

static const char *const om_ops[] = {"sum",    "product", "min",  "max",
                                     "negate", "invert",  "clamp"};

enum { OM_KIND, OM_VALUE, OM_EXTRA, OM_FLAT, OM_SLOTS };

static _Noreturn void om_error(ZxRuntime *r) {
  dom_exception(r, "TypeError", "Invalid CSS value");
}

static ZxValue *om_find(ZxRuntime *r, ZxValue v) {
  if (v.type != ZX_OBJECT || !v.heap->data) {
    return NULL;
  }
  ZxValue a[] = {v, host_state(r).heap->items[HOST_TYPED_STYLE_KEY]};
  ZxValue s = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), a, 2);
  return s.type == ZX_ARRAY ? s.heap->items : NULL;
}

static int om_kind(ZxRuntime *r, ZxValue v) {
  ZxValue *s = om_find(r, v);
  return s ? (int)s[OM_KIND].number : -1;
}

static ZxValue *om_require(ZxRuntime *r, ZxValue v, int type) {
  ZxValue *s = om_find(r, v);
  for (int k = s ? (int)s[OM_KIND].number : -1; k >= 0; k = om_classes[k].parent) {
    if (k == type) {
      return s;
    }
  }
  om_error(r);
}

static ZxValue om_create(ZxRuntime *r, int kind, ZxValue data, ZxValue extra) {
  const char *name = om_classes[kind].name;
  ZxValue a[] = {zx_number(kind), data, extra, zx_boolean(1)};
  ZxRoots roots = {r->roots, a, OM_SLOTS};
  r->roots = &roots;
  ZxValue proto = class_prototype(r, class_fields(r), name);
  ZxValue obj =
      webidl_instance(r, HOST_TYPED_STYLE_KEY, name, zx_array(r, a, OM_SLOTS), proto);
  r->roots = roots.parent;
  return obj;
}

enum {
  OM_NUMBER,
  OM_LENGTH,
  OM_ANGLE,
  OM_TIME,
  OM_FREQUENCY,
  OM_RESOLUTION,
  OM_FLEX,
  OM_PERCENT,
  OM_DIMS
};

static const char *const om_dims[] = {"number",    "length",     "angle", "time",
                                      "frequency", "resolution", "flex",  "percent"};

/* A zero factor means the unit needs layout context to convert. */
static const struct {
  const char *name;
  int dim;
  double factor;
} om_units[] = {
    {"number", OM_NUMBER, 1},
    {"px", OM_LENGTH, 1},
    {"deg", OM_ANGLE, 1},
    {"s", OM_TIME, 1},
    {"hz", OM_FREQUENCY, 1},
    {"dppx", OM_RESOLUTION, 1},
    {"fr", OM_FLEX, 1},
    {"percent", OM_PERCENT, 1},
    {"cm", OM_LENGTH, 96 / 2.54},
    {"mm", OM_LENGTH, 96 / 25.4},
    {"q", OM_LENGTH, 96 / 101.6},
    {"in", OM_LENGTH, 96},
    {"pt", OM_LENGTH, 96 / 72.0},
    {"pc", OM_LENGTH, 16},
    {"grad", OM_ANGLE, 0.9},
    {"turn", OM_ANGLE, 360},
    {"rad", OM_ANGLE, 57.29577951308232},
    {"ms", OM_TIME, 0.001},
    {"khz", OM_FREQUENCY, 1000},
    {"dpi", OM_RESOLUTION, 1. / 96},
    {"dpcm", OM_RESOLUTION, 2.54 / 96},
    {"x", OM_RESOLUTION, 1},
    {"cap", OM_LENGTH, 0},
    {"ch", OM_LENGTH, 0},
    {"em", OM_LENGTH, 0},
    {"ex", OM_LENGTH, 0},
    {"ic", OM_LENGTH, 0},
    {"lh", OM_LENGTH, 0},
    {"rcap", OM_LENGTH, 0},
    {"rch", OM_LENGTH, 0},
    {"rem", OM_LENGTH, 0},
    {"rex", OM_LENGTH, 0},
    {"ric", OM_LENGTH, 0},
    {"rlh", OM_LENGTH, 0},
    {"vw", OM_LENGTH, 0},
    {"vh", OM_LENGTH, 0},
    {"vi", OM_LENGTH, 0},
    {"vb", OM_LENGTH, 0},
    {"vmin", OM_LENGTH, 0},
    {"vmax", OM_LENGTH, 0},
    {"svw", OM_LENGTH, 0},
    {"svh", OM_LENGTH, 0},
    {"svi", OM_LENGTH, 0},
    {"svb", OM_LENGTH, 0},
    {"svmin", OM_LENGTH, 0},
    {"svmax", OM_LENGTH, 0},
    {"lvw", OM_LENGTH, 0},
    {"lvh", OM_LENGTH, 0},
    {"lvi", OM_LENGTH, 0},
    {"lvb", OM_LENGTH, 0},
    {"lvmin", OM_LENGTH, 0},
    {"lvmax", OM_LENGTH, 0},
    {"dvw", OM_LENGTH, 0},
    {"dvh", OM_LENGTH, 0},
    {"dvi", OM_LENGTH, 0},
    {"dvb", OM_LENGTH, 0},
    {"dvmin", OM_LENGTH, 0},
    {"dvmax", OM_LENGTH, 0},
    {"cqw", OM_LENGTH, 0},
    {"cqh", OM_LENGTH, 0},
    {"cqi", OM_LENGTH, 0},
    {"cqb", OM_LENGTH, 0},
    {"cqmin", OM_LENGTH, 0},
    {"cqmax", OM_LENGTH, 0},
};

#define OM_UNITS (sizeof om_units / sizeof *om_units)

static int om_lookup(const char *name) {
  if (!strcmp(name, "%")) {
    return OM_PERCENT;
  }
  for (size_t i = 0; i < OM_UNITS; i++) {
    if (!strcasecmp(name, om_units[i].name)) {
      return (int)i;
    }
  }
  return -1;
}

static int om_unit_id(ZxRuntime *r, ZxValue text) {
  char name[64];
  member_name(zx_text(r, text), name);
  int id = om_lookup(name);
  if (id < 0) {
    om_error(r);
  }
  return id;
}

static double om_double(ZxRuntime *r, ZxValue v) {
  double d = webidl_number(r, v).number;
  if (!isfinite(d)) {
    om_error(r);
  }
  return d;
}

static ZxValue om_unit(ZxRuntime *r, double d, int unit) {
  return om_create(r, OM_UNIT, zx_number(d), zx_number(unit));
}

static ZxValue om_factory(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  if (args[1].heap->length < 2) {
    om_error(r);
  }
  return om_unit(r, om_double(r, args[1].heap->items[1]), (int)args[0].number);
}

static ZxValue om_numeric(ZxRuntime *r, ZxValue v) {
  if (om_find(r, v)) {
    om_require(r, v, OM_NUMERIC);
    return v;
  }
  return om_unit(r, om_double(r, v), OM_NUMBER);
}

static int om_compatible(int a, int b) {
  return a == b || (om_units[a].dim == om_units[b].dim && om_units[a].factor &&
                    om_units[b].factor);
}

static double om_convert(ZxRuntime *r, ZxValue v, int to) {
  ZxValue *s = om_require(r, v, OM_UNIT);
  int from = (int)s[OM_EXTRA].number;
  if (!om_compatible(from, to)) {
    om_error(r);
  }
  return from == to ? s[OM_VALUE].number
                    : s[OM_VALUE].number * om_units[from].factor / om_units[to].factor;
}

/* Array-like Web IDL interfaces expose a live indexed sequence. */
static ZxValue om_index(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  ZxValue *a = args[1].heap->items;
  ZxValue *s = om_find(r, a[0]);
  if (!s || (s[OM_KIND].number != OM_ARRAY && s[OM_KIND].number != OM_TRANSFORM &&
             s[OM_KIND].number != OM_UNPARSED)) {
    om_error(r);
  }
  ZxValue list = s[OM_VALUE];
  size_t i = (size_t)args[0].number;
  if (i >= list.heap->length) {
    return zx_void();
  }
  if (args[1].heap->length > 1) {
    if (s[OM_KIND].number == OM_TRANSFORM) {
      om_require(r, a[1], OM_COMPONENT);
      list.heap->items[i] = a[1];
    } else if (s[OM_KIND].number == OM_UNPARSED) {
      list.heap->items[i] = om_kind(r, a[1]) == OM_VARIABLE ? a[1] : zx_text(r, a[1]);
    }
  }
  return list.heap->items[i];
}

static void om_accessor(ZxRuntime *r, ZxValue obj, const char *name, ZxNative entry,
                        int id, int write) {
  ZxValue d = zx_object(r, NULL, NULL, 0);
  char label[64];
  snprintf(label, sizeof label, "get %s", name);
  put(r, d, "get", receiver_function(r, entry, zx_number(id), label, 0));
  if (write) {
    label[0] = 's';
    put(r, d, "set", receiver_function(r, entry, zx_number(id), label, 1));
  }
  put(r, d, "configurable", zx_boolean(1));
  put(r, d, "enumerable", zx_boolean(1));
  define_with(r, obj, zx_utf8(r, name), d);
}

static ZxValue om_list(ZxRuntime *r, int kind, ZxValue list) {
  ZxValue obj = om_create(r, kind, list, zx_void());
  ZxRoots roots = {r->roots, &obj, 1};
  r->roots = &roots;
  define_hidden(r, obj, "length", zx_number(list.heap->length), 0);
  for (size_t i = 0; i < list.heap->length; i++) {
    char key[32];
    snprintf(key, sizeof key, "%zu", i);
    om_accessor(r, obj, key, om_index, (int)i, 1);
  }
  r->roots = roots.parent;
  return obj;
}

typedef struct {
  int powers[OM_DIMS], hint;
} OmType;

static void om_hint(OmType *type, int dim) {
  type->powers[dim] += type->powers[OM_PERCENT];
  type->powers[OM_PERCENT] = 0;
  type->hint = dim;
}

static OmType om_type(ZxRuntime *r, ZxValue v) {
  ZxValue *s = om_require(r, v, OM_NUMERIC);
  int kind = (int)s[OM_KIND].number;
  OmType result = {0};
  if (kind == OM_UNIT) {
    int dim = om_units[(int)s[OM_EXTRA].number].dim;
    if (dim) {
      result.powers[dim] = 1;
    }
    return result;
  }
  ZxValue list = s[OM_VALUE];
  for (size_t i = 0; i < list.heap->length; i++) {
    OmType term = om_type(r, list.heap->items[i]);
    if (kind == OM_INVERT || kind == OM_PRODUCT) {
      for (int j = 1; j < OM_DIMS; j++) {
        result.powers[j] += term.powers[j] * (kind == OM_INVERT ? -1 : 1);
      }
      if (term.hint) {
        result.hint = term.hint;
      }
    } else if (!i) {
      result = term;
    } else if (memcmp(result.powers, term.powers, sizeof result.powers)) {
      int hint = result.hint ? result.hint : term.hint;
      if (!hint && result.powers[OM_PERCENT] != term.powers[OM_PERCENT]) {
        for (int j = 1; j < OM_PERCENT; j++) {
          if (result.powers[j] != term.powers[j]) {
            hint = j;
            break;
          }
        }
      }
      if (hint) {
        om_hint(&result, hint);
        om_hint(&term, hint);
      }
      if (memcmp(result.powers, term.powers, sizeof result.powers)) {
        om_error(r);
      }
    }
  }
  return result;
}

static ZxValue om_math(ZxRuntime *r, int kind, ZxValue list) {
  if (!list.heap->length) {
    throw_dom_exception(r, "SyntaxError", "Expected at least one operand");
  }
  ZxValue obj = om_create(r, kind, list, zx_void());
  ZxRoots roots = {r->roots, &obj, 1};
  r->roots = &roots;
  om_type(r, obj);
  if (kind <= OM_MAX) {
    om_find(r, obj)[OM_EXTRA] = om_list(r, OM_ARRAY, list);
  }
  r->roots = roots.parent;
  return obj;
}

/* Fold compatible operands without changing the caller's values. Parsing
 * can canonicalize absolute units, while arithmetic preserves their spelling. */
static ZxValue om_reduce(ZxRuntime *r, int kind, ZxValue list, int canonical) {
  int unit = -1;
  double value = 0, lower = 0;
  for (size_t i = 0; i < list.heap->length; i++) {
    ZxValue v = list.heap->items[i], *s = om_require(r, v, OM_NUMERIC);
    if (s[OM_KIND].number != OM_UNIT) {
      return om_math(r, kind, list);
    }
    int u = (int)s[OM_EXTRA].number;
    double x = s[OM_VALUE].number;
    if (canonical && om_units[u].factor) {
      x *= om_units[u].factor;
      u = om_units[u].dim;
    }
    if (!i) {
      unit = u;
      lower = value = x;
      continue;
    }
    if (kind == OM_PRODUCT) {
      if (unit && u) {
        return om_math(r, kind, list);
      }
      if (u) {
        unit = u;
      }
      value *= x;
    } else if (u != unit) {
      if (canonical && om_units[u].dim != om_units[unit].dim && unit != OM_PERCENT &&
          u != OM_PERCENT) {
        throw_dom_exception(r, "SyntaxError", "Incompatible CSS dimensions");
      }
      return om_math(r, kind, list);
    } else if (kind == OM_CLAMP) {
      value = i == 1 ? x : fmax(lower, fmin(value, x));
    } else if (kind == OM_MIN) {
      value = fmin(value, x);
    } else if (kind == OM_MAX) {
      value = fmax(value, x);
    } else {
      value += x;
    }
  }
  if (unit < 0) {
    om_error(r);
  }
  return om_unit(r, value, unit);
}

static ZxValue om_unary(ZxRuntime *r, int kind, ZxValue v) {
  ZxValue *s = om_require(r, v, OM_NUMERIC);
  if (s[OM_KIND].number == OM_UNIT) {
    double n = s[OM_VALUE].number;
    int unit = (int)s[OM_EXTRA].number;
    if (kind == OM_NEGATE) {
      return om_unit(r, -n, unit);
    }
    if (unit == OM_NUMBER) {
      if (!n) {
        dom_exception(r, "RangeError", "Division by zero");
      }
      return om_unit(r, 1 / n, unit);
    }
  }
  if (s[OM_KIND].number == kind) {
    return s[OM_VALUE].heap->items[0];
  }
  return om_math(r, kind, zx_array(r, &v, 1));
}

static int om_equal(ZxRuntime *r, ZxValue a, ZxValue b) {
  ZxValue *x = om_require(r, a, OM_NUMERIC), *y = om_require(r, b, OM_NUMERIC);
  if (x[OM_KIND].number != y[OM_KIND].number) {
    return 0;
  }
  if (x[OM_KIND].number == OM_UNIT) {
    return x[OM_EXTRA].number == y[OM_EXTRA].number &&
           x[OM_VALUE].number == y[OM_VALUE].number;
  }
  ZxValue l = x[OM_VALUE], m = y[OM_VALUE];
  if (l.heap->length != m.heap->length) {
    return 0;
  }
  for (size_t i = 0; i < l.heap->length; i++) {
    if (!om_equal(r, l.heap->items[i], m.heap->items[i])) {
      return 0;
    }
  }
  return 1;
}

static void om_accumulate(ZxRuntime *r, ZxValue v, double totals[], int seen[],
                          double scale) {
  ZxValue *s = om_require(r, v, OM_NUMERIC);
  int k = (int)s[OM_KIND].number;
  if (k == OM_UNIT) {
    int u = (int)s[OM_EXTRA].number;
    if (om_units[u].factor) {
      scale *= om_units[u].factor;
      u = om_units[u].dim;
    }
    seen[u] = 1;
    totals[u] += s[OM_VALUE].number * scale;
    return;
  }
  ZxValue a = s[OM_VALUE];
  if (k == OM_NEGATE || k == OM_SUM) {
    for (size_t i = 0; i < a.heap->length; i++) {
      om_accumulate(r, a.heap->items[i], totals, seen, k == OM_SUM ? scale : -scale);
    }
    return;
  }
  if (k == OM_PRODUCT || k == OM_INVERT) {
    /* Cancel reciprocal units after reducing absolute units to their base.
     * A sum can represent a scalar or one remaining first-power unit. */
    int powers[OM_UNITS] = {0}, unit = OM_NUMBER;
    ZxValue term = zx_void();
    for (size_t i = 0; i < a.heap->length; i++) {
      ZxValue operand = a.heap->items[i];
      ZxValue *p = om_require(r, operand, OM_NUMERIC);
      int inverse = k == OM_INVERT;
      if (p[OM_KIND].number == OM_INVERT) {
        inverse = !inverse;
        p = om_require(r, p[OM_VALUE].heap->items[0], OM_NUMERIC);
      }
      if (p[OM_KIND].number != OM_UNIT) {
        if (inverse || term.type != ZX_VOID) {
          om_error(r);
        }
        term = operand;
        continue;
      }
      int u = (int)p[OM_EXTRA].number;
      double x = p[OM_VALUE].number;
      if (om_units[u].factor) {
        x *= om_units[u].factor;
        u = om_units[u].dim;
      }
      scale = inverse ? scale / x : scale * x;
      if (u) {
        powers[u] += inverse ? -1 : 1;
      }
    }
    for (size_t u = 1; u < OM_UNITS; u++) {
      if (!powers[u]) {
        continue;
      }
      if (powers[u] != 1 || unit || term.type != ZX_VOID) {
        om_error(r);
      }
      unit = (int)u;
    }
    if (term.type != ZX_VOID) {
      om_accumulate(r, term, totals, seen, scale);
    } else {
      seen[unit] = 1;
      totals[unit] += scale;
    }
    return;
  }
  om_error(r);
}

static ZxValue om_sum_in(ZxRuntime *r, ZxValue v, const ZxValue *units, size_t n,
                         int single) {
  double totals[OM_UNITS] = {0};
  int seen[OM_UNITS] = {0};
  om_accumulate(r, v, totals, seen, 1);
  ZxValue out = zx_array(r, NULL, 0);
  ZxRoots roots = {r->roots, &out, 1};
  r->roots = &roots;
  /* Without a requested order, emit canonical units in lexical order. */
  int order[OM_UNITS];
  size_t length = 0;
  if (!n) {
    for (size_t i = 0; i < OM_UNITS; i++) {
      if (!seen[i]) {
        continue;
      }
      size_t j = length++;
      while (j && strcmp(om_units[order[j - 1]].name, om_units[i].name) > 0) {
        order[j] = order[j - 1];
        j--;
      }
      order[j] = (int)i;
    }
  }
  for (size_t i = 0; i < (n ? n : length); i++) {
    int to = n ? om_unit_id(r, units[i]) : order[i];
    double value = 0;
    for (size_t j = 0; j < OM_UNITS; j++) {
      if (seen[j] && om_compatible((int)j, to)) {
        value += totals[j] *
                 (j == (size_t)to ? 1 : om_units[j].factor / om_units[to].factor);
        seen[j] = 0;
      }
    }
    push(r, out, om_unit(r, value, to));
  }
  for (size_t i = 0; i < OM_UNITS; i++) {
    if (seen[i]) {
      om_error(r);
    }
  }
  ZxValue result = single ? out.heap->items[0] : om_math(r, OM_SUM, out);
  r->roots = roots.parent;
  return result;
}

static ZxValue om_arithmetic(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  (void)count;
  const ZxValue *a = args[1].heap->items;
  size_t n = args[1].heap->length - 1;
  ZxValue self = *a++;
  om_require(r, self, OM_NUMERIC);
  char op[64];
  member_name(args[0], op);
  if (!strcmp(op, "type")) {
    OmType type = om_type(r, self);
    ZxValue out = zx_object(r, NULL, NULL, 0);
    for (int i = 1; i < OM_DIMS; i++) {
      if (type.powers[i]) {
        put(r, out, om_dims[i], zx_number(type.powers[i]));
      }
    }
    if (type.hint) {
      put(r, out, "percentHint", zx_utf8(r, om_dims[type.hint]));
    }
    return out;
  }
  if (!strcmp(op, "to")) {
    if (!n) {
      om_error(r);
    }
    return om_sum_in(r, self, a, 1, 1);
  }
  if (!strcmp(op, "toSum")) {
    return om_sum_in(r, self, a, n, 0);
  }
  if (!strcmp(op, "equals")) {
    int same = 1;
    for (size_t i = 0; i < n; i++) {
      same &= om_equal(r, self, om_numeric(r, a[i]));
    }
    return zx_boolean(same);
  }
  int kind = token_in("mul div", op) ? OM_PRODUCT
             : !strcmp(op, "min")    ? OM_MIN
             : !strcmp(op, "max")    ? OM_MAX
                                     : OM_SUM;
  ZxValue list = zx_array(r, NULL, 0);
  ZxRoots roots = {r->roots, &list, 1};
  r->roots = &roots;
  if (om_kind(r, self) == kind) {
    ZxValue terms = om_find(r, self)[OM_VALUE];
    for (size_t j = 0; j < terms.heap->length; j++) {
      push(r, list, terms.heap->items[j]);
    }
  } else {
    push(r, list, self);
  }
  for (size_t i = 0; i < n; i++) {
    ZxValue v = om_numeric(r, a[i]);
    if (!strcmp(op, "sub")) {
      v = om_unary(r, OM_NEGATE, v);
    }
    if (!strcmp(op, "div")) {
      v = om_unary(r, OM_INVERT, v);
    }
    push(r, list, v);
  }
  ZxValue result = om_reduce(r, kind, list, 0);
  r->roots = roots.parent;
  return result;
}

/* Recursive descent over CSS math functions and their sum/product grammar. */
static const char *om_space(const char *p) {
  return p + strspn(p, " \t\r\n\f");
}

static _Noreturn void om_syntax(ZxRuntime *r) {
  throw_dom_exception(r, "SyntaxError", "Invalid CSS numeric expression");
}

static ZxValue om_expression(ZxRuntime *, const char **, int, int);

static ZxValue om_atom(ZxRuntime *r, const char **at, int depth) {
  if (depth > 64) {
    om_syntax(r);
  }
  const char *p = om_space(*at);
  char *end;
  if (isdigit((unsigned char)*p) || *p == '.' || *p == '+' || *p == '-') {
    double x = strtod(p, &end);
    if (end == p || !isfinite(x) || end[-1] == '.' ||
        strspn(p, "0123456789.eE+-") < (size_t)(end - p)) {
      om_syntax(r);
    }
    size_t n = strspn(end, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz%");
    char name[32];
    if (n >= sizeof name) {
      om_syntax(r);
    }
    memcpy(name, end, n);
    name[n] = 0;
    int unit = n ? om_lookup(name) : OM_NUMBER;
    if (unit < 0 ||
        (n && (unit == OM_NUMBER || (unit == OM_PERCENT && *name != '%')))) {
      om_syntax(r);
    }
    *at = end + n;
    return om_unit(r, x, unit);
  }
  int kind = 0;
  if (!strncasecmp(p, "calc(", 5)) {
    p += 5;
  } else if (!strncasecmp(p, "min(", 4)) {
    kind = OM_MIN;
    p += 4;
  } else if (!strncasecmp(p, "max(", 4)) {
    kind = OM_MAX;
    p += 4;
  } else if (!strncasecmp(p, "clamp(", 6)) {
    kind = OM_CLAMP;
    p += 6;
  } else if (depth && *p == '(') {
    p++;
  } else {
    om_syntax(r);
  }
  ZxValue list = zx_array(r, NULL, 0);
  ZxRoots roots = {r->roots, &list, 1};
  r->roots = &roots;
  for (;;) {
    push(r, list, om_expression(r, &p, 0, depth + 1));
    p = om_space(p);
    if (!kind || *p != ',') {
      break;
    }
    p++;
  }
  if (*p != ')' || (kind == OM_CLAMP && list.heap->length != 3)) {
    om_syntax(r);
  }
  *at = p + 1;
  ZxValue out = kind ? om_reduce(r, kind, list, 1) : list.heap->items[0];
  if (!kind && om_kind(r, out) == OM_UNIT) {
    out = om_math(r, OM_SUM, list);
  }
  r->roots = roots.parent;
  return out;
}

static ZxValue om_expression(ZxRuntime *r, const char **at, int product, int depth) {
  ZxValue list = zx_array(r, NULL, 0);
  ZxRoots roots = {r->roots, &list, 1};
  r->roots = &roots;
  char op = 0;
  for (;;) {
    ZxValue v = product ? om_atom(r, at, depth) : om_expression(r, at, 1, depth);
    if (op == '-') {
      ZxValue *first = om_find(r, list.heap->items[0]), *next = om_find(r, v);
      int fold = first[OM_KIND].number == OM_UNIT && next[OM_KIND].number == OM_UNIT &&
                 om_compatible((int)first[OM_EXTRA].number, (int)next[OM_EXTRA].number);
      v = fold ? om_unary(r, OM_NEGATE, v) : om_math(r, OM_NEGATE, zx_array(r, &v, 1));
    } else if (op == '/') {
      v = om_unary(r, OM_INVERT, v);
    }
    push(r, list, v);
    const char *p = om_space(*at);
    op = *p;
    if (!op || !strchr(product ? "*/" : "+-", op)) {
      break;
    }
    if (!product && (p == *at || !isspace((unsigned char)p[1]))) {
      om_syntax(r);
    }
    *at = p + 1;
  }
  ZxValue v = list.heap->length == 1
                  ? list.heap->items[0]
                  : om_reduce(r, product ? OM_PRODUCT : OM_SUM, list, 1);
  r->roots = roots.parent;
  return v;
}

static void om_text(ZxRuntime *r, ZxValue value, char buf[CSS_VALUE]) {
  ZxValue text = zx_text(r, value);
  for (size_t i = 0; i < text.heap->length; i++) {
    if (!text.heap->text[i]) {
      om_error(r);
    }
  }
  char *str = zx_to_utf8(r, text);
  size_t n = strlen(str);
  if (n < CSS_VALUE) {
    memcpy(buf, str, n + 1);
  }
  free(str);
  if (n >= CSS_VALUE) {
    om_error(r);
  }
}

static ZxValue om_parse_number(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)fn;
  (void)count;
  if (args[1].heap->length < 2) {
    om_error(r);
  }
  char buf[CSS_VALUE];
  om_text(r, args[1].heap->items[1], buf);
  const char *p = buf;
  ZxValue value = om_atom(r, &p, 0);
  if (*om_space(p)) {
    om_syntax(r);
  }
  return value;
}
