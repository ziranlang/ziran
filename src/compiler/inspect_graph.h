/* Included by inspect.c. Walk only the immutable image that the loader has
   just verified. Execution IR has already lost block arguments, discarded
   boxes and rewritten some calls, so it cannot reconstruct these records. */
#include "../zx/ops01.h"

typedef struct {
  const unsigned char *bytes;
  size_t at, end;
} GraphReader;

static uint32_t graph_word(GraphReader *g) {
  if (g->end - g->at < 4) {
    zx_error("missing ZX01 inspection record at byte %zu", g->at);
  }
  g->at += 4;
  return zx_image_word(g->bytes + g->at - 4);
}

#define ZX01_NAME(symbol, id, mnemonic) [id] = mnemonic,

static const char *graph_type(uint32_t type) {
  static const char *const names[] = {ZX01_TYPES(ZX01_NAME)};
  if (type >= sizeof names / sizeof *names || !names[type]) {
    zx_error("unknown ZX01 inspection type %u", type);
  }
  return names[type];
}

static const char *graph_op(uint32_t op) {
  static const char *const names[] = {ZX01_OPERATIONS(ZX01_NAME)};
  if (op >= sizeof names / sizeof *names || !names[op]) {
    zx_error("unknown ZX01 inspection opcode %u", op);
  }
  return names[op];
}

#undef ZX01_NAME

static void graph_words(GraphReader *g, int types, uint32_t n) {
  putchar('[');
  for (uint32_t i = 0; i < n; i++) {
    uint32_t x = graph_word(g);
    if (i) {
      putchar(',');
    }
    if (types) {
      printf("\"%s\"", graph_type(x));
    } else {
      printf("%u", x);
    }
  }
  putchar(']');
}

static void graph_list(GraphReader *g, int types) {
  graph_words(g, types, graph_word(g));
}

static void graph_skip_words(GraphReader *g, uint32_t n) {
  for (uint32_t i = 0; i < n; i++) {
    graph_word(g);
  }
}

static void graph_pools(Driver *d, GraphReader *g, uint32_t version) {
  ZxProgram *p = &d->runtime->program;
  for (unsigned pool = 0; pool < 2; pool++) {
    fputs(pool ? "],\"bytes\":[" : "\"text\":[", stdout);
    uint32_t n = graph_word(g);
    for (uint32_t i = 0; i < n; i++) {
      if (i) {
        putchar(',');
      }
      uint32_t len = graph_word(g);
      if (pool) {
        printf("{\"offset\":%zu,\"size\":%u}", g->at, len);
      } else {
        string(d, stdout, p->strings[i], 1);
      }
      uint64_t span = ((uint64_t)len * (pool ? 1 : 2) + 3) & ~UINT64_C(3);
      if (span > g->end - g->at) {
        zx_error("invalid ZX01 inspection literal");
      }
      g->at += (size_t)span;
    }
  }
  fputs("],\"signatures\":[", stdout);
  uint32_t signatures = graph_word(g);
  for (uint32_t i = 0; i < signatures; i++) {
    printf("%s{\"parameters\":", i ? "," : "");
    graph_list(g, 1);
    uint32_t result = graph_word(g);
    printf(",\"result\":\"%s\",\"convention\":%u}", graph_type(result), graph_word(g));
  }
  if (version >= ZX_IMAGE_REV_TYPES) {
    /* Rev 2 internes the public type descriptor table here, self-delimiting
       by tag; the loader validated the entries, so the walk only skips
       them before reading the import table. */
    uint32_t entries = graph_word(g);
    for (uint32_t i = 0; i < entries; i++) {
      uint32_t tag = graph_word(g) & 0xffffu;
      if (tag == ZX_TYPE_SCALAR || tag == ZX_TYPE_ARRAY || tag == ZX_TYPE_NAMED) {
        graph_skip_words(g, 1);
      } else if (tag == ZX_TYPE_OBJECT) {
        graph_skip_words(g, 1);
        graph_skip_words(g, 3 * graph_word(g));
      } else if (tag == ZX_TYPE_FUNCTION) {
        graph_skip_words(g, 2 + graph_word(g));
      } else if (tag == ZX_TYPE_UNION) {
        graph_skip_words(g, graph_word(g));
      } else if (tag == ZX_TYPE_ALIAS || tag == ZX_TYPE_LITERAL) {
        graph_skip_words(g, 2);
      }
    }
  }
  fputs("],\"imports\":[", stdout);
  uint32_t imports = graph_word(g);
  for (uint32_t i = 0; i < imports; i++) {
    printf("%s{\"interface\":", i ? "," : "");
    string(d, stdout, p->strings[graph_word(g)], 1);
    fputs(",\"operation\":", stdout);
    string(d, stdout, p->strings[graph_word(g)], 1);
    fputs(",\"abiVersion\":", stdout);
    string(d, stdout, p->strings[graph_word(g)], 1);
    printf(",\"signature\":%u}", graph_word(g));
  }
  putchar(']');
}

