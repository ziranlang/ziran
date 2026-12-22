/* A document may be inspected without a display, and multiple documents may
 * have different style sheets. Keep the cascade local to the live tree. */
#include "../css/internal.h"
#include "../css/color.h"
#include "../css/font.h"
#include "../css/supports.h"
#include "../css/syntax.h"
#include <limits.h>
#include "dom_frameset.h"
#include "dom_computed.h"

static double viewport_size(ZxRuntime *r, Node *doc, int horizontal) {
  if (doc->frame.type == ZX_USERDATA) {
    Node *frame = unwrap(doc->frame);
    if (element_in(frame, "frame") && element_in(parent(frame), "frameset")) {
      return frameset_size(r, frame, horizontal);
    }
    return fmax(
        0, number_attr(frame, horizontal ? "width" : "height", horizontal ? 300 : 150));
  }
  if (r->viewport) {
    ZxValue size = field(r, r->viewport(r), horizontal ? "width" : "height");
    if (size.type == ZX_NUMBER) {
      return size.number;
    }
  }
  /* The initial viewport of the display-independent CSS engine. */
  return horizontal ? 1000 : 760;
}

static int media_matches(ZxRuntime *r, Node *doc, const char *media) {
  return !media || !*media ||
         css_media_matches(media, (int)fmin(INT_MAX, viewport_size(r, doc, 1)),
                           (int)fmin(INT_MAX, viewport_size(r, doc, 0)));
}

typedef struct {
  CssDeclaration declaration;
  int specificity;
} Cascaded;

/* Expand shorthands before comparing priority and specificity. The CSS-wide
 * reset excludes custom properties and the two bidirectional controls. */
static int declaration_for(CssDeclaration *entry, const char *key, int computed) {
  if (!strcasecmp(entry->name, key)) {
    return 1;
  }
  if (computed && !strcasecmp(entry->name, "all") && strncmp(key, "--", 2) &&
      strcmp(key, "direction") && strcmp(key, "unicode-bidi")) {
    return css_property_grammar("all", entry->value);
  }
  if (!strcasecmp(entry->name, "timeline-trigger") &&
      !strcmp(key, "timeline-trigger-name")) {
    char names[sizeof entry->value];
    ComputedText out = {names, sizeof names, 0};
    size_t at = 0, length;
    int first = 1;
    while ((length = computed_token(entry->value, &at))) {
      if (entry->value[at] == ',') {
        first = 1;
      } else if (first) {
        if (out.length) {
          computed_put(&out, ", ");
        }
        computed_append(&out, entry->value + at, length);
        first = 0;
      }
      at += length;
    }
    if (out.length) {
      strcpy(entry->value, names);
      return 1;
    }
  }
  return 0;
}

static void choose_declaration(Cascaded *winner, const char *key, const char *text,
                               int specificity, int computed) {
  CssDeclaration entry;
  while (text && css_declaration(&text, &entry)) {
    if (declaration_for(&entry, key, computed) &&
        (entry.important > winner->declaration.important ||
         (entry.important == winner->declaration.important &&
          specificity >= winner->specificity))) {
      winner->declaration = entry;
      winner->specificity = specificity;
    }
  }
}

static void sheet_rules(Cascaded *winner, const CssNode *target, const char *key,
                        char *css) {
  const char *cursor = css;
  char *selector = css, *body = NULL;
  CssLexeme token;
  unsigned depth = 0;
  while (*cursor) {
    css_token_next(&cursor, &token);
    if (token.kind == '{' && !depth++) {
      *(char *)token.start = 0;
      body = (char *)cursor;
    } else if (token.kind == '}' && depth && !--depth) {
      *(char *)token.start = 0;
      int score = 0;
      if (css_match(trim(selector), target, &score)) {
        choose_declaration(winner, key, body, score, 1);
      }
      selector = (char *)cursor;
    } else if (!depth && token.kind == ';') {
      selector = (char *)cursor;
    }
  }
}

