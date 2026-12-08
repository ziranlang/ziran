#include "styles.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static ZxValue evaluate(ZxRuntime *r, ZxValue value) {
  return value.type == ZX_FUNCTION ? zx_call(r, value, NULL, 0) : value;
}

static ZxValue prop(ZxRuntime *r, ZxValue props, const char *name) {
  return evaluate(r, zx_get(r, props, zx_utf8(r, name)));
}

static void declaration(char **text, const char *name, const char *value) {
  size_t used = strlen(*text), a = strlen(name), b = strlen(value);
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
  static const char *names[] = {
      "margin",      "padding",    "width",          "height",          "color",
      "font-size",   "display",    "flex-direction", "justify-content", "align-items",
      "gap",         "flex-grow",  "border-radius",  "border",          "border-color",
      "font-weight", "font-style", "font-family",    "min-width",       "max-width",
      "flex-shrink", "cursor",     "outline",        "outline-offset"};
  char *out = strdup("");
  if (!out) {
    zx_error("out of memory");
  }
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    ZxValue value = prop(r, props, names[i]);
    if (value.type == ZX_VOID) {
      continue;
    }
    if (!strcmp(names[i], "color") && value.type == ZX_NUMBER) {
      char color[16];
      snprintf(color, sizeof color, "#%06x", (uint32_t)value.number & 0xffffff);
      declaration(&out, names[i], color);
      continue;
    }
    char *text = zx_to_utf8(r, value);
    declaration(&out, names[i], text);
    free(text);
  }
  ZxValue bg = prop(r, props, "bg");
  if (bg.type == ZX_NUMBER) {
    char color[16];
    snprintf(color, sizeof color, "#%06x", (uint32_t)bg.number & 0xffffff);
    declaration(&out, "background", color);
  } else if (bg.type != ZX_VOID) {
    char *text = zx_to_utf8(r, bg);
    declaration(&out, "background", text);
    free(text);
  }
  ZxValue value = prop(r, props, "style");
  if (value.type != ZX_VOID) {
    char *text = zx_to_utf8(r, value);
    size_t a = strlen(out), b = strlen(text);
    char *next = realloc(out, a + b + 1);
    if (!next) {
      zx_error("out of memory");
    }
    out = next;
    memcpy(out + a, text, b + 1);
    free(text);
  }
  if (!*out) {
    free(out);
    return NULL;
  }
  return out;
}

CssAttribute *zx_css_attributes(ZxRuntime *r, ZxValue props, size_t *count) {
  CssAttribute *items = calloc(props.heap->length + 1, sizeof *items);
  if (!items) {
    zx_error("out of memory");
  }
  *count = 0;
  for (size_t i = 0; i < props.heap->length; i++) {
    char *key = zx_to_utf8(r, props.heap->keys[i]);
    if (!strncmp(key, "on", 2) || !strcmp(key, "children")) {
      free(key);
      continue;
    }
    ZxValue value = evaluate(r, props.heap->items[i]);
    if (value.type != ZX_STRING && value.type != ZX_NUMBER &&
        value.type != ZX_BOOLEAN) {
      free(key);
      continue;
    }
    if (value.type == ZX_BOOLEAN && strncmp(key, "aria-", 5) && !zx_truth(value)) {
      free(key);
      continue;
    }
    if (!strcmp(key, "htmlFor")) {
      free(key);
      key = strdup("for");
    } else if (!strcmp(key, "className")) {
      free(key);
      key = strdup("class");
    } else if (!strcmp(key, "defaultChecked")) {
      free(key);
      key = strdup("checked");
    }
    if (!key) {
      zx_error("out of memory");
    }
    char *text = value.type == ZX_BOOLEAN && strncmp(key, "aria-", 5)
                     ? strdup("")
                     : zx_to_utf8(r, value);
    if (!text) {
      zx_error("out of memory");
    }
    items[(*count)++] = (CssAttribute){key, text};
  }
  return items;
}

void zx_css_attributes_free(CssAttribute *attributes, size_t count) {
  for (size_t i = 0; i < count; i++) {
    free((char *)attributes[i].name);
    free((char *)attributes[i].value);
  }
  free(attributes);
}
