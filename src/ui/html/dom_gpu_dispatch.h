#ifndef ZIRAN_DOM_GPU_DISPATCH_H
#define ZIRAN_DOM_GPU_DISPATCH_H

/* Compile the straight-line u32 compute subset once. Instructions refer only to
 * earlier registers and binding slots, never to runtime or mapped pointers. */
typedef struct {
  char name[64];
  unsigned group, binding, write;
} GdSlot;

typedef struct {
  unsigned op, a, b, c;
} GdOp;

typedef struct {
  unsigned size[3], slots, count;
  GdSlot slot[8];
  GdOp ops[256];
} GdProgram;

typedef struct {
  char name[64];
  unsigned value;
  int used;
} GdConstant;

typedef struct {
  const char *at;
  char token[64];
  int bad;
  GdProgram *program;
  GdConstant symbols[64];
  unsigned names;
  char builtin[5][64];
} GdParser;

static void gd_next(GdParser *p) {
  const char *s = p->at;
  for (;;) {
    s += strspn(s, " \r\n\t");
    if (strncmp(s, "//", 2)) {
      break;
    }
    s += strcspn(s, "\n");
  }
  const char *start = s;
  if (isalnum((unsigned char)*s) || *s == '_') {
    while (isalnum((unsigned char)*s) || *s == '_') {
      s++;
    }
  } else if (*s) {
    s++;
  }
  size_t n = s - start;
  if (n >= sizeof p->token) {
    p->bad = 1;
    n = 0;
  }
  memcpy(p->token, start, n);
  p->token[n] = 0;
  p->at = s;
}

static int gd_take(GdParser *p, const char *s) {
  if (p->bad || strcmp(p->token, s)) {
    return 0;
  }
  gd_next(p);
  return 1;
}

static void gd_expect(GdParser *p, const char *s) {
  if (!gd_take(p, s)) {
    p->bad = 1;
  }
}

static int gd_find(GdParser *p, const char *s) {
  for (unsigned i = 0; i < p->names; i++) {
    if (!strcmp(p->symbols[i].name, s)) {
      return i;
    }
  }
  return -1;
}

static int gd_slot(GdParser *p, const char *s) {
  for (unsigned i = 0; i < p->program->slots; i++) {
    if (!strcmp(p->program->slot[i].name, s)) {
      return i;
    }
  }
  return -1;
}

static void gd_name(GdParser *p, char name[64]) {
  if ((!isalpha((unsigned char)*p->token) && *p->token != '_') ||
      gd_find(p, p->token) >= 0 || gd_slot(p, p->token) >= 0) {
    p->bad = 1;
  }
  for (unsigned i = 0; i < 5; i++) {
    if (!strcmp(p->token, p->builtin[i])) {
      p->bad = 1;
    }
  }
  strcpy(name, p->token);
  gd_next(p);
}

static unsigned gd_literal(GdParser *p) {
  const char *s = p->token;
  uint64_t n = 0;
  if (!isdigit((unsigned char)*s)) {
    p->bad = 1;
  }
  while (isdigit((unsigned char)*s)) {
    n = n * 10 + *s++ - '0';
    if (n > UINT32_MAX) {
      p->bad = 1;
    }
  }
  if (*s && strcmp(s, "u")) {
    p->bad = 1;
  }
  gd_next(p);
  return (unsigned)n;
}

static unsigned gd_emit(GdParser *p, unsigned op, unsigned a, unsigned b, unsigned c) {
  GdProgram *g = p->program;
  if (g->count >= 256) {
    p->bad = 1;
    return 0;
  }
  g->ops[g->count] = (GdOp){op, a, b, c};
  return g->count++;
}

