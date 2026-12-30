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
  doc = shown_root(doc);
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

#include "dom_declarations.h"
#include "dom_cascade.h"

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
static void image_size(ZxRuntime *, Node *, double[2]);
static double style_length(ZxRuntime *, Node *, const char *, double);

/* The size that an element has by itself, or NAN: by its attribute, as a control or as
 * the cell of a table. */
static double own_size(ZxRuntime *r, Node *node, int horizontal, double base) {
  const char *key = horizontal ? "width" : "height";
  const char *raw = attribute(node, key);
  if (raw &&
      element_in(node, "img video iframe object embed canvas table td th input")) {
    char *unit;
    double size = ascii_strtod(raw, &unit);
    if (unit != raw && isfinite(size) && size >= 0) {
      return *unit == '%' ? size * base / 100 : size;
    }
  }
  if (element_in(node, "canvas video iframe object embed")) {
    return horizontal ? 300 : 150;
  }
  if (element_in(node, "img")) {
    double size[2]; /* In proportion to a height or width that is given. */
    image_size(r, node, size);
    double other = style_length(r, node, horizontal ? "height" : "width", NAN);
    if (!isfinite(other)) {
      other = number_attr(node, horizontal ? "height" : "width", NAN);
    }
    return isfinite(other) && size[horizontal] > 0
               ? other * size[!horizontal] / size[horizontal]
               : size[!horizontal];
  }
  if (element_in(node, "meter progress")) {
    return horizontal ? element_in(node, "meter") ? 80 : 160 : 16;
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
  return NAN;
}

static int computed_mentions(const char *text, const char *word) {
  for (size_t length = strlen(word); *text; text++) {
    if (!strncasecmp(text, word, length)) {
      return 1;
    }
  }
  return 0;
}

static double font_size_of(ZxRuntime *, Node *, const char *);

/* A length in pixels, of which BASE is a hundred percent; or NAN for a word. */
static double length_at(ZxRuntime *r, Node *node, const char *text, double base,
                        double em) {
  char pixels[CSS_VALUE * 2];
  ComputedText out = {pixels, sizeof pixels, 0};
  *pixels = 0;
  for (const char *at = text; *at;) {
    char *unit, number[40];
    char before = at > text ? at[-1] : ' ';
    if (isalnum((unsigned char)before) || before == '-' || before == '_' ||
        !css_number_starts(at, at + strlen(at))) {
      computed_append(&out, at++, 1);
      continue;
    }
    double value = ascii_strtod(at, &unit);
    if (*unit == '%') {
      ascii_snprintf(number, sizeof number, "%.12gpx", value * base / 100);
      computed_put(&out, number);
      unit++;
      if (!isfinite(base)) {
        return NAN;
      }
    } else {
      computed_append(&out, at, (size_t)(unit - at));
    }

    static const struct {
      const char *name;
      double size;
    } letters[] = {{"ex", 0.45}, {"ch", 0.5}, {"cap", 0.66}, {"ic", 1}};

    size_t length = 0;
    while (isalpha((unsigned char)unit[length])) {
      length++;
    }
    for (size_t i = 0; i < sizeof letters / sizeof *letters; i++) {
      if (length == strlen(letters[i].name) &&
          !strncasecmp(unit, letters[i].name, length)) {
        out.length -= (size_t)(unit - at);
        ascii_snprintf(number, sizeof number, "%.12gpx", value * em * letters[i].size);
        computed_put(&out, number);
        unit += length;
        length = 0;
      }
    }
    computed_append(&out, unit, length);
    unit += length;
    at = unit;
  }
  Node *root = shown_root(node), *top = first(root);
  while (top && top->html.type != HTML_ELEMENT) {
    top = next(top);
  }
  CssNumericContext context = {
      .em = em,
      .rem = strstr(pixels, "rem") && top != node ? font_size_of(r, top, NULL) : 16,
      .viewport_width = viewport_size(r, root, 1),
      .viewport_height = viewport_size(r, root, 0),
      .lh = em * 1.125};
  CssNumeric number;
  if (!css_numeric_read(pixels, &context, &number) ||
      (number.unit != CSS_NUM_PX && (number.unit != CSS_NUM_NUMBER || number.value))) {
    return NAN;
  }
  return number.value;
}

static double used_length(ZxRuntime *r, Node *node, const char *text, double base) {
  return length_at(r, node, text, base, font_size_of(r, node, NULL));
}

static double font_size_of(ZxRuntime *r, Node *node, const char *pseudo) {
  static const struct {
    const char *word;
    double size;
  } words[] = {{"xx-small", 9}, {"x-small", 10}, {"small", 13},    {"medium", 16},
               {"large", 18},   {"x-large", 24}, {"xx-large", 32}, {"xxx-large", 48}};

  if (!node || node->html.type != HTML_ELEMENT) {
    return 16;
  }
  if (!pseudo && style_of(r, node)->font_size >= 0) {
    return style_of(r, node)->font_size;
  }
  char value[CSS_VALUE];
  find_style(r, node, pseudo, "font-size", value, 0);
  if (!pseudo && (!*value || !strcmp(value, "revert"))) {
    agent_style(r, node, "font-size", value);
  }
  double outer = font_size_of(r, pseudo ? node : shown_parent(node), NULL), size = NAN;
  for (size_t i = 0; i < sizeof words / sizeof *words; i++) {
    size = strcmp(value, words[i].word) ? size : words[i].size;
  }
  if (!strcmp(value, "initial")) {
    size = 16;
  } else if (!strcmp(value, "smaller") || !strcmp(value, "larger")) {
    size = *value == 's' ? outer / 1.2 : outer * 1.2;
  } else if (*value && !css_wide(value) && !isfinite(size)) {
    size = length_at(r, node, value, outer, outer);
  }
  size = isfinite(size) ? size : outer;
  if (!pseudo) {
    style_of(r, node)->font_size = size;
  }
  return size;
}

/* Initial CSS values differ from the user-agent rules for elements such as
 * div, strong and pre. A reset must bypass those rules. */
static const char *computed_initial(const char *key) {
  static _Thread_local char value[64];
  static const char *const more[][2] = {{"font-size", "16px"},
                                        {"text-box", "normal"},
                                        {"overflow", "visible"},
                                        {"white-space", "normal"}};
  for (size_t i = 0; i < sizeof more / sizeof *more; i++) {
    if (!strcmp(key, more[i][0])) {
      return more[i][1];
    }
  }
  return initial_value(key, value) ? value : "";
}

static int style_inherits(const char *key) {
  return css_property_inherits(key) || custom_name(key) ||
         token_in(
             "-webkit-border-horizontal-spacing -webkit-border-vertical-spacing "
             "accent-color border-collapse caption-side caret-color clip-rule "
             "color-interpolation color-rendering direction empty-cells fill "
             "fill-opacity fill-rule font-feature-settings font-kerning "
             "font-language-override font-optical-sizing font-palette font-stretch "
             "font-variant-alternates font-variant-caps font-variant-east-asian "
             "font-variant-emoji font-variant-ligatures font-variant-numeric "
             "font-variant-position font-variation-settings hyphenate-character "
             "hyphens image-orientation image-rendering line-break "
             "list-style-image marker-end marker-mid marker-start orphans "
             "paint-order print-color-adjust quotes ruby-align ruby-position "
             "scrollbar-color shape-rendering stroke stroke-dasharray "
             "stroke-dashoffset stroke-linecap stroke-linejoin stroke-miterlimit "
             "stroke-opacity stroke-width tab-size text-align-last text-anchor "
             "text-combine-upright text-emphasis-color text-emphasis-position "
             "text-emphasis-style text-indent text-justify text-orientation "
             "text-rendering text-shadow text-size-adjust text-underline-offset "
             "text-underline-position text-wrap-mode text-wrap-style "
             "white-space-collapse widows word-spacing writing-mode",
             key);
}

/* The value of KEY that NODE, or its part, has from a sheet, the browser or an element
 * around it; empty for the initial value. Returns the element that it comes from. */
static Node *cascaded_style(ZxRuntime *r, Node *node, const char *pseudo,
                            const char *key, char value[CSS_VALUE]) {
  int inherited = property_facts(key)->inherits;
  Node *p = node;
  /* A part of an element inherits from that element. */
  for (; p && p->html.type == HTML_ELEMENT;
       p = pseudo ? p : shown_parent(p), pseudo = NULL) {
    find_style(r, p, pseudo, key, value, 0);
    if (!strncasecmp(value, "revert", 6) || (!*value && !pseudo)) {
      agent_style(r, p, key, value);
    }
    if (!strcasecmp(value, "inherit") || (inherited && !strcasecmp(value, "unset"))) {
      strcpy(value, computed_initial(key));
      continue;
    }
    if (!strcasecmp(value, "initial") || !strcasecmp(value, "unset")) {
      strcpy(value, computed_initial(key));
      break;
    }
    if (*value || !inherited || (!strcmp(key, "direction") && attribute(p, "dir"))) {
      if (!*value && p != node && !strcmp(key, "display")) {
        strcpy(value, default_display(p));
      }
      break;
    }
  }
  return p && p->html.type == HTML_ELEMENT ? p : node;
}

static cairo_font_face_t *document_font(ZxRuntime *, Node *, const char *);

static cairo_t *text_font(ZxRuntime *r, Node *node, const char *pseudo, int width) {
  char family[512] = {0}, weight[512] = {0}, style[512] = {0};
  cascaded_style(r, node, pseudo, "font-family", family);
  cascaded_style(r, node, pseudo, "font-weight", weight);
  cascaded_style(r, node, pseudo, "font-style", style);
  char names[BUNDLE_MAX_FONTFAM][BUNDLE_FONTNAME];
  if (!css_font_families(*family ? family : computed_initial("font-family"), names)) {
    return NULL;
  }
  const char *face = names[0];
  if (!strcasecmp(face, "serif")) {
    face = "Times New Roman";
  } else if (!strcasecmp(face, "sans-serif")) {
    face = "Arial";
  }
  double px = font_size_of(r, node, pseudo);
  if (!(px > 0 && isfinite(px))) {
    return NULL;
  }
  dom_raster_backend();
  cairo_surface_t *surface = raster.image_surface_create(CAIRO_FORMAT_A8, 1, 1);
  cairo_t *cr = raster.create(surface);
  int bold = !strcasecmp(weight, "bold") || ascii_strtod(weight, NULL) >= 600;
  cairo_font_face_t *loaded = document_font(r, node, names[0]);
  if (loaded) {
    raster.set_font_face(cr, loaded);
  } else {
    raster.select_font_face(cr, face,
                            !strcasecmp(style, "italic") ? CAIRO_FONT_SLANT_ITALIC
                            : !strncasecmp(style, "oblique", 7)
                                ? CAIRO_FONT_SLANT_OBLIQUE
                                : CAIRO_FONT_SLANT_NORMAL,
                            bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
  }
  raster.set_font_size(cr, px);
  raster.surface_destroy(surface);
  if (width) {
    /* Advance widths retain subpixel precision, unlike hinted heights. */
    cairo_font_options_t *options = raster.font_options_create();
    raster.font_options_set_hint_metrics(options, CAIRO_HINT_METRICS_OFF);
    raster.set_font_options(cr, options);
    raster.font_options_destroy(options);
  }
  return cr;
}

static void computed_font_adjust(ZxRuntime *r, Node *node, const char *pseudo,
                                 char value[CSS_VALUE]) {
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
  int width = !strcmp(metric, "ch-width");
  cairo_t *cr = text_font(r, node, pseudo, width);
  if (!cr) {
    return;
  }
  double px = font_size_of(r, node, pseudo);
  cairo_text_extents_t bounds;
  raster.text_extents(cr,
                      width                           ? "0"
                      : !strcmp(metric, "cap-height") ? "H"
                                                      : "x",
                      &bounds);
  cairo_status_t status = raster.status(cr);
  raster.destroy(cr);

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

static LayoutBox *layout(ZxRuntime *, Node *);

static size_t new_box(ZxRuntime *r, Node *node) {
  page.boxes =
      page_grow(page.boxes, page.box_count, &page.box_room, sizeof *page.boxes);
  size_t slot = page.box_count++;
  LayoutBox *box = &page.boxes[slot];
  *box = (LayoutBox){.node = node};
  node->box_slot = slot;
  char value[CSS_VALUE], *end;
  cascaded_style(r, node, NULL, "position", value);
  box->positioned = *value && strcmp(value, "static");
  cascaded_style(r, node, NULL, "z-index", value);
  long level = strtol(value, &end, 10);
  Node *outer = shown_parent(node);
  box->level =
      box->positioned ? 1 + (end == value ? 0 : (int)level)
      : outer && outer->box_slot < slot && page.boxes[outer->box_slot].node == outer
          ? page.boxes[outer->box_slot].level
          : 0;
  return slot;
}
