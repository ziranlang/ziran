#include "runtime.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

ZxValue zx_resource(ZxRuntime *r, uint32_t index) {
  if (index >= r->program.resource_count) {
    zx_error("invalid resource reference");
  }
  ZxResource *resource = &r->program.resources[index];
  if (resource->value.type == ZX_VOID) {
    char url[48];
    snprintf(url, sizeof url, "ziran-resource:%u", index);
    ZxValue keys[] = {zx_utf8(r, "__ziranResource"), zx_utf8(r, "mime"),
                      zx_utf8(r, "url")};
    ZxValue values[] = {zx_number(index), zx_utf8(r, resource->mime), zx_utf8(r, url)};
    resource->value = zx_object(r, keys, values, 3);
  }
  return resource->value;
}

uint32_t zx_resource_append(ZxRuntime *r, const char *mime, unsigned char *bytes,
                            size_t length) {
  ZxProgram *p = &r->program;
  ZxResource *grown = realloc(p->resources, (p->resource_count + 1) * sizeof *grown);
  if (!grown) {
    zx_error("cannot add a resource");
  }
  p->resources = grown;
  size_t size = strlen(mime) + 1;
  char *copy = malloc(size);
  if (!copy) {
    zx_error("cannot add a resource");
  }
  memcpy(copy, mime, size);
  p->resources[p->resource_count] =
      (ZxResource){.mime = copy, .bytes = bytes, .length = length, .value = zx_void()};
  return p->resource_count++;
}

int zx_image_provider(ZxRuntime *r, ZxImageSource load,
                      void (*result)(void *, int, int), void *host) {
  for (int i = 0; i < ZX_IMAGE_PROVIDERS; i++) {
    if (!r->image_providers[i].load) {
      r->image_providers[i] = (ZxImageProvider){load, result, host};
      return i * ZX_IMAGE_SPAN;
    }
  }
  zx_error("too many image providers");
}

void zx_image_provider_close(ZxRuntime *r, void *host) {
  for (int i = 0; i < ZX_IMAGE_PROVIDERS; i++) {
    if (r->image_providers[i].host == host) {
      r->image_providers[i] = (ZxImageProvider){0};
    }
  }
}

const ZxImageProvider *zx_image_provider_for(ZxRuntime *r, int id) {
  int index = id / ZX_IMAGE_SPAN;
  if (id < 1 || index >= ZX_IMAGE_PROVIDERS || id % ZX_IMAGE_SPAN == 0 ||
      !r->image_providers[index].load) {
    return NULL;
  }
  return &r->image_providers[index];
}
