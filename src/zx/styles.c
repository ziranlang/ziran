#include "styles.h"
#include "ui/internal.h"
#include "heap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

enum { CSS_STORAGE_BLOCK = 16384, CSS_STORAGE_RETAIN = 256 * 1024 };

typedef struct CssStorage {
  struct CssStorage *next;
  size_t capacity;
  size_t used;
  CssAttribute data[];
} CssStorage;

static CssStorage *css_storage[2], *css_storage_current;
static unsigned css_frame;
static size_t storage_used, binding_start;
static int binding_started;

/* Match evaluated property names and values, never closures or VM pointers.
 * A hit from the previous tree must move into this tree's arena before the
 * old arena can be recycled. */
typedef struct {
  const char *text;
  unsigned frame, length, bytes;
  uint16_t units[ZX_SHORT_TEXT_LIMIT];
} PropertyText;

static PropertyText property_text[256];

static struct {
  uint32_t hash;
  const char *text;
} css_text_cache[256];

static void *css_storage_allocate(size_t bytes) {
  const size_t unit = sizeof(CssAttribute);
  if (bytes > SIZE_MAX - sizeof(CssStorage) - unit) {
    zx_error("CSS allocation size overflow");
  }
  size_t count = bytes / unit + (bytes % unit != 0);
  CssStorage **link =
      css_storage_current ? &css_storage_current : &css_storage[css_frame];
  while (*link && count > (*link)->capacity - (*link)->used) {
    link = &(*link)->next;
  }
  if (!*link) {
    size_t capacity =
        count < CSS_STORAGE_BLOCK / unit ? CSS_STORAGE_BLOCK / unit : count;
    CssStorage *block = malloc(sizeof *block + capacity * unit);
    if (!block) {
      zx_error("out of memory");
    }
    *block = (CssStorage){.capacity = capacity};
    *link = block;
  }
  css_storage_current = *link;
  CssStorage *block = *link;
  void *result = block->data + block->used;
  block->used += count;
  storage_used += count * unit;
  return result;
}

static void reset_storage(CssStorage **link, int release) {
  size_t retained = 0;
  while (*link) {
    CssStorage *block = *link;
    size_t size = block->capacity * sizeof *block->data;
    if (release || size > CSS_STORAGE_RETAIN - retained) {
      *link = block->next;
      free(block);
    } else {
      block->used = 0;
      retained += size;
      link = &block->next;
    }
  }
}

void zx_css_storage_clear(int release) {
  for (size_t i = 0; i < sizeof property_text / sizeof *property_text; i++) {
    if (release || property_text[i].frame == css_frame) {
      property_text[i].text = NULL;
    }
  }
  memset(css_text_cache, 0, sizeof css_text_cache);
  reset_storage(&css_storage[css_frame], release);
  if (release) {
    reset_storage(&css_storage[css_frame ^ 1], 1);
  }
  css_storage_current = NULL;
  storage_used = 0;
  binding_started = 0;
}

/* Small binding updates append to the live arena. Compact only after a
 * block of new data, independent of how large the mounted tree is. */
int zx_css_storage_compact(void) {
  if (!binding_started) {
    binding_start = storage_used;
    binding_started = 1;
  }
  return storage_used - binding_start >= CSS_STORAGE_BLOCK;
}

void zx_css_storage_advance(void) {
  css_frame ^= 1;
  zx_css_storage_clear(0);
}

const char *zx_css_copy_text(const char *value) {
  if (!value || !*value) {
    return value ? "" : NULL;
  }
  size_t size = strlen(value) + 1;
  char *copy = css_storage_allocate(size);
  return memcpy(copy, value, size);
}

void zx_css_copy_node(CssNode *node) {
  node->classes = zx_css_copy_text(node->classes);
  node->id = zx_css_copy_text(node->id);
  if (node->attribute_count) {
    CssAttribute *attrs = css_storage_allocate(node->attribute_count * sizeof *attrs);
    for (size_t i = 0; i < node->attribute_count; i++) {
      attrs[i] = (CssAttribute){zx_css_copy_text(node->attributes[i].name),
                                zx_css_copy_text(node->attributes[i].value)};
    }
    node->attributes = attrs;
  }
}