static unsigned gd_expr(GdParser *p, unsigned min, unsigned depth) {
  if (depth > 48 || p->bad) {
    p->bad = 1;
    return 0;
  }
  unsigned a = 0;
  int k = gd_find(p, p->token), slot = gd_slot(p, p->token);
  if (gd_take(p, "(")) {
    a = gd_expr(p, 0, depth + 1);
    gd_expect(p, ")");
  } else if (isdigit((unsigned char)*p->token)) {
    a = gd_emit(p, 'c', gd_literal(p), 0, 0);
  } else if (k >= 0) {
    a = p->symbols[k].value;
    gd_next(p);
  } else if (slot >= 0) {
    gd_next(p);
    gd_expect(p, "[");
    unsigned idx = gd_expr(p, 0, depth + 1);
    gd_expect(p, "]");
    a = gd_emit(p, 'r', slot, idx, 0);
  } else {
    unsigned i = 0;
    while (i < 5 && (!*p->token || strcmp(p->token, p->builtin[i]))) {
      i++;
    }
    if (i == 5) {
      p->bad = 1;
      return 0;
    }
    gd_next(p);
    unsigned axis = 0;
    if (i != 4) {
      gd_expect(p, ".");
      if (gd_take(p, "y")) {
        axis = 1;
      } else if (gd_take(p, "z")) {
        axis = 2;
      } else {
        gd_expect(p, "x");
      }
    }
    a = gd_emit(p, 'i', i, axis, 0);
  }
  while (!p->bad && *p->token && !p->token[1] && strchr("+-*/%", *p->token)) {
    unsigned op = *p->token, prec = op == '+' || op == '-' ? 1 : 2;
    if (prec < min) {
      break;
    }
    gd_next(p);
    unsigned b = gd_expr(p, prec + 1, depth + 1);
    a = gd_emit(p, op, a, b, 0);
  }
  return a;
}

static void gd_storage(GdParser *p) {
  GdProgram *g = p->program;
  if (g->slots >= 8) {
    p->bad = 1;
    return;
  }
  GdSlot *s = &g->slot[g->slots];
  int group = gd_take(p, "group");
  if (!group) {
    gd_expect(p, "binding");
  }
  gd_expect(p, "(");
  unsigned first = gd_literal(p);
  gd_expect(p, ")");
  gd_expect(p, "@");
  gd_expect(p, group ? "binding" : "group");
  gd_expect(p, "(");
  unsigned second = gd_literal(p);
  gd_expect(p, ")");
  s->group = group ? first : second;
  s->binding = group ? second : first;
  if (s->group >= 4 || s->binding >= 1000) {
    p->bad = 1;
  }
  for (unsigned i = 0; i < g->slots; i++) {
    if (g->slot[i].group == s->group && g->slot[i].binding == s->binding) {
      p->bad = 1;
    }
  }
  gd_expect(p, "var");
  gd_expect(p, "<");
  gd_expect(p, "storage");
  if (gd_take(p, ",")) {
    s->write = gd_take(p, "read_write");
    if (!s->write) {
      gd_expect(p, "read");
    }
  }
  gd_expect(p, ">");
  gd_name(p, s->name);
  gd_expect(p, ":");
  gd_expect(p, "array");
  gd_expect(p, "<");
  gd_expect(p, "u32");
  gd_expect(p, ">");
  gd_expect(p, ";");
  g->slots++;
}

