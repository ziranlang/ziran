#ifndef ZIRAN_UI_BUILDER_H
#define ZIRAN_UI_BUILDER_H

#include "zx/runtime.h"

typedef struct {
  const char *name;
  ZxValue value;
} ZxUiProperty;

/* Build the same element value as an intrinsic TSX element. Properties and
   children can be closures evaluated by the UI host on each refresh. */
static inline ZxValue zx_ui_element(ZxRuntime *r, const char *tag,
                                    const ZxUiProperty *properties, size_t count,
                                    const ZxValue *children, size_t child_count) {
  ZxValue props = zx_object(r, NULL, NULL, 0);
  for (size_t i = 0; i < count; i++) {
    zx_set(r, props, zx_utf8(r, properties[i].name), properties[i].value);
  }
  ZxValue keys[] = {zx_utf8(r, "tag"), zx_utf8(r, "props"), zx_utf8(r, "children")};
  ZxValue values[] = {zx_utf8(r, tag), props, zx_array(r, children, child_count)};
  return zx_object(r, keys, values, 3);
}

#endif
