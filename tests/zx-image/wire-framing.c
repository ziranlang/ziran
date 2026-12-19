/* Independent framing consumer of the current wire definitions, not an engine
 * or a substitute for the semantic verifier. See wire-framing.md. */
#include "zx/wire.h"
#include <stdio.h>
#include <stdlib.h>

static const unsigned char *data;
static size_t length, at, first_instruction, first_padding;
static size_t first_load, first_store, first_memory;
static uint32_t texts, signatures, modules, functions, instructions;

static void require(int condition) {
  if (!condition) {
    fprintf(stderr, "invalid wire framing at byte %zu\n", at);
    exit(1);
  }
}

static uint32_t word(void) {
  require(at <= length && length - at >= 4);
  uint32_t value = zx_image_word(data + at);
  at += 4;
  return value;
}

static void words(uint32_t count) {
  require(count <= (length - at) / 4);
  at += (size_t)count * 4;
}

static uint32_t vector(uint32_t minimum) {
  uint32_t count = word();
  require(count <= (length - at) / minimum);
  return count;
}

static uint32_t index_of(uint32_t count) {
  uint32_t value = word();
  require(value < count);
  return value;
}

static void optional_index(uint32_t count) {
  uint32_t value = word();
  require(value == UINT32_MAX || value < count);
}

static void type(void) {
  uint32_t value = word();
  switch (value) {
#define KNOWN_TYPE(name, id, spelling)                                                 \
  case ZX01_##name:                                                                    \
    return;
    ZX01_TYPES(KNOWN_TYPE)
#undef KNOWN_TYPE
  default:
    require(0);
  }
}

static void blob(uint32_t width) {
  uint32_t count = word();
  require(count <= (length - at) / width);
  at += (size_t)count * width;
  while (at % 4) {
    require(at < length);
    if (!first_padding) {
      first_padding = at;
    }
    require(data[at++] == 0);
  }
}

static void descriptor(void) {
  uint32_t tag = word();
  require(!(tag >> 16));
  switch (tag) {
  case ZX_TYPE_SCALAR:
  case ZX_TYPE_ARRAY:
  case ZX_TYPE_NAMED:
    words(1);
    break;
  case ZX_TYPE_ALIAS:
  case ZX_TYPE_LITERAL:
    words(2);
    break;
  case ZX_TYPE_OBJECT: {
    word();
    uint32_t fields = vector(12);
    for (uint32_t i = 0; i < fields; i++) {
      words(3);
    }
    break;
  }
  case ZX_TYPE_FUNCTION: {
    uint32_t parameters = vector(4);
    words(parameters);
    word(); /* result descriptor */
    uint32_t flags = word();
    if (flags & ZX_TYPE_FN_PARAM_FLAGS) {
      word();
    }
    break;
  }
  case ZX_TYPE_UNION: {
    uint32_t members = vector(4);
    words(members);
    break;
  }
  default:
    require(0);
  }
}

static void instruction(void) {
  size_t start = at;
  if (!first_instruction) {
    first_instruction = at;
  }
  uint32_t header = word(), op = header & 255, result = (header >> 8) & 255;
  uint32_t count = header >> 16;
  switch (op) {
#define KNOWN_OPERATION(name, id, spelling)                                            \
  case ZX01_##name:                                                                    \
    break;
    ZX01_OPERATIONS(KNOWN_OPERATION)
#undef KNOWN_OPERATION
  default:
    require(0);
  }
  switch (result) {
#define KNOWN_TYPE(name, id, spelling)                                                 \
  case ZX01_##name:                                                                    \
    break;
    ZX01_TYPES(KNOWN_TYPE)
#undef KNOWN_TYPE
  default:
    require(0);
  }
  if (count == UINT16_MAX) {
    count = word();
    require(count >= UINT16_MAX);
  }
  require(header == zx_instruction_header(op, result, count));
  /* These shape rules are shared with the current semantic reader. Values,
   * address types and SSA are still that reader's responsibility. */
  require(count <= (length - at) / 4);
  if (op == ZX01_LOAD) {
    require(count == 2);
    uint32_t kind = zx_image_word(data + at);
    require(kind < ZX_LOAD_KINDS && result == zx01_load_type(kind));
    if (!first_load) {
      first_load = start;
    }
  } else if (op == ZX01_STORE) {
    require(count == 3 && result == ZX01_VOID);
    require(zx_image_word(data + at) < ZX_STORE_KINDS);
    if (!first_store) {
      first_store = start;
    }
  } else if (op == ZX01_MEMORY) {
    require(count > 0);
    uint32_t types[3], expected_result;
    uint32_t operands =
        zx01_memory_shape(zx_image_word(data + at), types, &expected_result);
    require(operands && count == operands + 1 && result == expected_result);
    if (!first_memory) {
      first_memory = start;
    }
  }
  words(count);
  require(instructions != UINT32_MAX);
  instructions++;
}