/* A write site is evidence of an assignment, never proof that a mutable
   export keeps its initial value. Keep indirect slot reads explicit. */
typedef struct {
  uint32_t op, target, slot;
} GraphOrigin;

typedef struct GraphWrite {
  struct GraphWrite *previous;
  uint32_t function, block, instruction, value;
  GraphOrigin origin;
} GraphWrite;

typedef struct {
  uint32_t function, block, instruction, count;
  GraphOrigin *values;
  GraphWrite ***writes;
} GraphBody;

static void graph_instruction(Driver *d, GraphReader *g, GraphBody *body) {
  static const char *const intrinsics[] = {
#define ZX_INSTRUCTION(name, number, count, ...) [number] = #name,
#include "../zx/instructions.def"
#undef ZX_INSTRUCTION
  };
  size_t offset = g->at;
  uint32_t header = graph_word(g), op = header & 255, type = (header >> 8) & 255;
  uint32_t n = header >> 16;
  if (n == UINT16_MAX) {
    n = graph_word(g);
  }
  printf("%s{\"offset\":%zu,\"opcode\":%u,\"op\":\"%s\",\"type\":\"%s\",\"operands\":",
         body->instruction ? "," : "", offset, op, graph_op(op), graph_type(type));
  GraphReader args = *g;
  graph_words(g, 0, n);
  args.end = g->at;
  uint32_t first = n ? graph_word(&args) : 0;
  if (type) {
    GraphOrigin origin = {0};
    if (op == ZX01_HOST_BIND || op == ZX01_CLOSURE) {
      origin = (GraphOrigin){op, first, 0};
    } else if (op == ZX01_GLOBAL_GET) {
      origin = (GraphOrigin){op, first, graph_word(&args)};
    } else if ((op == ZX01_BOX || op == ZX01_UNBOX) && first < body->count) {
      origin = body->values[first];
    }
    printf(",\"result\":%u", body->count);
    body->values[body->count++] = origin;
  }
  if (op == ZX01_GLOBAL_SET) {
    uint32_t slot = graph_word(&args), value = graph_word(&args);
    GraphWrite **head = &body->writes[first][slot];
    GraphWrite *w = source_alloc(&d->arena, sizeof *w);
    *w = (GraphWrite){.previous = *head,
                      .function = body->function,
                      .block = body->block,
                      .instruction = body->instruction,
                      .value = value};
    if (value < body->count) {
      w->origin = body->values[value];
    }
    *head = w;
  } else if (op == ZX01_INTRINSIC) {
    printf(",\"intrinsic\":\"%s\"", intrinsics[first]);
  } else if (op == ZX01_LINE || op == ZX01_DEBUG_SCOPE) {
    printf(",\"line\":%u", first);
  } else if (op == ZX01_BRANCH || op == ZX01_JUMP || op == ZX01_SCOPE_EXIT) {
    int branch = op == ZX01_BRANCH;
    if (branch) {
      printf(",\"condition\":%u", first);
    }
    fputs(",\"edges\":[", stdout);
    for (int i = 0; i <= branch; i++) {
      uint32_t target = branch ? graph_word(&args) : first;
      printf("%s{\"target\":%u,\"arguments\":", i ? "," : "", target);
      graph_list(&args, 0);
      putchar('}');
    }
    putchar(']');
  }
  putchar('}');
}

static void graph_function(Driver *d, GraphReader *g, GraphBody *body) {
  uint32_t module = graph_word(g), name = graph_word(g);
  uint32_t signature = graph_word(g), captures = graph_word(g);
  printf("%s\n{\"module\":%u,\"name\":", body->function ? "," : "", module);
  string(d, stdout, d->runtime->program.strings[name], 1);
  printf(",\"signature\":%u,\"captures\":%u,\"blocks\":[", signature, captures);
  uint32_t blocks = graph_word(g);
  body->count = 0;
  for (body->block = 0; body->block < blocks; body->block++) {
    printf("%s{\"parameters\":[", body->block ? "," : "");
    uint32_t params = graph_word(g);
    for (uint32_t i = 0; i < params; i++) {
      printf("%s{\"id\":%u,\"type\":\"%s\"}", i ? "," : "", body->count,
             graph_type(graph_word(g)));
      body->values[body->count++] = (GraphOrigin){0};
    }
    fputs("],\"instructions\":[", stdout);
    uint32_t ops = graph_word(g);
    for (body->instruction = 0; body->instruction < ops; body->instruction++) {
      graph_instruction(d, g, body);
    }
    fputs("]}", stdout);
  }
  fputs("]}", stdout);
}

