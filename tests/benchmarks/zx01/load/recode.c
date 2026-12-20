/* Benchmark tool: write the unchanged graph of a historical ZX01 image in the
 * current compact encoding. Historical images carry feature word 0 and
 * four-byte instruction words; no reader accepts them any more. Function
 * ranges come from the historical inspector as "offset size" lines on
 * standard input. Every instruction goes through the production encoder in
 * wire.h, so the load study compares identical graphs. See README.md. */
#include "zx/wire.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char *in, *out;
static size_t in_size, out_size, out_capacity;

static void fail(const char *what, size_t at) {
  fprintf(stderr, "recode: %s at byte %zu\n", what, at);
  exit(1);
}

static void reserve(size_t n) {
  if (n > SIZE_MAX - out_size) {
    fail("output too large", out_size);
  }
  if (out_size + n > out_capacity) {
    size_t next = out_capacity ? out_capacity : 4096;
    while (next < out_size + n) {
      if (next > SIZE_MAX / 2) {
        fail("output too large", out_size);
      }
      next *= 2;
    }
    out = realloc(out, next);
    if (!out) {
      fail("out of memory", out_size);
    }
    out_capacity = next;
  }
}

static void put(const unsigned char *bytes, size_t n) {
  reserve(n);
  memcpy(out + out_size, bytes, n);
  out_size += n;
}

static void put_word(uint32_t value) {
  unsigned char bytes[4] = {(unsigned char)value, (unsigned char)(value >> 8),
                            (unsigned char)(value >> 16), (unsigned char)(value >> 24)};
  put(bytes, 4);
}

static void set_word(size_t at, uint32_t value) {
  out[at] = (unsigned char)value;
  out[at + 1] = (unsigned char)(value >> 8);
  out[at + 2] = (unsigned char)(value >> 16);
  out[at + 3] = (unsigned char)(value >> 24);
}

/* Read one word inside the current function range. */
static uint32_t take(size_t *at, size_t end) {
  if (*at > end || end - *at < 4) {
    fail("truncated function", *at);
  }
  uint32_t value = zx_image_word(in + *at);
  *at += 4;
  return value;
}

static void read_input(const char *path) {
  FILE *file = fopen(path, "rb");
  if (!file || fseek(file, 0, SEEK_END)) {
    fail("cannot open input", 0);
  }
  long length = ftell(file);
  if (length < 16 || fseek(file, 0, SEEK_SET)) {
    fail("input too short", 0);
  }
  in_size = (size_t)length;
  in = malloc(in_size);
  if (!in || fread(in, 1, in_size, file) != in_size || fclose(file)) {
    fail("cannot read input", 0);
  }
  uint32_t revision = zx_image_word(in + 4);
  if (memcmp(in, ZX_IMAGE_MAGIC, 4) ||
      (revision != ZX_IMAGE_VERSION && revision != ZX_IMAGE_REV_TYPES) ||
      zx_image_word(in + 8) != in_size || zx_image_word(in + 12) != 0) {
    fail("not a historical word-format ZX01 image", 0);
  }
}

static void function(size_t start, size_t end) {
  size_t length_at = out_size, at = start;
  put_word(0);
  for (int i = 0; i < 4; i++) {
    put_word(take(&at, end)); /* module, name, signature, captures */
  }
  uint32_t blocks = take(&at, end);
  put_word(blocks);
  uint32_t next = 0, *args = NULL, capacity = 0;
  for (uint32_t b = 0; b < blocks; b++) {
    uint32_t parameters = take(&at, end);
    if (parameters > (end - at) / 4) {
      fail("truncated block parameters", at);
    }
    put_word(parameters);
    put(in + at, (size_t)parameters * 4);
    at += (size_t)parameters * 4;
    next += parameters;
    uint32_t count = take(&at, end);
    put_word(count);
    for (uint32_t i = 0; i < count; i++) {
      size_t header_at = at;
      uint32_t header = take(&at, end);
      uint32_t op = header & 255, type = (header >> 8) & 255, n = header >> 16;
      if (n == UINT16_MAX) {
        n = take(&at, end);
        if (n < UINT16_MAX) {
          fail("noncanonical historical count", header_at);
        }
      }
      if (n > (end - at) / 4) {
        fail("truncated operands", header_at);
      }
      if (n > capacity) {
        args = realloc(args, (size_t)n * sizeof *args);
        if (!args) {
          fail("out of memory", header_at);
        }
        capacity = n;
      }
      for (uint32_t j = 0; j < n; j++) {
        args[j] = take(&at, end);
      }
      size_t length = zx01_encode_instruction(NULL, 0, op, type, args, n, next);
      if (!length) {
        fail("instruction has no compact encoding", header_at);
      }
      reserve(length);
      if (zx01_encode_instruction(out + out_size, length, op, type, args, n, next) !=
          length) {
        fail("encoder disagreed with its own length", header_at);
      }
      out_size += length;
      next += type != 0;
    }
    static const unsigned char zero = 0;
    while (out_size % 4) {
      put(&zero, 1);
    }
  }
  free(args);
  if (at != end) {
    fail("function size mismatch", at);
  }
  size_t length = out_size - length_at - 4;
  if (length > UINT32_MAX) {
    fail("function too large", start);
  }
  set_word(length_at, (uint32_t)length);
}

int main(int argc, char **argv) {
  if (argc != 3) {
    fprintf(stderr, "Usage: %s HISTORICAL.bin OUTPUT.zx < offset-size-lines\n",
            argv[0]);
    return 2;
  }
  read_input(argv[1]);
  size_t last = 0, offset, size, functions = 0;
  while (scanf("%zu %zu", &offset, &size) == 2) {
    if (offset < last || size % 4 || offset > in_size || size > in_size - offset) {
      fail("invalid function range", offset);
    }
    put(in + last, offset - last);
    function(offset, offset + size);
    last = offset + size;
    functions++;
  }
  if (!feof(stdin) || !functions) {
    fail("expected offset and size lines", last);
  }
  put(in + last, in_size - last);
  if (out_size > UINT32_MAX) {
    fail("image too large", out_size);
  }
  set_word(8, (uint32_t)out_size);
  set_word(12, ZX01_FEATURES);
  FILE *file = fopen(argv[2], "wb");
  if (!file || fwrite(out, 1, out_size, file) != out_size || fclose(file)) {
    fail("cannot write output", 0);
  }
  free(in);
  free(out);
  return 0;
}