static void author_style(ZxRuntime *r, Node *node, const char *pseudo, const char *key,
                         char out[512]) {
  Cascaded winner = {0};
  Node *root = tree_root(node);
  for (Node *n = first(root); n; n = following(root, n)) {
    if ((!element_in(n, "style") && n->linked_css.type != ZX_STRING) ||
        n->sheet_disabled || !media_matches(r, root, attribute(n, "media"))) {
      continue;
    }
    const char *type = attribute(n, "type");
    if (type && *type && strcasecmp(type, "text/css")) {
      continue;
    }
    CssNode target = {.tag = node->html.name,
                      .id = attribute(node, "id"),
                      .classes = attribute(node, "class"),
                      .pseudo_element = pseudo};
    for (const HtmlAttribute *a = node->html.attributes; a; a = a->next) {
      target.attribute_count++;
    }
    CssAttribute *attrs = calloc(target.attribute_count, sizeof *attrs);
    if (target.attribute_count && !attrs) {
      zx_error("out of memory");
    }
    size_t i = 0;
    for (const HtmlAttribute *a = node->html.attributes; a; a = a->next) {
      attrs[i++] = (CssAttribute){a->name, a->value};
    }
    target.attributes = attrs;
    char *css = zx_to_utf8(r, n->linked_css.type == ZX_STRING ? n->linked_css
                                                              : text_content(r, n));
    sheet_rules(&winner, &target, key, css);
    free(css);
    free(attrs);
  }
  if (!pseudo) {
    choose_declaration(&winner, key, attribute(node, "style"), INT_MAX, 1);
  }
  strcpy(out, winner.declaration.value);
}

static const char *default_display(Node *node) {
  if (attribute(node, "hidden") ||
      (attribute(node, "popover") && !node->popover_open) ||
      element_in(node, "head title meta link base style script template area datalist "
                       "param source track noembed noframes noscript") ||
      (element_in(node, "audio") && !attribute(node, "controls")) ||
      (element_in(node, "input") && !strcmp(input_type(node), "hidden")) ||
      (element_in(node, "dialog") && !attribute(node, "open"))) {
    return "none";
  }
  if (element_in(
          node,
          "html body main address article aside blockquote center dd details dialog "
          "dir div dl dt fieldset figcaption figure footer form h1 h2 h3 h4 h5 h6 "
          "header hgroup hr listing menu nav ol p pre search section ul xmp")) {
    return "block";
  }
  if (element_in(node, "summary li")) {
    return "list-item";
  }
  if (element_in(node, "button input meter progress select textarea marquee")) {
    return "inline-block";
  }
  if (element_in(node, "table")) {
    return "table";
  }
  if (element_in(node, "thead")) {
    return "table-header-group";
  }
  if (element_in(node, "tfoot")) {
    return "table-footer-group";
  }
  if (element_in(node, "tbody")) {
    return "table-row-group";
  }
  if (element_in(node, "tr")) {
    return "table-row";
  }
  if (element_in(node, "td th")) {
    return "table-cell";
  }
  if (element_in(node, "caption")) {
    return "table-caption";
  }
  return "inline";
}

static const char *direction_of(ZxRuntime *r, Node *node) {
  for (Node *p = node; p && p->html.type == HTML_ELEMENT; p = parent(p)) {
    const char *dir = attribute(p, "dir");
    if (dir && !strcasecmp(dir, "rtl")) {
      return "rtl";
    }
    if (dir && !strcasecmp(dir, "ltr")) {
      return "ltr";
    }
    if ((dir && !strcasecmp(dir, "auto")) || element_in(p, "bdi")) {
      ZxValue text =
          element_in(p, "input textarea") ? control_value(r, p) : text_content(r, p);
      for (size_t i = 0; i < text.heap->length; i++) {
        unsigned c = text.heap->text[i];
        if ((c >= 0x5d0 && c <= 0x5f4) || (c >= 0x620 && c <= 0x64a) ||
            (c >= 0x671 && c <= 0x6d5)) {
          return "rtl";
        }
        if ((c < 128 && isalpha(c)) || (c >= 0xc0 && c < 0x590) ||
            (c >= 0x900 && c < 0x2000) || (c >= 0x3040 && c <= 0x9fff)) {
          return "ltr";
        }
      }
    }
  }
  return "ltr";
}

/* Resolve explicit sizes, percentage containing blocks, replaced elements
 * and intrinsic form controls without creating a graphical host. */