static void graph_module(Driver *d, GraphReader *g, GraphWrite ***all, uint32_t id) {
  GraphWrite **writes = all[id];
  uint32_t identity = graph_word(g), init = graph_word(g);
  printf("%s{\"identity\":", id ? "," : "");
  string(d, stdout, d->runtime->program.strings[identity], 1);
  printf(",\"initializer\":%u,\"dependencies\":", init);
  graph_list(g, 0);
  fputs(",\"globals\":", stdout);
  graph_list(g, 1);
  fputs(",\"exports\":[", stdout);
  uint32_t exports = graph_word(g);
  for (uint32_t i = 0; i < exports; i++) {
    uint32_t name = graph_word(g), slot = graph_word(g);
    uint32_t callable = graph_word(g);
    printf("%s{\"name\":", i ? "," : "");
    string(d, stdout, d->runtime->program.strings[name], 1);
    printf(",\"slot\":%u", slot);
    if (callable != UINT32_MAX) {
      printf(",\"signature\":%u", callable);
    }
    fputs(",\"writes\":[", stdout);
    for (GraphWrite *w = writes[slot]; w; w = w->previous) {
      printf("%s{\"function\":%u,\"block\":%u,\"instruction\":%u,\"value\":%u",
             w == writes[slot] ? "" : ",", w->function, w->block, w->instruction,
             w->value);
      GraphOrigin origin = w->origin;
      if (origin.op == ZX01_GLOBAL_GET) {
        printf(",\"fromGlobal\":{\"module\":%u,\"slot\":%u}", origin.target,
               origin.slot);
        /* C99 module initializers publish callbacks from private slots.
           Resolve just a single, unambiguous producer, never chase cycles. */
        GraphWrite *source = all[origin.target][origin.slot];
        if (source && !source->previous) {
          origin = source->origin;
        }
      }
      if (origin.op == ZX01_HOST_BIND || origin.op == ZX01_CLOSURE) {
        printf(",\"%s\":%u", origin.op == ZX01_HOST_BIND ? "import" : "body",
               origin.target);
      }
      putchar('}');
    }
    fputs("]}", stdout);
  }
  fputs("]}", stdout);
}

static void inspect_graph(Driver *d, const ZxImageLayout *layout,
                          const unsigned char *bytes) {
  ZxProgram *p = &d->runtime->program;
  GraphReader g = {bytes, 16, layout->end};
  fputs(",\n  \"graph\": {", stdout);
  graph_pools(d, &g, layout->version);
  GraphBody body = {0};
  /* Each definition occupies at least one word. Reuse the same storage
     for all functions and never reserve more than the total value count. */
  size_t capacity = 0;
  for (uint32_t i = 0; i < p->function_count; i++) {
    size_t end =
        i + 1 < p->function_count ? layout->function_offsets[i + 1] : layout->resources;
    size_t words = (end - layout->function_offsets[i]) / 4;
    if (words > capacity) {
      capacity = words;
    }
  }
  body.values = calloc(capacity < layout->values ? capacity : layout->values,
                       sizeof *body.values);
  body.writes = calloc(p->module_count, sizeof *body.writes);
  if ((!body.values && layout->values) || !body.writes) {
    zx_error("out of memory");
  }
  for (uint32_t i = 0; i < p->module_count; i++) {
    uint32_t slots = p->modules[i].slots;
    body.writes[i] = calloc(slots, sizeof **body.writes);
    if (!body.writes[i] && slots) {
      zx_error("out of memory");
    }
  }
  fputs(",\"functions\":[", stdout);
  for (body.function = 0; body.function < p->function_count; body.function++) {
    g.at = layout->function_offsets[body.function];
    graph_function(d, &g, &body);
  }
  free(body.values);
  g.at = layout->resources;
  uint32_t resources = graph_word(&g);
  fputs("],\"resources\":[", stdout);
  for (uint32_t i = 0; i < resources; i++) {
    uint32_t mime = graph_word(&g);
    printf("%s{\"mime\":%u,\"payload\":%u}", i ? "," : "", mime, graph_word(&g));
  }
  fputs("],\"modules\":[", stdout);
  for (uint32_t i = 0; i < p->module_count; i++) {
    g.at = layout->module_offsets[i];
    graph_module(d, &g, body.writes, i);
  }
  for (uint32_t i = 0; i < p->module_count; i++) {
    free(body.writes[i]);
  }
  free(body.writes);
  fputs("]}", stdout);
}