static const char *short_property(const ZxHeap *string) {
  size_t n = string->length;
  if (!n) {
    return "";
  }
  const uint16_t *units = string->text;
  unsigned bytes = string->builtin == ZX_HEAP_BYTES;
  uint32_t hash = ((n * 31 + units[0]) * 31 + units[n / 2]) * 31 + units[n - 1];
  PropertyText *entry = &property_text[(hash * UINT32_C(2654435761)) >> 24];
  if (entry->text && entry->length == n && entry->bytes == bytes &&
      !memcmp(entry->units, units, n * sizeof *units)) {
    if (entry->frame != css_frame) {
      entry->text = zx_css_copy_text(entry->text);
      entry->frame = css_frame;
    }
    return entry->text;
  }
  char encoded[ZX_SHORT_TEXT_LIMIT * 3 + 1];
  zx_encode_utf8(string, encoded);
  entry->text = zx_css_copy_text(encoded);
  entry->frame = css_frame;
  entry->length = n;
  entry->bytes = bytes;
  memcpy(entry->units, units, n * sizeof *units);
  return entry->text;
}

const char *zx_css_text(ZxRuntime *r, ZxValue value) {
  char small[192];
  if (value.type == ZX_NUMBER) {
    zx_format_number(value.number, small, sizeof small);
  } else if (value.type == ZX_BOOLEAN) {
    return value.number ? "true" : "false";
  } else {
    if (value.type != ZX_STRING) {
      value = zx_text(r, value);
    }
    if (value.heap->length <= ZX_SHORT_TEXT_LIMIT) {
      return short_property(value.heap);
    }
    if (value.heap->length > (sizeof small - 1) / 3) {
      if (value.heap->length > (SIZE_MAX - 1) / 3) {
        zx_error("CSS text size overflow");
      }
      char *text = css_storage_allocate(value.heap->length * 3 + 1);
      zx_encode_utf8(value.heap, text);
      return text;
    }
    zx_encode_utf8(value.heap, small);
  }
  if (!small[0]) {
    return "";
  }
  uint32_t hash = UINT32_C(2166136261);
  size_t length = 0;
  for (; small[length]; length++) {
    hash = (hash ^ (unsigned char)small[length]) * UINT32_C(16777619);
  }
  size_t index = hash % (sizeof css_text_cache / sizeof *css_text_cache);
  if (css_text_cache[index].text && css_text_cache[index].hash == hash &&
      !strcmp(css_text_cache[index].text, small)) {
    return css_text_cache[index].text;
  }
  char *text = css_storage_allocate(length + 1);
  memcpy(text, small, length + 1);
  css_text_cache[index].hash = hash;
  css_text_cache[index].text = text;
  return text;
}

static ZxValue prop(ZxRuntime *r, ZxValue props, const char *name) {
  (void)r;
  return zx_ui_evaluate(zx_ui_get(props, name));
}

static void append_text(char **text, const char *more) {
  size_t used = *text ? strlen(*text) : 0, size = strlen(more) + 1;
  char *next = realloc(*text, used + size);
  if (!next) {
    zx_error("out of memory");
  }
  *text = next;
  memcpy(next + used, more, size);
}

static void declaration(char **text, const char *name, const char *value) {
  size_t used = *text ? strlen(*text) : 0, a = strlen(name), b = strlen(value);
  char *next = realloc(*text, used + a + b + 3);
  if (!next) {
    zx_error("out of memory");
  }
  *text = next;
  memcpy(next + used, name, a);
  next[used + a] = ':';
  memcpy(next + used + a + 1, value, b);
  next[used + a + b + 1] = ';';
  next[used + a + b + 2] = 0;
}

