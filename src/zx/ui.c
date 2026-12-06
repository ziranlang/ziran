/* Optional UI host. ZX execution never includes the layout or platform headers.
 */
#include "../../tools/pack/css.h"
#include "../accessibility.h"
#include "../bundle_internal.h"
#include "../elements.h"
#include "../platform.h"
#include "runtime.h"
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

static const char *const tags[] = {
#define X(n, k, m, p, s) #n,
    ELEMENTS(X)
#undef X
};
static Bundle *active;
static ZxRuntime *runtime;
static ZxValue events;
static ZxValue get(ZxValue value, const char *key) {
  return zx_get(runtime, value, zx_utf8(runtime, key));
}
static ZxValue evaluate(ZxValue value) {
  return value.type == ZX_FUNCTION ? zx_call(runtime, value, NULL, 0) : value;
}
static int numeric(ZxValue props, const char *name, int initial) {
  ZxValue value = evaluate(get(props, name));
  return value.type == ZX_NUMBER ? (int)value.number : initial;
}
static char *text(ZxValue value) {
  return zx_to_utf8(runtime, evaluate(value));
}
static unsigned long color(ZxValue value, unsigned long initial) {
  value = evaluate(value);
  if (value.type == ZX_VOID)
    return initial;
  char *s = text(value);
  char *end;
  unsigned long rgb = strtoul(s[0] == '#' ? s + 1 : s, &end, 16);
  if (*end)
    zx_error("invalid UI color %s", s);
  if (strlen(s) == 4 && s[0] == '#')
    rgb = ((rgb & 0xf00) << 12) | ((rgb & 0xf00) << 8) | ((rgb & 0xf0) << 8) |
          ((rgb & 0xf0) << 4) | ((rgb & 15) << 4) | (rgb & 15);
  free(s);
  return rgb;
}
void bundle_fatal(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  fputs("ziran UI: ", stderr);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  fputc('\n', stderr);
  exit(1);
}
Bundle *bundle_active(void) { return active; }
int bundle_eval(Bundle *b, const unsigned char *code, int length) {
  (void)b;
  (void)code;
  (void)length;
  zx_error("UI host received obsolete expression bytecode");
}
int bundle_tag_valid(int tag) {
  return tag >= 1 && tag <= (int)(sizeof tags / sizeof *tags);
}
void css_font_family(Style *style, const char *value) {
  if (active->nfontstacks >= BUNDLE_MAX_FONTSTACKS)
    zx_error("too many font stacks");
  int index = active->nfontstacks++;
  char *copy = strdup(value), *save = NULL;
  int n = 0;
  for (char *p = strtok_r(copy, ",", &save); p && n < BUNDLE_MAX_FONTFAM;
       p = strtok_r(NULL, ",", &save)) {
    while (*p == ' ' || *p == '\'' || *p == '"')
      p++;
    size_t len = strlen(p);
    while (len &&
           (p[len - 1] == ' ' || p[len - 1] == '\'' || p[len - 1] == '"'))
      p[--len] = 0;
    snprintf(active->fontstacks[index][n++], BUNDLE_FONTNAME, "%s", p);
  }
  active->fontstack_len[index] = n;
  style->font = (unsigned char)index;
  style->flags |= STYLE_FONT;
  free(copy);
}
void bundle_run_handler(Bundle *b, int event, int arg) {
  (void)b;
  (void)arg;
  if (event >= 0 && (size_t)event < events.heap->length)
    zx_call(runtime, events.heap->items[event], NULL, 0);
}
static void append(char **to, const char *part) {
  size_t a = strlen(*to), n = strlen(part);
  char *p = realloc(*to, a + n + 1);
  if (!p)
    zx_error("out of memory");
  memcpy(p + a, part, n + 1);
  *to = p;
}
static void sem(Node *node, int key, ZxValue value) {
  if (value.type == ZX_VOID)
    return;
  if (node->nsem >= BUNDLE_MAX_SEM)
    zx_error("too many semantic attributes");
  SemAttr *a = &node->sem[node->nsem++];
  a->key = (unsigned char)key;
  if (value.type == ZX_BOOLEAN) {
    a->type = SEM_BOOL;
    a->int_value = zx_truth(value);
  } else if (value.type == ZX_NUMBER) {
    a->type = SEM_INT;
    a->int_value = (int)value.number;
  } else {
    a->type = SEM_STRING;
    a->str = text(value);
  }
}
static void semantics(Node *node, ZxValue props) {
  static const char *names[] = {"id",
                                "role",
                                "href",
                                "for",
                                "alt",
                                "title",
                                "aria-label",
                                "aria-labelledby",
                                "aria-describedby",
                                "aria-details",
                                "aria-disabled",
                                "aria-checked",
                                "aria-expanded",
                                "aria-selected",
                                "aria-required",
                                "aria-hidden",
                                "aria-controls",
                                "aria-owns",
                                "aria-activedescendant",
                                "value",
                                "placeholder",
                                "name",
                                "type",
                                "target",
                                "rel",
                                "lang",
                                "level",
                                "aria-valuenow",
                                "aria-valuemin",
                                "aria-valuemax",
                                "aria-valuetext",
                                "aria-live",
                                "aria-current",
                                "aria-pressed",
                                "aria-orientation",
                                "readonly",
                                "disabled",
                                "checked",
                                "required"};
  for (size_t i = 0; i < sizeof names / sizeof *names; i++)
    sem(node, (int)i, evaluate(get(props, names[i])));
}
static void style(Style *s, ZxValue props) {
  static const char *names[] = {
      "margin",          "padding",     "width",        "height",
      "color",           "font-size",   "display",      "flex-direction",
      "justify-content", "align-items", "gap",          "flex-grow",
      "border-radius",   "border",      "border-color", "font-weight",
      "font-style",      "font-family"};
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    ZxValue value = evaluate(get(props, names[i]));
    if (value.type == ZX_VOID)
      continue;
    char *v = text(value);
    size_t n = strlen(v) + strlen(names[i]) + 3;
    char *decl = malloc(n);
    if (!decl)
      zx_error("out of memory");
    snprintf(decl, n, "%s:%s", names[i], v);
    css_apply_inline(decl, s);
    free(decl);
    free(v);
  }
  ZxValue bg = evaluate(get(props, "bg"));
  if (bg.type != ZX_VOID) {
    s->flags |= STYLE_BG;
    s->bg = color(bg, 0);
  }
  ZxValue inline_style = evaluate(get(props, "style"));
  if (inline_style.type != ZX_VOID) {
    char *v = text(inline_style);
    css_apply_inline(v, s);
    free(v);
  }
}
static void build(ZxValue value, Node *parent, int depth);
static void build_inner(ZxValue *root, Node *parent, int depth) {
  ZxValue value = *root;
  if (depth > 128)
    zx_error("UI tree too deep");
  value = evaluate(value);
  *root = value;
  if (value.type == ZX_VOID || value.type == ZX_NULL ||
      value.type == ZX_BOOLEAN)
    return;
  if (value.type == ZX_ARRAY) {
    for (size_t i = 0; i < value.heap->length; i++)
      build(value.heap->items[i], parent, depth + 1);
    return;
  }
  if (value.type != ZX_OBJECT) {
    char *s = text(value);
    char *escaped = calloc(strlen(s) * 2 + 1, 1);
    if (!escaped)
      zx_error("out of memory");
    size_t j = 0;
    for (size_t i = 0; s[i]; i++) {
      escaped[j++] = s[i];
      if (s[i] == '%')
        escaped[j++] = '%';
    }
    append(&parent->text, escaped);
    free(escaped);
    free(s);
    return;
  }
  ZxValue props = get(value, "props"), tag = get(value, "tag");
  if (props.type != ZX_OBJECT || tag.type != ZX_STRING)
    zx_error("UI expression returned an ordinary object");
  ZxValue when = evaluate(get(props, "when"));
  if (when.type != ZX_VOID && !zx_truth(when))
    return;
  char *name = text(tag);
  if (!strcmp(name, "window")) {
    if (parent)
      zx_error("nested windows are unsupported");
    active->scene.w = numeric(props, "w", 400);
    active->scene.h = numeric(props, "h", 300);
    active->scene.bg = color(get(props, "bg"), 0x202020);
    ZxValue title = evaluate(get(props, "title"));
    active->scene.title = title.type == ZX_VOID ? strdup("Ziran") : text(title);
    free(name);
    Node root = {0};
    root.text = strdup("");
    build(get(value, "children"), &root, depth + 1);
    if (*root.text)
      zx_error("window text must be inside an element");
    free(root.text);
    active->nrootkids = root.nkids;
    memcpy(active->rootkids, root.kids, (size_t)root.nkids * sizeof *root.kids);
    return;
  }
  if (!parent)
    zx_error("root UI element must be window");
  if (active->nnode >= BUNDLE_MAX_NODE || active->nstyle >= BUNDLE_MAX_STYLE)
    zx_error("UI scene too large");
  int id = active->nnode++;
  Node *node = &active->node[id];
  memset(node, 0, sizeof *node);
  node->text = strdup("");
  node->event = node->drag_event = node->drop_event = node->input_event =
      0xffff;
  node->value_slot = -1;
  node->tag = 0;
  for (size_t i = 0; i < sizeof tags / sizeof *tags; i++)
    if (!strcmp(name, tags[i]))
      node->tag = (int)i + 1;
  if (!node->tag)
    zx_error("unsupported UI element %s", name);
  free(name);
  node->style_id = active->nstyle++;
  style(&active->style[node->style_id], props);
  semantics(node, props);
  ZxValue click = get(props, "onClick");
  if (click.type == ZX_FUNCTION) {
    node->event = (int)events.heap->length;
    zx_set(runtime, events, zx_number((double)events.heap->length), click);
  }
  if (parent->nkids >= BUNDLE_MAX_KIDS)
    zx_error("too many child elements");
  parent->kids[parent->nkids++] = id;
  build(get(value, "children"), node, depth + 1);
  /* The shared painter consumes inline text on its enclosing block. */
  static const int kinds[] = {
#define X(n, k, m, p, s) k,
      ELEMENTS(X)
#undef X
  };
  if (kinds[node->tag - 1] == ELEM_INLINE)
    append(&parent->text, node->text);
}
static void build(ZxValue value, Node *parent, int depth) {
  ZxRoots roots = {runtime->roots, &value, 1};
  runtime->roots = &roots;
  build_inner(&value, parent, depth);
  runtime->roots = roots.parent;
}
static void clear(void) {
  for (int i = 0; i < active->nnode; i++) {
    free(active->node[i].text);
    for (int j = 0; j < active->node[i].nsem; j++)
      if (active->node[i].sem[j].type == SEM_STRING)
        free((void *)active->node[i].sem[j].str);
  }
  free(active->scene.title);
  memset(active, 0, sizeof *active);
  active->nfontstacks = 1;
  active->iter = -1;
}
static void refresh(void) {
  clear();
  events = zx_array(runtime, NULL, 0);
  runtime->retained = events;
  build(runtime->root, NULL, 0);
  runtime->retained = events;
  zx_collect(runtime);
}
int zx_ui_run(ZxRuntime *r) {
  runtime = r;
  active = calloc(1, sizeof *active);
  if (!active)
    zx_error("out of memory");
  refresh();
  if (!platform_open(&active->scene))
    zx_error("cannot open UI platform");
  bundle_layout_all(active);
  if (platform_apply(&active->scene) < 0)
    zx_error("cannot apply UI scene");
  platform_redraw(&active->scene);
  for (;;) {
    int x = 0, y = 0;
    unsigned long key = 0;
    char text_input[64];
    int event =
        platform_poll(1000, &x, &y, &key, text_input, sizeof text_input);
    if (event & PlatformQuit)
      break;
    if (event & PlatformExpose)
      platform_redraw(&active->scene);
    if (event & PlatformClick) {
      for (int i = active->scene.nbutton - 1; i >= 0; i--) {
        AppButton *b = &active->scene.button[i];
        if (x >= b->x && y >= b->y && x < b->x + b->w && y < b->y + b->h) {
          if (b->event != 0xffff)
            bundle_run_handler(active, b->event, 0);
          refresh();
          bundle_layout_all(active);
          if (platform_apply(&active->scene) < 0)
            zx_error("cannot apply UI scene");
          platform_redraw(&active->scene);
          break;
        }
      }
    }
  }
  platform_close();
  clear();
  free(active);
  active = NULL;
  runtime = NULL;
  return 0;
}