static int gd_compile(GdProgram *g, const char *source, const char *entry,
                      GdConstant *constants, unsigned count) {
  GdParser parser = {.at = source, .program = g}, *p = &parser;
  gd_next(p);
  while (!p->bad) {
    if (gd_take(p, "override")) {
      if (p->names >= 64) {
        return 0;
      }
      GdConstant *sym = &p->symbols[p->names];
      gd_name(p, sym->name);
      gd_expect(p, ":");
      gd_expect(p, "u32");
      int set = gd_take(p, "=");
      unsigned value = set ? gd_literal(p) : 0;
      gd_expect(p, ";");
      for (unsigned i = 0; i < count; i++) {
        if (!strcmp(constants[i].name, sym->name)) {
          value = constants[i].value;
          constants[i].used = set = 1;
        }
      }
      if (!constants) {
        value = 1;
      } else if (!set) {
        return 0;
      }
      sym->value = gd_emit(p, 'c', value, 0, 0);
      p->names++;
    } else {
      gd_expect(p, "@");
      if (gd_take(p, "compute")) {
        break;
      }
      gd_storage(p);
    }
  }
  for (unsigned i = 0; i < count; i++) {
    if (!constants[i].used) {
      return 0;
    }
  }
  gd_expect(p, "@");
  gd_expect(p, "workgroup_size");
  gd_expect(p, "(");
  unsigned volume = 1;
  for (unsigned i = 0; i < 3; i++) {
    unsigned n = 1;
    if (!i || gd_take(p, ",")) {
      int k = gd_find(p, p->token);
      if (k >= 0) {
        n = g->ops[p->symbols[k].value].a;
        gd_next(p);
      } else {
        n = gd_literal(p);
      }
    }
    if (constants && (!n || n > (i == 2 ? 64 : 256) || volume * n > 256)) {
      return 0;
    }
    volume *= n;
    g->size[i] = n;
  }
  gd_expect(p, ")");
  gd_expect(p, "fn");
  char name[64];
  gd_name(p, name);
  if (entry && strcmp(name, entry)) {
    return 0;
  }
  gd_expect(p, "(");
  static const char *const builtins[] = {"global_invocation_id", "local_invocation_id",
                                         "workgroup_id", "num_workgroups",
                                         "local_invocation_index"};
  while (gd_take(p, "@")) {
    gd_expect(p, "builtin");
    gd_expect(p, "(");
    unsigned i = 0;
    while (i < 5 && !gd_take(p, builtins[i])) {
      i++;
    }
    if (i == 5 || *p->builtin[i]) {
      return 0;
    }
    gd_expect(p, ")");
    gd_name(p, p->builtin[i]);
    gd_expect(p, ":");
    if (i == 4) {
      gd_expect(p, "u32");
    } else if (!gd_take(p, "vec3u")) {
      gd_expect(p, "vec3");
      gd_expect(p, "<");
      gd_expect(p, "u32");
      gd_expect(p, ">");
    }
    if (!gd_take(p, ",")) {
      break;
    }
  }
  gd_expect(p, ")");
  gd_expect(p, "{");
  while (!p->bad && !gd_take(p, "}")) {
    if (gd_take(p, "let")) {
      if (p->names >= 64) {
        return 0;
      }
      GdConstant *sym = &p->symbols[p->names];
      gd_name(p, sym->name);
      if (gd_take(p, ":")) {
        gd_expect(p, "u32");
      }
      gd_expect(p, "=");
      sym->value = gd_expr(p, 0, 0);
      p->names++;
    } else {
      int slot = gd_slot(p, p->token);
      if (slot < 0 || !g->slot[slot].write) {
        return 0;
      }
      gd_next(p);
      gd_expect(p, "[");
      unsigned idx = gd_expr(p, 0, 0);
      gd_expect(p, "]");
      gd_expect(p, "=");
      unsigned value = gd_expr(p, 0, 0);
      gd_emit(p, 'w', slot, idx, value);
    }
    gd_expect(p, ";");
  }
  return !p->bad && !*p->token;
}

static int gd_parse(ZxRuntime *r, GdProgram *g, ZxValue code, ZxValue entry,
                    GdConstant *values, unsigned count) {
  if (code.type != ZX_STRING) {
    return 0;
  }
  for (size_t i = 0; i < code.heap->length; i++) {
    if (!code.heap->text[i]) {
      return 0;
    }
  }
  char name[64];
  if (entry.type == ZX_STRING) {
    member_name(entry, name);
  }
  char *source = zx_to_utf8(r, code);
  int ok = gd_compile(g, source, entry.type == ZX_STRING ? name : NULL, values, count);
  free(source);
  return ok;
}