/* Numbers of these properties have no unit, in React too. */
static int unitless(const char *name) {
  static const char *const names[] = {"animation-iteration-count",
                                      "aspect-ratio",
                                      "border-image-outset",
                                      "border-image-slice",
                                      "border-image-width",
                                      "column-count",
                                      "columns",
                                      "fill-opacity",
                                      "flex",
                                      "flex-grow",
                                      "flex-shrink",
                                      "flood-opacity",
                                      "font-weight",
                                      "grid-area",
                                      "grid-column",
                                      "grid-column-end",
                                      "grid-column-start",
                                      "grid-row",
                                      "grid-row-end",
                                      "grid-row-start",
                                      "line-clamp",
                                      "-webkit-line-clamp",
                                      "line-height",
                                      "opacity",
                                      "order",
                                      "orphans",
                                      "scale",
                                      "stop-opacity",
                                      "stroke-dasharray",
                                      "stroke-dashoffset",
                                      "stroke-miterlimit",
                                      "stroke-opacity",
                                      "stroke-width",
                                      "tab-size",
                                      "widows",
                                      "z-index",
                                      "zoom"};
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    if (!strcmp(name, names[i])) {
      return 1;
    }
  }
  return 0;
}

/* The CSS name of a property that a style object writes in camel case. */
static const char *property_name(const char *key) {
  if (!strcmp(key, "cssFloat")) {
    return "float";
  }
  size_t capitals = 0;
  for (const char *p = key; *p; p++) {
    capitals += *p >= 'A' && *p <= 'Z';
  }
  if (!capitals || (key[0] == '-' && key[1] == '-')) {
    return key;
  }
  char *name = css_storage_allocate(strlen(key) + capitals + 2), *out = name;
  if (!strncmp(key, "ms", 2) && key[2] >= 'A' && key[2] <= 'Z') {
    *out++ = '-';
  }
  for (const char *p = key; *p; p++) {
    if (*p >= 'A' && *p <= 'Z') {
      *out++ = '-';
      *out++ = (char)(*p - 'A' + 'a');
    } else {
      *out++ = *p;
    }
  }
  *out = 0;
  return name;
}

/* A style is CSS text or an object as in React: names in camel case, and numbers are
 * pixels unless the property has no unit. */
static void append_style(ZxRuntime *r, char **out, ZxValue style) {
  style = zx_ui_evaluate(style); /* `style={() => text}` is a function in a binding. */
  if (style.type == ZX_ARRAY) {
    zx_error("style takes CSS text or one object, not a list");
  }
  if (style.type != ZX_OBJECT) {
    if (style.type != ZX_VOID && style.type != ZX_NULL && style.type != ZX_BOOLEAN) {
      append_text(out, zx_css_text(r, style));
    }
    return;
  }
  ZxRoots roots = {r->roots, &style, 1};
  r->roots = &roots;
  for (size_t i = 0; i < style.heap->length; i++) {
    ZxValue value = zx_ui_evaluate(style.heap->items[i]);
    if (value.type == ZX_VOID || value.type == ZX_NULL || value.type == ZX_BOOLEAN) {
      continue;
    }
    const char *name = property_name(zx_css_text(r, style.heap->keys[i]));
    const char *text = zx_css_text(r, value);
    if (!*text) {
      continue;
    }
    declaration(out, name, text);
    if (value.type == ZX_NUMBER && value.number && strncmp(name, "--", 2) &&
        !unitless(name)) {
      (*out)[strlen(*out) - 1] = 0;
      append_text(out, "px;");
    }
  }
  r->roots = roots.parent;
}

