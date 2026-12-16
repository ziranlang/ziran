#include "../../../modules/http/multipart.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
  ZxMultipart out = {0};
  const unsigned char payload[] = {0, 128, 255, '\r', '\n'};
  zx_multipart_begin(&out, "test-boundary", "field\n\"", "café.bin",
                     "application/octet-stream");
  zx_multipart_header(&out, "X-Part", "yes");
  zx_multipart_body(&out, payload, sizeof payload);
  zx_multipart_end(&out, "test-boundary");
  assert(!out.failed);
  fwrite(out.data, 1, out.length, stdout);
  free(out.data);
  return 0;
}