static double element_size(ZxRuntime *r, Node *node, int horizontal, int depth) {
  if (depth > 128) {
    zx_error("CSS sizing nesting limit exceeded");
  }
  Node *root = tree_root(node);
  if (node == root || element_in(node, "html") ||
      zx_userdata_data(root->fullscreen, &node_class) == node) {
    return viewport_size(r, root, horizontal);
  }
  const char *key = horizontal ? "width" : "height";
  char value[512];
  author_style(r, node, NULL, key, value);
  const char *raw =
      *value ? value
      : element_in(node, "img video iframe object embed canvas table td th input")
          ? attribute(node, key)
          : NULL;
  if (raw && *raw) {
    char *unit;
    double size = ascii_strtod(raw, &unit);
    if (unit != raw && isfinite(size) && size >= 0) {
      if (!*unit || !strcasecmp(unit, "px")) {
        return size;
      }
      if (!strcmp(unit, "%")) {
        return element_size(r, parent(node), horizontal, depth + 1) * size / 100;
      }
      if (!strcasecmp(unit, "vw") || !strcasecmp(unit, "vh")) {
        return viewport_size(r, root, tolower(unit[1]) == 'w') * size / 100;
      }
      if (!strcasecmp(unit, "em") || !strcasecmp(unit, "rem")) {
        return size * 16;
      }
    }
  }
  if (element_in(node, "canvas video iframe")) {
    return horizontal ? 300 : 150;
  }
  if (element_in(node, "input textarea select button")) {
    const char *type = element_in(node, "input") ? input_type(node) : "";
    if (token_in("checkbox radio", type)) {
      return 13;
    }
    if (!horizontal) {
      return element_in(node, "textarea")
                 ? 16 * fmax(1, number_attr(node, "rows", 2)) + 4
                 : 22;
    }
    if (element_in(node, "button") || token_in("button submit reset", type)) {
      ZxValue label = *type ? control_value(r, node) : collapsed_text(r, node);
      return 16 + 8 * label.heap->length;
    }
    return 8 * fmax(1, number_attr(node, element_in(node, "textarea") ? "cols" : "size",
                                   20)) +
           6;
  }
  if (horizontal && element_in(node, "td th")) {
    Node *table = ancestor(node, "table");
    double start = 0, span = fmax(1, number_attr(node, "colspan", 1)), width = 0;
    for (Node *p = node->previous; p; p = p->previous) {
      if (element_in(p, "td th")) {
        start += fmax(1, number_attr(p, "colspan", 1));
      }
    }
    if (table) {
      ZxValue rows = collect(r, table, ROWS, NULL);
      for (size_t i = 0; i < rows.heap->length; i++) {
        double col = 0, total = 0;
        for (Node *cell = first(unwrap(rows.heap->items[i])); cell; cell = next(cell)) {
          if (!element_in(cell, "td th")) {
            continue;
          }
          double end = col + fmax(1, number_attr(cell, "colspan", 1));
          if (col >= start && end <= start + span) {
            author_style(r, cell, NULL, "width", value);
            char *unit;
            double pixels = ascii_strtod(value, &unit);
            if (!strcmp(unit, "px") && pixels > 0 && isfinite(pixels)) {
              total += pixels;
            }
          }
          col = end;
        }
        width = fmax(width, total);
      }
    }
    return width;
  }
  if (horizontal && !strcmp(default_display(node), "block")) {
    return element_size(r, parent(node), 1, depth + 1);
  }
  return 0;
}

static int computed_mentions(const char *text, const char *word) {
  for (size_t length = strlen(word); *text; text++) {
    if (!strncasecmp(text, word, length)) {
      return 1;
    }
  }
  return 0;
}

static double computed_font_size(ZxRuntime *r, Node *node, const char *pseudo) {
  char size[512];
  for (Node *p = node; p && p->html.type == HTML_ELEMENT; p = parent(p)) {
    size[0] = 0;
    author_style(r, p, p == node ? pseudo : NULL, "font-size", size);
    char *unit;
    double number = ascii_strtod(size, &unit);
    if (*size && unit != size && !strcmp(unit, "px")) {
      return number;
    }
    if (*size) {
      break;
    }
  }
  return 16;
}

/* Initial CSS values differ from the user-agent rules for elements such as
 * div, strong and pre. A reset must bypass those rules. */
static const char *computed_initial(const char *key) {
  static const struct {
    const char *key, *value;
  } initial[] = {{"display", "inline"},
                 {"color", "black"},
                 {"background-color", "transparent"},
                 {"font-size", "16px"},
                 {"font-family", "\"Times New Roman\""},
                 {"font-style", "normal"},
                 {"font-size-adjust", "none"},
                 {"font-weight", "400"},
                 {"white-space", "normal"},
                 {"writing-mode", "horizontal-tb"},
                 {"direction", "ltr"},
                 {"appearance", "none"},
                 {"text-emphasis-style", "none"},
                 {"text-size-adjust", "auto"},
                 {"text-box", "normal"},
                 {"timeline-trigger-name", "none"},
                 {"visibility", "visible"},
                 {"opacity", "1"},
                 {"transform", "none"},
                 {"position", "static"},
                 {"overflow", "visible"},
                 {"overflow-x", "visible"},
                 {"overflow-y", "visible"}};

  for (size_t i = 0; i < sizeof initial / sizeof *initial; i++) {
    if (!strcmp(key, initial[i].key)) {
      return initial[i].value;
    }
  }
  return "";
}

