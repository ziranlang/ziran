#include "runtime.h"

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
