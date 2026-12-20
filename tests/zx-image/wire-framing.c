/* Independent framing consumer of the current wire definitions, not an engine
 * or a substitute for the semantic verifier. See wire-framing.md. */
#include "zx/descriptors.h"
#include "zx/ssa.h"
#include "zx/capabilities.h"
#include <stdio.h>
#include <stdlib.h>

static const unsigned char *data;
static size_t length, at, first_instruction, first_padding;
static size_t first_load, first_store, first_memory;
static uint32_t texts, signatures, modules, functions, instructions, imports;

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

static uint32_t type(void) {
  uint32_t value = word();
  switch (value) {
#define KNOWN_TYPE(name, id, spelling)                                                 \
  case ZX01_##name:                                                                    \
    return value;
    ZX01_TYPES(KNOWN_TYPE)
#undef KNOWN_TYPE
  default:
    require(0);
  }
  return 0;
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

typedef struct {
  uint32_t value, block, available, type;
} SsaUse;

typedef struct {
  uint32_t block, type;
} SsaDefinition;

typedef struct {
  ZxSsaBlock *flow;
  uint32_t *parameters, *arguments;
  SsaDefinition *definitions;
  SsaUse *uses;
  uint32_t blocks, block, defined, definition_capacity, used, use_capacity;
} SsaScan;

static void *reserve(void *pointer, uint32_t count, uint32_t *capacity, size_t width) {
  if (count == *capacity) {
    require(count < UINT32_MAX / 2);
    uint32_t next = count ? count * 2 : 16;
    require(width <= SIZE_MAX / next);
    pointer = realloc(pointer, (size_t)next * width);
    require(pointer != NULL);
    *capacity = next;
  }
  return pointer;
}

static void definition(SsaScan *s, uint32_t type) {
  s->definitions = reserve(s->definitions, s->defined, &s->definition_capacity,
                           sizeof *s->definitions);
  s->definitions[s->defined++] = (SsaDefinition){s->block, type};
}

static void typed_use(SsaScan *s, uint32_t value, uint32_t type) {
  s->uses = reserve(s->uses, s->used, &s->use_capacity, sizeof *s->uses);
  s->uses[s->used++] = (SsaUse){value, s->block, s->defined, type};
}

static void use(SsaScan *s, uint32_t value) {
  typed_use(s, value, UINT32_MAX);
}

static uint32_t operand(const unsigned char *a, uint32_t i) {
  return zx_image_word(a + (size_t)i * 4);
}

static void edge(SsaScan *s, const unsigned char *a, uint32_t n) {
  require(n >= 2 && operand(a, 1) == n - 2);
  ZxSsaBlock *b = &s->flow[s->block];
  require(b->count < 2);
  s->arguments[(size_t)s->block * 2 + b->count] = n - 2;
  b->edges[b->count++] = operand(a, 0);
  for (uint32_t i = 2; i < n; i++) {
    use(s, operand(a, i));
  }
}

/* Only neutral wire operand roles live here. Intrinsic selectors retain
 * their existing production-only semantic validation; do not duplicate the
 * compiler/runtime policy table in this independent consumer. */
static void references(SsaScan *s, uint32_t op, const unsigned char *a, uint32_t n) {
  uint32_t first = 0, last = n;
  switch (op) {
  case ZX01_CONST:
  case ZX01_STRING:
  case ZX01_UNDEFINED:
  case ZX01_NULL:
  case ZX01_GLOBAL_GET:
  case ZX01_CAPTURE:
  case ZX01_RESOURCE:
  case ZX01_HOST_BIND:
  case ZX01_LINE:
  case ZX01_DEBUG_INFO:
  case ZX01_ENV_CELL:
  case ZX01_INTRINSIC:
    return;
  case ZX01_CONVERT:
  case ZX01_COMPARE:
  case ZX01_CLOSURE:
  case ZX01_CALL:
    require(n >= 1);
    first = 1;
    break;
  case ZX01_LOAD:
    typed_use(s, operand(a, 1), ZX01_I32);
    return;
  case ZX01_STORE:
    typed_use(s, operand(a, 1), ZX01_I32);
    typed_use(s, operand(a, 2), zx01_store_type(operand(a, 0)));
    return;
  case ZX01_MEMORY: {
    uint32_t types[3], result;
    uint32_t count = zx01_memory_shape(operand(a, 0), types, &result);
    for (uint32_t i = 0; i < count; i++) {
      typed_use(s, operand(a, i + 1), types[i]);
    }
    return;
  }
  case ZX01_GLOBAL_SET:
    require(n == 3);
    first = 2;
    break;
  case ZX01_ARGUMENT:
  case ZX01_REST:
    require(n == 2);
    last = 1;
    break;
  case ZX01_DEBUG_SCOPE:
    require(n >= 2 && !(n & 1));
    for (uint32_t i = 3; i < n; i += 2) {
      use(s, operand(a, i));
    }
    return;
  case ZX01_JUMP:
  case ZX01_SCOPE_EXIT:
    require(op != ZX01_SCOPE_EXIT || s->block != 0);
    edge(s, a, n);
    return;
  case ZX01_BRANCH: {
    require(n >= 5);
    uint32_t yes = operand(a, 2);
    require(yes <= n - 5);
    use(s, operand(a, 0));
    edge(s, a + 4, yes + 2);
    edge(s, a + (size_t)(yes + 3) * 4, n - yes - 3);
    return;
  }
  case ZX01_RETURN:
    require(n <= 1);
    break;
  default:
    break;
  }
  for (uint32_t i = first; i < last; i++) {
    use(s, operand(a, i));
  }
}

static void instruction(SsaScan *s, int last) {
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
  /* Memory shapes and operand types use the shared wire schema; typed SSA
   * references are checked after all block declarations are available. */
  require(count <= (length - at) / 4);
  require((op >= ZX01_JUMP) == last && (op < ZX01_JUMP || result == ZX01_VOID));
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
  if (op == ZX01_HOST_BIND) {
    require(count == 1 &&
            zx_capability_reference(zx_image_word(data + at), imports, count, result));
  }
  references(s, op, data + at, count);
  if (result != ZX01_VOID) {
    definition(s, result);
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
  ZxWireText *wire_texts = calloc(texts, sizeof *wire_texts);
  require(!texts || wire_texts != NULL);
  for (uint32_t i = 0; i < texts; i++) {
    size_t start = at;
    blob(2);
    wire_texts[i] = (ZxWireText){data + start + 4, zx_image_word(data + start)};
  }
  uint32_t bytes = vector(4);
  for (uint32_t i = 0; i < bytes; i++) {
    blob(1);
  }
  signatures = vector(12);
  size_t *wire_signatures = calloc(signatures, sizeof *wire_signatures);
  require(!signatures || wire_signatures != NULL);
  for (uint32_t i = 0; i < signatures; i++) {
    wire_signatures[i] = at;
    uint32_t parameters = vector(4);
    for (uint32_t j = 0; j < parameters; j++) {
      type();
    }
    type();
    word(); /* calling convention */
  }
  ZxDescriptors descriptors;
  int descriptors_ok =
      zx_descriptors_read(&descriptors, data, length, at, revision, texts);
  at = descriptors.at;
  if (!descriptors_ok) {
    zx_descriptors_dispose(&descriptors);
    require(0);
  }
  ZxCapabilities capabilities;
  int capabilities_ok = zx_capabilities_read(
      &capabilities, data, length, at, wire_texts, texts, wire_signatures, signatures);
  at = capabilities.at;
  imports = capabilities.count;
  zx_capabilities_dispose(&capabilities);
  free(wire_texts);
  free(wire_signatures);
  require(capabilities_ok);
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
      require(zx_descriptors_export(&descriptors, revision, word()));
    }
  }
  zx_descriptors_dispose(&descriptors);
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
    SsaScan s = {0};
    s.blocks = vector(12);
    require(s.blocks > 0);
    s.flow = calloc(s.blocks, sizeof *s.flow);
    s.parameters = calloc(s.blocks, sizeof *s.parameters);
    s.arguments = calloc(s.blocks, 2 * sizeof *s.arguments);
    require(s.flow && s.parameters && s.arguments);
    for (s.block = 0; s.block < s.blocks; s.block++) {
      uint32_t parameters = vector(4);
      s.parameters[s.block] = parameters;
      for (uint32_t k = 0; k < parameters; k++) {
        definition(&s, type());
      }
      uint32_t operations = vector(4);
      require(operations > 0);
      for (uint32_t k = 0; k < operations; k++) {
        instruction(&s, k + 1 == operations);
      }
    }
    const char *error;
    ZxSsaDominator *dom = zx_ssa_dominators(s.flow, s.blocks, &error);
    require(dom != NULL);
    for (uint32_t j = 0; j < s.blocks; j++) {
      for (uint32_t k = 0; k < s.flow[j].count; k++) {
        require(s.arguments[(size_t)j * 2 + k] == s.parameters[s.flow[j].edges[k]]);
      }
    }
    for (uint32_t j = 0; j < s.used; j++) {
      SsaUse u = s.uses[j];
      require(u.value < s.defined &&
              zx_ssa_use(dom, s.blocks, s.definitions[u.value].block, u.block, u.value,
                         u.available));
      require(u.type == UINT32_MAX || s.definitions[u.value].type == u.type);
    }
    free(dom);
    free(s.flow);
    free(s.parameters);
    free(s.arguments);
    free(s.definitions);
    free(s.uses);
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
  if (argc == 2 && !strcmp(argv[1], "--help")) {
    printf("Usage: %s IMAGE.zx\n"
           "Check ZX01 revision 1/2 framing, descriptors, neutral SSA, import\n"
           "declarations and memory operand types; print a JSON layout.\n"
           "Exit: 0 checked, 1 malformed, 2 usage or file I/O error.\n"
           "Intrinsic roles, general call/type agreement and provider availability\n"
           "remain unchecked. Passing does not authorize execution.\n",
           argv[0]);
    return 0;
  }
  if (argc != 2) {
    fprintf(stderr, "Usage: %s IMAGE.zx (or --help)\n", argv[0]);
    return 2;
  }
  FILE *file = fopen(argv[1], "rb");
  if (!file || fseek(file, 0, SEEK_END)) {
    fprintf(stderr, "cannot open or seek image: %s\n", argv[1]);
    return 2;
  }
  long size = ftell(file);
  if (size < 0 || (unsigned long)size > UINT32_MAX || fseek(file, 0, SEEK_SET)) {
    fprintf(stderr, "cannot size or rewind image: %s\n", argv[1]);
    return 2;
  }
  length = (size_t)size;
  unsigned char *buffer = malloc(length ? length : 1);
  if (!buffer || fread(buffer, 1, length, file) != length || fclose(file)) {
    fprintf(stderr, "cannot allocate, read or close image: %s\n", argv[1]);
    return 2;
  }
  data = buffer;
  scan();
  printf("{\"scope\":\"wire-framing-descriptors-ssa-capabilities-memory\","
         "\"semantic_complete\":false,\"revision\":%u,"
         "\"modules\":%u,\"functions\":%u,\"instructions\":%u,"
         "\"instruction\":%zu,\"padding\":%zu,\"load\":%zu,\"store\":%zu,\"memory\":%"
         "zu}\n",
         zx_image_word(data + 4), modules, functions, instructions, first_instruction,
         first_padding, first_load, first_store, first_memory);
  free(buffer);
  return 0;
}
