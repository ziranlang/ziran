/* Compiled only inside the pinned benchmark archive. The production loader
   rejects this experiment's nonzero feature word before reading any records. */
#include "packed.c"

#include "bench-decode.h"

static void bench_read(Reader *in, BenchInstruction *item) {
  size_t used, capacity = sizeof item->local / sizeof *item->local;
  item->words = item->local;
  for (;;) {
    ZxpStatus status =
        bench_decode(in->data + in->at, in->length - in->at, item, capacity, &used);
    if (status == ZXP_OK) {
      in->at += used;
      return;
    }
    if (status != ZXP_OUTPUT_FULL || capacity > SIZE_MAX / 2 / sizeof(uint32_t)) {
      zx_error("packed instruction at %zu: %s", in->at, zxp_status_name(status));
    }
    if (item->words != item->local) {
      free(item->words);
    }
    capacity *= 2;
    item->words = alloc(capacity, sizeof(uint32_t));
  }
}

static void bench_free(BenchInstruction *item) {
  if (item->words != item->local) {
    free(item->words);
  }
}

static void bench_pad(Reader *in) {
  while (in->at % 4) {
    if (in->at == in->length || in->data[in->at++] != 0) {
      zx_error("invalid packed block padding");
    }
  }
}

static size_t bench_limit(Reader *in, size_t start) {
  if (start < 4 || start > in->length) {
    zx_error("invalid packed function offset");
  }
  uint32_t length = zx_image_word(in->data + start - 4);
  if (length < 32 || length % 4 || length > in->length - start) {
    zx_error("invalid packed function length");
  }
  return start + length;
}

static void bench_end(Reader *in) {
  if (in->at != in->length) {
    zx_error("packed function length mismatch");
  }
}