static int gd_validate(ZxRuntime *r, ZxValue code, ZxValue entryName) {
  GdProgram g = {0};
  return gd_parse(r, &g, code, entryName, NULL, 0);
}

static ZxValue gd_binding(ZxRuntime *r, ZxValue state, unsigned binding) {
  return zx_get(r, field(r, state, "byBinding"), zx_text(r, zx_number(binding)));
}

static int gd_layouts(ZxRuntime *r, ZxValue pipeline, ZxValue layout,
                      const GdProgram *g) {
  ZxValue device = field(r, pipeline, "deviceState");
  int automatic = layout.type == ZX_STRING;
  if (!automatic && !gb_usable(r, layout, device)) {
    return 0;
  }
  ZxValue layouts =
      automatic ? zx_array(r, NULL, 0) : field(r, layout, "bindGroupLayouts");
  put(r, pipeline, "bindGroupLayouts", layouts);
  for (unsigned i = 0; i < g->slots; i++) {
    const GdSlot *slot = &g->slot[i];
    const char *type = slot->write ? "storage" : "read-only-storage";
    if (automatic) {
      while (layouts.heap->length <= slot->group) {
        ZxValue l = own_fields(r);
        zx_array_push(r, layouts, l);
        put(r, l, "deviceState", device);
        put(r, l, "entries", zx_array(r, NULL, 0));
        put(r, l, "byBinding", own_fields(r));
        put(r, l, "label", zx_utf8(r, ""));
      }
    }
    if (slot->group >= layouts.heap->length) {
      return 0;
    }
    ZxValue l = layouts.heap->items[slot->group];
    if (l.type != ZX_OBJECT) {
      return 0;
    }
    if (automatic) {
      ZxValue e = own_fields(r);
      zx_array_push(r, field(r, l, "entries"), e);
      put(r, e, "binding", zx_number(slot->binding));
      put(r, e, "visibility", zx_number(4));
      zx_set(r, field(r, l, "byBinding"), zx_text(r, zx_number(slot->binding)), e);
      ZxValue b = own_fields(r);
      put(r, e, "buffer", b);
      put(r, b, "type", zx_utf8(r, type));
      put(r, b, "minBindingSize", zx_number(4));
      put(r, b, "hasDynamicOffset", zx_boolean(0));
    } else {
      ZxValue e = gd_binding(r, l, slot->binding);
      if (e.type != ZX_OBJECT || !((unsigned)field(r, e, "visibility").number & 4)) {
        return 0;
      }
      ZxValue b = field(r, e, "buffer");
      if (b.type != ZX_OBJECT || !gb_is(r, b, "type", type)) {
        return 0;
      }
    }
  }
  return 1;
}

