#include "runtime.h"

#include <stdlib.h>
#include <string.h>

ZxValue zx_resource(ZxRuntime *r, uint32_t index) {
  if (index >= r->program.resource_count) {
    zx_error("invalid resource reference");
  }
  ZxResource *resource = &r->program.resources[index];
  if (resource->value.type == ZX_VOID) {
    ZxValue keys[] = {zx_utf8(r, "__ziranResource"), zx_utf8(r, "mime")};
    ZxValue values[] = {zx_number(index), zx_utf8(r, resource->mime)};
    resource->value = zx_object(r, keys, values, 2);
  }
  return resource->value;
}

uint32_t zx_resource_append(ZxRuntime *r, const char *mime, unsigned char *bytes,
                            size_t length) {
  ZxProgram *p = &r->program;
  ZxResource *grown = realloc(p->resources, (p->resource_count + 1) * sizeof *grown);
  char *copy = strdup(mime);
  if (!grown || !copy) {
    zx_error("cannot add a resource");
  }
  p->resources = grown;
  p->resources[p->resource_count] =
      (ZxResource){.mime = copy, .bytes = bytes, .length = length, .value = zx_void()};
  return p->resource_count++;
}