static void scan(void) {
  require(zx_image_is_current(data, length));
  uint32_t revision = zx_image_word(data + 4);
  at = ZX_IMAGE_HEADER_SIZE;
  texts = vector(4);
  for (uint32_t i = 0; i < texts; i++) {
    blob(2);
  }
  uint32_t bytes = vector(4);
  for (uint32_t i = 0; i < bytes; i++) {
    blob(1);
  }
  signatures = vector(12);
  for (uint32_t i = 0; i < signatures; i++) {
    uint32_t parameters = vector(4);
    for (uint32_t j = 0; j < parameters; j++) {
      type();
    }
    type();
    word(); /* calling convention */
  }
  if (revision == ZX_IMAGE_REV_TYPES) {
    uint32_t count = vector(8);
    for (uint32_t i = 0; i < count; i++) {
      descriptor();
    }
  }
  uint32_t imports = vector(16);
  for (uint32_t i = 0; i < imports; i++) {
    index_of(texts);
    index_of(texts);
    index_of(texts);
    index_of(signatures);
  }
  modules = vector(20);
  uint32_t *initializers = calloc(modules, sizeof *initializers);
  uint32_t *slots = calloc(modules, sizeof *slots);
  require(!modules || (initializers && slots));
  for (uint32_t i = 0; i < modules; i++) {
    index_of(texts);
    initializers[i] = word();
    uint32_t dependencies = vector(4);
    for (uint32_t j = 0; j < dependencies; j++) {
      index_of(modules);
    }
    slots[i] = vector(4);
    for (uint32_t j = 0; j < slots[i]; j++) {
      type();
    }
    uint32_t exports = vector(12);
    for (uint32_t j = 0; j < exports; j++) {
      index_of(texts);
      index_of(slots[i]);
      word(); /* public descriptor */
    }
  }
  functions = vector(32);
  for (uint32_t i = 0; i < modules; i++) {
    require(initializers[i] < functions);
  }
  for (uint32_t i = 0; i < functions; i++) {
    uint32_t owner = index_of(modules);
    for (uint32_t j = 0; j < modules; j++) {
      if (initializers[j] == i) {
        require(owner == j);
      }
    }
    index_of(texts);
    index_of(signatures);
    word(); /* captures */
    uint32_t blocks = vector(12);
    for (uint32_t j = 0; j < blocks; j++) {
      uint32_t parameters = vector(4);
      for (uint32_t k = 0; k < parameters; k++) {
        type();
      }
      uint32_t operations = vector(4);
      for (uint32_t k = 0; k < operations; k++) {
        instruction();
      }
    }
  }
  uint32_t resources = vector(8);
  for (uint32_t i = 0; i < resources; i++) {
    index_of(texts);
    index_of(bytes);
  }
  uint32_t root = index_of(modules);
  optional_index(slots[root]);
  optional_index(slots[root]);
  uint32_t locations = vector(28);
  for (uint32_t i = 0; i < locations; i++) {
    index_of(functions);
    words(2);
    index_of(texts);
    words(2);
    uint32_t bindings = vector(8);
    for (uint32_t j = 0; j < bindings; j++) {
      index_of(texts);
      word();
    }
  }
  require(at == length);
  free(initializers);
  free(slots);
}

int main(int argc, char **argv) {
  if (argc != 2) {
    return 2;
  }
  FILE *file = fopen(argv[1], "rb");
  if (!file || fseek(file, 0, SEEK_END)) {
    return 2;
  }
  long size = ftell(file);
  if (size < 0 || (unsigned long)size > UINT32_MAX || fseek(file, 0, SEEK_SET)) {
    return 2;
  }
  length = (size_t)size;
  unsigned char *buffer = malloc(length ? length : 1);
  if (!buffer || fread(buffer, 1, length, file) != length || fclose(file)) {
    return 2;
  }
  data = buffer;
  scan();
  printf("{\"modules\":%u,\"functions\":%u,\"instructions\":%u,"
         "\"instruction\":%zu,\"padding\":%zu,\"load\":%zu,\"store\":%zu,\"memory\":%"
         "zu}\n",
         modules, functions, instructions, first_instruction, first_padding, first_load,
         first_store, first_memory);
  free(buffer);
  return 0;
}