/* Relative font metrics are computed where the declaration wins. A child
 * inherits that ratio even if its own font or size is different. */
static Node *cascaded_style(ZxRuntime *r, Node *node, const char *pseudo,
                            const char *key, char value[512]) {
  int inherited =
      css_property_inherits(key) ||
      token_in("direction writing-mode text-emphasis-style text-size-adjust", key);
  Node *p = node;
  for (; p && p->html.type == HTML_ELEMENT; p = parent(p)) {
    author_style(r, p, p == node ? pseudo : NULL, key, value);
    if (!strcasecmp(value, "inherit") || (inherited && !strcasecmp(value, "unset"))) {
      strcpy(value, computed_initial(key));
      continue;
    }
    if (!strcasecmp(value, "initial") || !strcasecmp(value, "unset")) {
      strcpy(value, computed_initial(key));
      break;
    }
    if (!strcasecmp(value, "revert") || !strcasecmp(value, "revert-layer")) {
      value[0] = 0;
    }
    if (*value || !inherited) {
      if (!*value && p != node && !strcmp(key, "display")) {
        strcpy(value, default_display(p));
      }
      break;
    }
    if (!strcmp(key, "font-weight") && element_in(p, "b strong th h1 h2 h3 h4 h5 h6")) {
      strcpy(value, "bold");
    }
    if (!strcmp(key, "white-space") && element_in(p, "textarea pre")) {
      strcpy(value, element_in(p, "textarea") ? "pre-wrap" : "pre");
    }
    if (!strcmp(key, "direction") && attribute(p, "dir")) {
      break;
    }
    if (*value) {
      break;
    }
  }
  return p && p->html.type == HTML_ELEMENT ? p : node;
}