static ZxValue gd_pipeline(ZxRuntime *r, ZxValue device, ZxValue d, int async) {
  if (!webidl_object(d)) {
    dom_exception(r, "TypeError", "Expected compute pipeline descriptor");
  }
  ZxValue live[8] = {own_fields(r)};
  ZxRoots roots = {r->roots, live, 8};
  r->roots = &roots;
  ZxValue s = live[0], scope = field(r, device, "scope");
  put(r, s, "deviceState", device);
  ZxValue label = field(r, d, "label");
  put(r, s, "label", label.type == ZX_VOID ? zx_utf8(r, "") : zx_text(r, label));
  ZxValue layout = live[1] = field(r, d, "layout");
  if (!zx_same_value(layout, zx_utf8(r, "auto"))) {
    layout = gb_require(r, layout, "GPUPipelineLayout");
  }
  ZxValue stage = live[2] = field(r, d, "compute");
  if (!webidl_object(stage)) {
    dom_exception(r, "TypeError", "Expected compute stage");
  }
  GdConstant values[64] = {0};
  unsigned count = 0;
  int valid = 1;
  ZxValue constants = live[3] = field(r, stage, "constants");
  if (constants.type != ZX_VOID) {
    if (!webidl_object(constants)) {
      dom_exception(r, "TypeError", "Expected pipeline constants");
    }
    ZxValue keys = live[4] =
        zx_call(r, zx_builtin(r, ZX_BUILTIN_PROPERTY_KEYS), &constants, 1);
    for (size_t i = 0; i < keys.heap->length; i++) {
      ZxValue key = keys.heap->items[i];
      if (key.type != ZX_STRING) {
        continue;
      }
      double n = webidl_number(r, zx_get(r, constants, key)).number;
      if (!isfinite(n)) {
        dom_exception(r, "TypeError", "Expected finite pipeline constant");
      }
      if (count >= 64 || n < 0 || n >= 0x1p32 || n != trunc(n)) {
        valid = 0;
        continue;
      }
      member_name(key, values[count].name);
      values[count++].value = (unsigned)n;
    }
  }
  ZxValue entry = live[5] = field(r, stage, "entryPoint");
  if (entry.type != ZX_VOID) {
    entry = live[5] = zx_text(r, entry);
  }
  ZxValue module = live[6] =
      gb_require(r, field(r, stage, "module"), "GPUShaderModule");
  GdProgram g = {0};
  valid = valid && gb_usable(r, module, device) &&
          gd_parse(r, &g, field(r, module, "code"), entry, values, count) &&
          gd_layouts(r, s, layout, &g);
  if (valid) {
    ZxValue data = gr_bytes(r, sizeof g);
    put(r, s, "program", data);
    size_t n;
    memcpy(codec_bytes(r, data, &n), &g, sizeof g);
  } else {
    const char *message = "Invalid compute stage, workgroup size or binding layout";
    if (async) {
      ZxValue init = live[7] = own_fields(r);
      put(r, init, "reason", zx_utf8(r, "validation"));
      ZxValue a[] = {zx_utf8(r, message), init};
      zx_throw(r, gpu_error_constructor(r, field(r, scope, "GPUPipelineError"), a, 2));
    }
    gr_invalid(r, s, message);
  }
  ZxValue out = gpu_new(r, scope, "GPUComputePipeline", s);
  r->roots = roots.parent;
  return out;
}

static void gd_program(ZxRuntime *r, ZxValue pipeline, GdProgram *g) {
  size_t n;
  memcpy(g, codec_bytes(r, field(r, pipeline, "program"), &n), sizeof *g);
}

typedef struct {
  unsigned char *bytes;
  size_t words;
} GdBuffer;

static uint32_t gd_load(const unsigned char *p) {
  return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 |
         (uint32_t)p[3] << 24;
}

static void gd_run(const GdProgram *g, GdBuffer *buffers, const unsigned groups[3]) {
  if (!g->slots || !groups[0] || !groups[1] || !groups[2]) {
    return;
  }
  unsigned id[5][3] = {{0}};
  memcpy(id[3], groups, sizeof id[3]);
  unsigned *global = id[0];
  for (global[2] = 0; global[2] < groups[2] * g->size[2]; global[2]++) {
    for (global[1] = 0; global[1] < groups[1] * g->size[1]; global[1]++) {
      for (global[0] = 0; global[0] < groups[0] * g->size[0]; global[0]++) {
        for (unsigned i = 0; i < 3; i++) {
          id[1][i] = global[i] % g->size[i];
          id[2][i] = global[i] / g->size[i];
        }
        id[4][0] = id[1][0] + g->size[0] * (id[1][1] + g->size[1] * id[1][2]);
        uint32_t reg[256];
        for (unsigned i = 0; i < g->count; i++) {
          GdOp op = g->ops[i];
          unsigned a = op.a, b = op.b;
          switch (op.op) {
          case 'c':
            reg[i] = a;
            break;
          case 'i':
            reg[i] = id[a][b];
            break;
          case 'r':
            reg[i] = reg[b] < buffers[a].words
                         ? gd_load(buffers[a].bytes + 4 * (size_t)reg[b])
                         : 0;
            break;
          case 'w':
            if (reg[b] < buffers[a].words) {
              unsigned char *p = buffers[a].bytes + 4 * (size_t)reg[b];
              for (unsigned j = 0; j < 4; j++) {
                p[j] = (unsigned char)(reg[op.c] >> (8 * j));
              }
            }
            break;
          case '+':
            reg[i] = reg[a] + reg[b];
            break;
          case '-':
            reg[i] = reg[a] - reg[b];
            break;
          case '*':
            reg[i] = reg[a] * reg[b];
            break;
          case '/':
            reg[i] = reg[b] ? reg[a] / reg[b] : reg[a];
            break;
          case '%':
            reg[i] = reg[b] ? reg[a] % reg[b] : 0;
            break;
          }
        }
      }
    }
  }
}

