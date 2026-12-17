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
  memset(css_text_cache, 0, sizeof css_text_cache);
  reset_storage(&css_storage[css_frame], release);
  if (release) {
    reset_storage(&css_storage[css_frame ^ 1], 1);
  }
  css_storage_current = NULL;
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

char *zx_css_inline(ZxRuntime *r, ZxValue props) {
  /* HTML attributes are presentational hints below the author cascade.
   * Only JSX treats properties such as width as inline declarations. */
  if (zx_ui_is_site()) {
    ZxValue style = prop(r, props, "style");
    return style.type == ZX_VOID ? NULL : zx_to_utf8(r, style);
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
  ZxValue value = prop(r, props, "style");
  if (value.type != ZX_VOID) {
    const char *text = zx_css_text(r, value);
    size_t a = out ? strlen(out) : 0, b = strlen(text);
    char *next = realloc(out, a + b + 1);
    if (!next) {
      zx_error("out of memory");
    }
    out = next;
    memcpy(out + a, text, b + 1);
  }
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