char *zx_css_inline(ZxRuntime *r, ZxValue props) {
  /* HTML attributes are presentational hints below the author cascade.
   * Only JSX treats properties such as width as inline declarations. */
  if (zx_ui_is_site()) {
    char *style = NULL;
    append_style(r, &style, prop(r, props, "style"));
    return style;
  }
  static const ZxUiField fields[] = {{"margin", 0},
                                     {"padding", 0},
                                     {"width", 0},
                                     {"height", 0},
                                     {"color", 0},
                                     {"font-size", 0},
                                     {"display", 0},
                                     {"flex-direction", 0},
                                     {"justify-content", 0},
                                     {"align-items", 0},
                                     {"gap", 0},
                                     {"flex-grow", 0},
                                     {"border-radius", 0},
                                     {"border", 0},
                                     {"border-color", 0},
                                     {"font-weight", 0},
                                     {"font-style", 0},
                                     {"font-family", 0},
                                     {"min-width", 0},
                                     {"max-width", 0},
                                     {"flex-shrink", 0},
                                     {"cursor", 0},
                                     {"outline", 0},
                                     {"outline-offset", 0}};

  enum { count = sizeof fields / sizeof *fields };

  static ZxUiFieldIndex index[(count + 31) / 32];
  ZxUiFields cursor = {0};
  const ZxUiField *field;
  char *out = NULL;
  while ((field = zx_ui_next_field(&cursor, props, index, fields, count))) {
    const char *name = field->name;
    ZxValue value = prop(r, props, name);
    if (value.type == ZX_VOID) {
      continue;
    }
    if (!strcmp(name, "color") && value.type == ZX_NUMBER) {
      char color[16];
      snprintf(color, sizeof color, "#%06x", (uint32_t)value.number & 0xffffff);
      declaration(&out, name, color);
      continue;
    }
    declaration(&out, name, zx_css_text(r, value));
  }
  ZxValue bg = prop(r, props, "bg");
  if (bg.type == ZX_NUMBER) {
    char color[16];
    snprintf(color, sizeof color, "#%06x", (uint32_t)bg.number & 0xffffff);
    declaration(&out, "background", color);
  } else if (bg.type != ZX_VOID) {
    declaration(&out, "background", zx_css_text(r, bg));
  }
  append_style(r, &out, prop(r, props, "style"));
  if (out && !*out) {
    free(out);
    return NULL;
  }
  return out;
}

CssAttribute *zx_css_attributes(ZxRuntime *r, ZxValue props, size_t *count) {
  CssAttribute *items = NULL;
  *count = 0;
  for (size_t i = 0; i < props.heap->length; i++) {
    const char *key = zx_css_text(r, props.heap->keys[i]);
    if (!strncmp(key, "on", 2) || !strcmp(key, "children") || !strcmp(key, "ref") ||
        !strcmp(key, "key") || !strcmp(key, "viewTransition") ||
        !strcmp(key, "viewTransitionTypes") || !strcmp(key, "portal") ||
        !strcmp(key, "preloadImages")) {
      continue;
    }
    ZxValue value = zx_ui_evaluate(props.heap->items[i]);
    /* Match the disabled state used by the control and :disabled. */
    if (value.type == ZX_FUNCTION && !strcmp(key, "disabled")) {
      value = zx_ui_evaluate(value);
    }
    if (value.type != ZX_STRING && value.type != ZX_NUMBER &&
        value.type != ZX_BOOLEAN) {
      continue;
    }
    int aria = !strncmp(key, "aria-", 5);
    if (value.type == ZX_BOOLEAN && !aria && !zx_truth(value)) {
      continue;
    }
    if (!strcmp(key, "htmlFor")) {
      key = "for";
    } else if (!strcmp(key, "className")) {
      key = "class";
    } else if (!strcmp(key, "defaultChecked")) {
      key = "checked";
    }
    const char *text = value.type == ZX_BOOLEAN && !aria ? "" : zx_css_text(r, value);
    if (!items) {
      items = css_storage_allocate(props.heap->length * sizeof *items);
    }
    items[(*count)++] = (CssAttribute){key, text};
  }
  return items;
}

void zx_css_flag(CssNode *node, const char *name, int present) {
  size_t count = 0;
  CssAttribute *items =
      css_storage_allocate((node->attribute_count + 1) * sizeof *items);
  for (size_t i = 0; i < node->attribute_count; i++) {
    if (strcmp(node->attributes[i].name, name)) {
      items[count++] = node->attributes[i];
    }
  }
  if (present) {
    items[count++] = (CssAttribute){name, ""};
  }
  node->attributes = items;
  node->attribute_count = count;
}