/* Six fields: pipeline, indirect buffer, immutable binding list, X (or byte
 * offset), Y, Z. Keep contents live until queue execution, including counts. */
static int gpu_dispatch_available(ZxRuntime *r, ZxValue *v) {
  if (!gc_available(r, v[0]) || !gc_available(r, v[1])) {
    return 0;
  }
  for (size_t i = 0; i < v[2].heap->length; i++) {
    if (!gc_available(r, field(r, v[2].heap->items[i], "resource"))) {
      return 0;
    }
  }
  return 1;
}

static void gpu_dispatch_execute(ZxRuntime *r, ZxValue *v) {
  GdProgram g;
  gd_program(r, v[0], &g);
  unsigned groups[3];
  size_t n;
  const unsigned char *indirect =
      v[1].type == ZX_VOID
          ? NULL
          : codec_bytes(r, field(r, v[1], "data"), &n) + (size_t)v[3].number;
  for (unsigned i = 0; i < 3; i++) {
    groups[i] = indirect ? gd_load(indirect + 4 * i) : (unsigned)v[3 + i].number;
    if (groups[i] > 65535) {
      return;
    }
  }
  GdBuffer buffers[8];
  for (unsigned i = 0; i < g.slots; i++) {
    ZxValue e = v[2].heap->items[i], b = field(r, e, "resource");
    buffers[i].bytes =
        codec_bytes(r, field(r, b, "data"), &n) + (size_t)field(r, e, "offset").number;
    buffers[i].words = (size_t)field(r, e, "size").number / 4;
  }
  gd_run(&g, buffers, groups);
}

static const char *const gd_groups[] = {"group0", "group1", "group2", "group3"};

/* Dynamic offsets are ordered by binding number, independently of the order
 * of the entries in either descriptor. Snapshot them at setBindGroup. */