static void computed_font_adjust(ZxRuntime *r, Node *node, const char *pseudo,
                                 char value[512]) {
  const char *metric = "ex-height";
  const char *amount = value;
  static const char *metrics[] = {"ex-height", "cap-height", "ch-width"};
  for (size_t i = 0; i < sizeof metrics / sizeof *metrics; i++) {
    size_t len = strlen(metrics[i]);
    if (!strncasecmp(value, metrics[i], len) && isspace((unsigned char)value[len])) {
      metric = metrics[i];
      amount = value + len;
      while (isspace((unsigned char)*amount)) {
        amount++;
      }
      break;
    }
  }
  if (strcasecmp(amount, "from-font")) {
    if (amount != value && !strcmp(metric, "ex-height")) {
      memmove(value, amount, strlen(amount) + 1);
    }
    return;
  }
  char family[512] = {0}, weight[512] = {0}, style[512] = {0};
  cascaded_style(r, node, pseudo, "font-family", family);
  cascaded_style(r, node, pseudo, "font-weight", weight);
  cascaded_style(r, node, pseudo, "font-style", style);
  char names[BUNDLE_MAX_FONTFAM][BUNDLE_FONTNAME];
  if (!css_font_families(*family ? family : computed_initial("font-family"), names)) {
    return;
  }
  const char *face = names[0];
  if (!strcasecmp(face, "serif")) {
    face = "Times New Roman";
  } else if (!strcasecmp(face, "sans-serif")) {
    face = "Arial";
  }
  double px = computed_font_size(r, node, pseudo);
  if (!(px > 0 && isfinite(px))) {
    return;
  }
  dom_raster_backend();
  cairo_surface_t *surface = raster.image_surface_create(CAIRO_FORMAT_A8, 1, 1);
  cairo_t *cr = raster.create(surface);
  int bold = !strcasecmp(weight, "bold") || ascii_strtod(weight, NULL) >= 600;
  raster.select_font_face(cr, face,
                          !strcasecmp(style, "italic")        ? CAIRO_FONT_SLANT_ITALIC
                          : !strncasecmp(style, "oblique", 7) ? CAIRO_FONT_SLANT_OBLIQUE
                                                              : CAIRO_FONT_SLANT_NORMAL,
                          bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
  raster.set_font_size(cr, px);
  int width = !strcmp(metric, "ch-width");
  if (width) {
    /* Advance widths retain subpixel precision, unlike hinted heights. */
    cairo_font_options_t *options = raster.font_options_create();
    raster.font_options_set_hint_metrics(options, CAIRO_HINT_METRICS_OFF);
    raster.set_font_options(cr, options);
    raster.font_options_destroy(options);
  }
  cairo_text_extents_t bounds;
  raster.text_extents(cr,
                      width                           ? "0"
                      : !strcmp(metric, "cap-height") ? "H"
                                                      : "x",
                      &bounds);
  cairo_status_t status = raster.status(cr);
  raster.destroy(cr);
  raster.surface_destroy(surface);
  if (status != CAIRO_STATUS_SUCCESS) {
    zx_error("cannot measure font-size-adjust");
  }
  char number[48];
  computed_number(number, sizeof number,
                  (width ? bounds.x_advance : -bounds.y_bearing) / px);
  if (!strcmp(metric, "ex-height")) {
    strcpy(value, number);
  } else {
    snprintf(value, 512, "%s %s", metric, number);
  }
}

static ZxValue style_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  Node *node = unwrap(fn.heap->items[0]);
  int computed = zx_truth(fn.heap->items[1]);
  char pseudo_name[64], name[64], key[128], value[512] = {0};
  member_name(fn.heap->items[2], pseudo_name);
  const char *pseudo = *pseudo_name ? pseudo_name + strspn(pseudo_name, ":") : NULL;
  member_name(args[1], name);
  size_t len = 0;
  for (size_t i = 0; name[i]; i++) {
    if (isupper((unsigned char)name[i])) {
      key[len++] = '-';
    }
    key[len++] = (char)tolower((unsigned char)name[i]);
  }
  key[len] = 0;
  if (!computed) {
    const char *css = attribute(node, "style");
    if (count == 3) {
      if (!strcmp(name, "cssText")) {
        write_attribute(r, node, "style", args[2], 0);
      } else {
        ZxValue text = zx_utf8(r, "");
        CssDeclaration d;
        while (css && css_declaration(&css, &d)) {
          if (!strcasecmp(d.name, key)) {
            continue;
          }
          char declaration[608];
          snprintf(declaration, sizeof declaration, "%s: %s%s; ", d.name, d.value,
                   d.important ? " !important" : "");
          text = zx_join_strings(r, text, zx_utf8(r, declaration));
        }
        ZxValue added = zx_text(r, args[2]);
        if (added.heap->length) {
          text = zx_join_strings(r, text, zx_utf8(r, key));
          text = zx_join_strings(r, text, zx_utf8(r, ": "));
          text = zx_join_strings(r, text, added);
        }
        write_attribute(r, node, "style", text, 0);
      }
      return zx_void();
    }
    if (!strcmp(name, "cssText")) {
      return zx_utf8(r, css ? css : "");
    }
    Cascaded selected = {0};
    choose_declaration(&selected, key, css, 0, 0);
    return zx_utf8(r, selected.declaration.value);
  }
  if (count != 2) {
    zx_error("computed style is read only");
  }
  Node *origin = cascaded_style(r, node, pseudo, key, value);
  if (!strcmp(key, "font-size-adjust") && *value) {
    computed_font_adjust(r, origin, origin == node ? pseudo : NULL, value);
  }
  if (!strcmp(key, "caret-color") && (!*value || !strcmp(value, "auto"))) {
    ZxValue color[] = {args[0], zx_utf8(r, "color")};
    return style_access(r, fn, color, 2);
  }
  if (*value) {
    ComputedBox box = {.font_size = computed_font_size(r, node, pseudo)};
    if (!strcmp(key, "text-emphasis-style") || !strcmp(key, "text-emphasis")) {
      ZxValue mode_args[] = {args[0], zx_utf8(r, "writing-mode")};
      char *mode = zx_to_utf8(r, style_access(r, fn, mode_args, 2));
      box.vertical = !strncmp(mode, "vertical-", 9) || !strncmp(mode, "sideways-", 9);
      free(mode);
    }
    if (computed_needs_box(key)) {
      box.width = element_size(r, node, 1, 0);
      box.height = element_size(r, node, 0, 0);
    }
    char current[64] = "";
    if (!strcmp(key, "text-emphasis") || !strcmp(key, "column-rule") ||
        !strcmp(key, "row-rule") || !strcmp(key, "rule") ||
        computed_mentions(value, "currentcolor")) {
      ZxValue color_args[] = {args[0], zx_utf8(r, "color")};
      char *color = zx_to_utf8(r, style_access(r, fn, color_args, 2));
      snprintf(current, sizeof current, "%s", color);
      free(color);
      box.current_color = current;
    }
    computed_serialize(key, value, sizeof value, &box);
  }
  if (!strcmp(key, "color") || !strcmp(key, "background-color")) {
    unsigned rgb, alpha;
    if (css_color(*value ? value : computed_initial(key), NULL, NULL, &rgb, &alpha)) {
      if (alpha == 255) {
        snprintf(value, sizeof value, "rgb(%u, %u, %u)", rgb >> 16, rgb >> 8 & 255,
                 rgb & 255);
      } else {
        ascii_snprintf(value, sizeof value, "rgba(%u, %u, %u, %.3g)", rgb >> 16,
                       rgb >> 8 & 255, rgb & 255, alpha / 255.0);
      }
    }
  }
  if (!strcmp(key, "font-weight") && token_in("normal bold", value)) {
    return zx_utf8(r, !strcmp(value, "bold") ? "700" : "400");
  }
  if (!strcmp(key, "content") && !strncasecmp(value, "attr(", 5) &&
      value[strlen(value) - 1] == ')') {
    value[strlen(value) - 1] = 0;
    const char *attr = attribute(node, trim(value + 5));
    ZxValue quote = zx_utf8(r, "\"");
    return zx_join_strings(r, zx_join_strings(r, quote, zx_utf8(r, attr ? attr : "")),
                           quote);
  }
  if (token_in("width height", key)) {
    double size = element_size(r, node, !strcmp(key, "width"), 0);
    char text[64];
    zx_format_number(size, text, sizeof text);
    return zx_join_strings(r, zx_utf8(r, text), zx_utf8(r, "px"));
  }
  if (*value) {
    return zx_utf8(r, value);
  }
  if (!strcmp(key, "display")) {
    return zx_utf8(r, pseudo ? (!strcmp(pseudo, "file-selector-button") ? "inline-block"
                                                                        : "inline")
                             : default_display(node));
  }
  if (!strcmp(key, "direction")) {
    return zx_utf8(r, direction_of(r, node));
  }
  if (!strcmp(key, "font-weight")) {
    return zx_utf8(r, "400");
  }
  if (!strcmp(key, "writing-mode")) {
    return zx_utf8(r, "horizontal-tb");
  }
  if (!strcmp(key, "white-space")) {
    return zx_utf8(r, "normal");
  }
  if (!strcmp(key, "appearance")) {
    return zx_utf8(r, element_in(node, "input button select textarea meter progress")
                          ? "auto"
                          : "none");
  }
  if (token_in("overflow overflow-x overflow-y", key)) {
    return zx_utf8(r, element_in(node, "marquee") ? "hidden" : "visible");
  }
  const char *initial = computed_initial(key);
  if (*initial) {
    return zx_utf8(r, initial);
  }
  zx_error("unsupported computed style property %s", name);
}

