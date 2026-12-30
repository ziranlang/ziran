#include "c_service.h"
#include <string.h>

int32_t zx_c_service_v1(const char *request, uint32_t size, char *reply,
                        uint32_t capacity) {
  if (size > capacity) {
    return -1;
  }
  memcpy(reply, request, size);
  return (int32_t)size;
}