static int gd_bind(ZxRuntime *r, ZxValue pass, const ZxValue *args, size_t count) {
  if (count < 2) {
    dom_exception(r, "TypeError", "Expected bind group index and group");
  }
  unsigned index = gr_uint(r, args[0], -1, 0x1p32);
  ZxValue group =
      args[1].type == ZX_NULL ? zx_void() : gb_require(r, args[1], "GPUBindGroup");
  ZxValue live[] = {own_fields(r), zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  ZxValue bound = live[0];
  put(r, bound, "group", group);
  size_t n = 0;
  unsigned offsets[12];
  if (count > 2 && args[2].type != ZX_VOID) {
    ZxValue list = args[2];
    if (!webidl_object(list)) {
      dom_exception(r, "TypeError", "Expected dynamic offsets");
    }
    if (count >= 5) {
      int kind = 0;
      const uint32_t *data = zx_numeric_elements(list, &kind, &n);
      if (kind != ZX_TA_U32) {
        dom_exception(r, "TypeError", "Expected Uint32Array offsets");
      }
      double start = gr_uint(r, args[3], -1, 0x1p53),
             length = gr_uint(r, args[4], -1, 0x1p32);
      if (start + length > n) {
        dom_exception(r, "RangeError", "Invalid dynamic offset range");
      }
      n = (size_t)length;
      if (n && n <= 12) {
        memcpy(offsets, data + (size_t)start, n * sizeof *data);
      }
    } else {
      list = live[1] = zx_call(r, zx_builtin(r, ZX_BUILTIN_ARRAY_FROM), &list, 1);
      n = list.heap->length;
      for (size_t i = 0; i < n; i++) {
        unsigned v = gr_uint(r, list.heap->items[i], -1, 0x1p32);
        if (i < 12) {
          offsets[i] = v;
        }
      }
    }
  }
  int ok = index < 4 && n <= 12 && !zx_truth(field(r, pass, "finished"));
  if (ok && group.type != ZX_VOID) {
    ok = gb_usable(r, group, field(r, pass, "deviceState"));
    ZxValue layout = field(r, group, "layout"), entries = field(r, layout, "entries");
    unsigned ids[12], used = 0;
    for (size_t i = 0; ok && i < entries.heap->length; i++) {
      ZxValue e = entries.heap->items[i], b = field(r, e, "buffer");
      if (b.type != ZX_OBJECT || !zx_truth(field(r, b, "hasDynamicOffset"))) {
        continue;
      }
      if (used >= n) {
        ok = 0;
        break;
      }
      unsigned id = field(r, e, "binding").number, j = used++;
      while (j && ids[j - 1] > id) {
        ids[j] = ids[j - 1];
        j--;
      }
      ids[j] = id;
    }
    ok = ok && used == n;
    for (unsigned i = 0; ok && i < used; i++) {
      ZxValue e = gd_binding(r, group, ids[i]);
      ok = offsets[i] % 256 == 0 &&
           field(r, e, "offset").number + offsets[i] + field(r, e, "size").number <=
               field(r, field(r, e, "resource"), "size").number;
      zx_set(r, bound, zx_text(r, zx_number(ids[i])), zx_number(offsets[i]));
    }
  } else if (n) {
    ok = 0;
  }
  if (ok) {
    put(r, pass, gd_groups[index], group.type == ZX_VOID ? zx_void() : bound);
  }
  r->roots = roots.parent;
  return ok;
}

static int gd_record(ZxRuntime *r, ZxValue pass, int indirect, const ZxValue *args,
                     size_t count) {
  ZxValue device = field(r, pass, "deviceState"), v[6] = {0};
  v[1] = zx_void();
  if (indirect) {
    if (count < 2) {
      dom_exception(r, "TypeError", "Expected indirect buffer and offset");
    }
    v[1] = gc_require(r, args[0], "GPUBuffer");
    double offset = gr_uint(r, args[1], -1, 0x1p53);
    v[3] = zx_number(offset);
    if (!gc_usage(r, v[1], device, 256) || fmod(offset, 4) ||
        offset + 12 > field(r, v[1], "size").number) {
      return 0;
    }
  } else {
    for (unsigned i = 0; i < 3; i++) {
      v[i + 3] =
          zx_number(gr_uint(r, i < count ? args[i] : zx_void(), i ? 1 : -1, 0x1p32));
    }
    for (unsigned i = 0; i < 3; i++) {
      if (v[i + 3].number > 65535) {
        return 0;
      }
    }
  }
  v[0] = field(r, pass, "pipeline");
  if (!gb_usable(r, v[0], device) || zx_truth(field(r, pass, "finished"))) {
    return 0;
  }
  GdProgram g;
  gd_program(r, v[0], &g);
  ZxValue layouts = field(r, v[0], "bindGroupLayouts");
  v[2] = zx_array(r, NULL, 0);
  ZxRoots roots = {r->roots, v, 6};
  r->roots = &roots;
  int ok = 1;
  for (unsigned i = 0; i < g.slots; i++) {
    GdSlot *slot = &g.slot[i];
    ZxValue bound = field(r, pass, gd_groups[slot->group]);
    if (bound.type != ZX_OBJECT) {
      ok = 0;
      break;
    }
    ZxValue group = field(r, bound, "group");
    if (!zx_same_value(field(r, group, "layout"), layouts.heap->items[slot->group])) {
      ok = 0;
      break;
    }
    ZxValue e = gd_binding(r, group, slot->binding), buffer = field(r, e, "resource");
    if (!gc_usage(r, buffer, device, 128) ||
        (slot->write && zx_same_value(buffer, v[1]))) {
      ok = 0;
      break;
    }
    ZxValue dynamic = zx_get(r, bound, zx_text(r, zx_number(slot->binding)));
    double start = field(r, e, "offset").number +
                   (dynamic.type == ZX_NUMBER ? dynamic.number : 0),
           size = field(r, e, "size").number;
    for (unsigned j = 0; j < i; j++) {
      ZxValue prev = v[2].heap->items[j];
      double other = field(r, prev, "offset").number;
      if ((slot->write || g.slot[j].write) &&
          zx_same_value(buffer, field(r, prev, "resource")) &&
          start < other + field(r, prev, "size").number && other < start + size) {
        ok = 0;
      }
    }
    ZxValue region = own_fields(r);
    zx_array_push(r, v[2], region);
    put(r, region, "resource", buffer);
    put(r, region, "offset", zx_number(start));
    put(r, region, "size", zx_number(size));
  }
  if (ok) {
    zx_array_push(r, field(r, pass, "commands"), zx_array(r, v, 6));
  }
  r->roots = roots.parent;
  return ok;
}

static ZxValue gpu_dispatch_call(ZxRuntime *r, ZxValue state, const char *method,
                                 const ZxValue *args, size_t count) {
  ZxValue first = count ? args[0] : zx_void(), device = field(r, state, "deviceState");
  if (!strcmp(method, "createComputePipeline") ||
      !strcmp(method, "createComputePipelineAsync")) {
    return gd_pipeline(r, device, first, !strcmp(method, "createComputePipelineAsync"));
  }
  if (!strcmp(method, "getBindGroupLayout")) {
    unsigned index = gr_uint(r, first, -1, 0x1p32);
    ZxValue list = field(r, state, "bindGroupLayouts"), layout = zx_void();
    if (!gr_dead(r, state) && list.type == ZX_ARRAY && index < list.heap->length) {
      layout = list.heap->items[index];
    }
    if (layout.type != ZX_OBJECT) {
      layout = own_fields(r);
      put(r, layout, "deviceState", device);
      put(r, layout, "entries", zx_array(r, NULL, 0));
      put(r, layout, "label", zx_utf8(r, ""));
      gr_invalid(r, layout, "Invalid compute bind group index");
    }
    return gpu_new(r, field(r, state, "scope"), "GPUBindGroupLayout", layout);
  }
  if (zx_truth(field(r, state, "finished")) ||
      zx_truth(field(r, field(r, state, "encoder"), "finished"))) {
    gpu_validation(r, device, "Compute pass already finished");
    return zx_void();
  }
  int ok = 0;
  if (!strcmp(method, "setPipeline")) {
    ZxValue pipeline = gb_require(r, first, "GPUComputePipeline");
    ok = gb_usable(r, pipeline, device);
    if (ok) {
      put(r, state, "pipeline", pipeline);
    }
  } else if (!strcmp(method, "setBindGroup")) {
    ok = gd_bind(r, state, args, count);
  } else if (!strcmp(method, "dispatchWorkgroups") ||
             !strcmp(method, "dispatchWorkgroupsIndirect")) {
    ok =
        gd_record(r, state, !strcmp(method, "dispatchWorkgroupsIndirect"), args, count);
  }
  if (!ok) {
    put(r, field(r, state, "encoder"), "invalid", zx_boolean(1));
  }
  return zx_void();
}
#endif