static ZxValue style_object(ZxRuntime *r, Node *node, int computed, ZxValue pseudo) {
  static const ZxClass cls = {"CSSStyleDeclaration", NULL, NULL};
  ZxValue captures[] = {node->self, zx_boolean(computed),
                        pseudo.type == ZX_STRING ? pseudo : zx_utf8(r, "")};
  return zx_userdata(r, &cls, NULL, zx_native_closure(r, style_access, captures, 3));
}

static ZxValue computed_style(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  if (!count || unwrap(args[0])->html.type != HTML_ELEMENT) {
    zx_error("getComputedStyle requires an element");
  }
  return style_object(r, unwrap(args[0]), 1, count > 1 ? args[1] : zx_void());
}

static ZxValue match_media(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  if (!count) {
    zx_error("matchMedia requires a query");
  }
  char *media = zx_to_utf8(r, args[0]);
  int matches = media_matches(r, unwrap(fn.heap->items[0]), media);
  free(media);
  ZxValue result = zx_object(r, NULL, NULL, 0);
  put(r, result, "media", args[0]);
  put(r, result, "matches", zx_boolean(matches));
  return result;
}

static ZxValue supports_css(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  if (count != 2) {
    zx_error("expected a CSS property and a value");
  }
  char *key = zx_to_utf8(r, args[0]);
  char *value = zx_to_utf8(r, args[1]);
  int ok = css_supports_declaration(key, value);
  free(key);
  free(value);
  return zx_boolean(ok);
}
