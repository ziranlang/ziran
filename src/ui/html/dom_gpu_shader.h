/* Standalone WGSL. Parse directly from UTF-16 so compilation spans use the
 * same code units as the caller. The dispatch compiler owns storage accesses. */
static int gd_validate(ZxRuntime *, ZxValue, ZxValue);

typedef struct {
  ZxRuntime *r;
  ZxValue code, entries, overrides;
  size_t start, end;
  char token[64];
  const char *error;
  int storage;
} GsParser;

static void gs_fail(GsParser *p, const char *message) {
  if (!p->error) {
    p->error = message;
  }
}

static unsigned gs_at(GsParser *p, size_t i) {
  return i < p->code.heap->length ? p->code.heap->text[i] : 0;
}

static int gs_alpha(unsigned c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static int gs_digit(unsigned c) {
  return c >= '0' && c <= '9';
}

static void gs_next(GsParser *p) {
  if (p->error) {
    return;
  }
  size_t i = p->end, n = p->code.heap->length;
  for (;;) {
    unsigned c = gs_at(p, i), d = gs_at(p, i + 1);
    if (c == ' ' || c == '\n' || c == '\t' || c == '\r') {
      i++;
      continue;
    }
    if (c == '/' && d == '/') {
      i += 2;
      while (i < n && gs_at(p, i) != '\n' && gs_at(p, i) != '\r') {
        i++;
      }
      continue;
    }
    if (c != '/' || d != '*') {
      break;
    }
    p->start = i;
    i += 2;
    size_t level = 1;
    while (level && i < n) {
      c = gs_at(p, i++);
      d = gs_at(p, i);
      if (c == '/' && d == '*') {
        level++;
        i++;
      } else if (c == '*' && d == '/') {
        level--;
        i++;
      }
    }
    if (level) {
      p->end = n;
      gs_fail(p, "Unterminated WGSL comment");
      return;
    }
  }
  p->start = i;
  unsigned c = gs_at(p, i);
  if (gs_alpha(c)) {
    while (gs_alpha(gs_at(p, i)) || gs_digit(gs_at(p, i))) {
      i++;
    }
  } else if (gs_digit(c) || (c == '.' && gs_digit(gs_at(p, i + 1)))) {
    while (gs_digit(gs_at(p, i))) {
      i++;
    }
    if (gs_at(p, i) == '.') {
      i++;
      while (gs_digit(gs_at(p, i))) {
        i++;
      }
    }
    if (gs_at(p, i) == 'e' || gs_at(p, i) == 'E') {
      i++;
      if (gs_at(p, i) == '+' || gs_at(p, i) == '-') {
        i++;
      }
      while (gs_digit(gs_at(p, i))) {
        i++;
      }
    }
    if (gs_alpha(gs_at(p, i))) {
      i++;
    }
  } else if (i < n) {
    i++;
    if (c == '-' && gs_at(p, i) == '>') {
      i++;
    }
    if (!c || c >= 127) {
      gs_fail(p, "Unsupported WGSL character");
    }
  }
  p->end = i;
  if (i - p->start >= sizeof p->token) {
    gs_fail(p, "WGSL token too long");
    return;
  }
  for (size_t k = p->start; k < i; k++) {
    p->token[k - p->start] = (char)gs_at(p, k);
  }
  p->token[i - p->start] = 0;
}

static int gs_take(GsParser *p, const char *s) {
  if (p->error || strcmp(p->token, s)) {
    return 0;
  }
  gs_next(p);
  return 1;
}

static void gs_need(GsParser *p, const char *s) {
  if (!gs_take(p, s)) {
    gs_fail(p, "Unexpected token in WGSL declaration or expression");
  }
}

static int gs_find(GsParser *p, ZxValue list, const char *name) {
  ZxValue key = zx_utf8(p->r, name);
  for (size_t i = 0; i < list.heap->length; i++) {
    if (zx_same_value(field(p->r, list.heap->items[i], "name"), key)) {
      return (int)i;
    }
  }
  return -1;
}

static void gs_name(GsParser *p, ZxValue obj, ZxValue list) {
  if (!gs_alpha(*p->token) || !strncmp(p->token, "__", 2) ||
      token_in("_ fn let var override const struct return if else for while loop true "
               "false break continue discard switch case default",
               p->token) ||
      gs_find(p, list, p->token) >= 0 || gs_find(p, p->overrides, p->token) >= 0 ||
      gs_find(p, p->entries, p->token) >= 0) {
    gs_fail(p, "Invalid or duplicate WGSL name");
    return;
  }
  put(p->r, obj, "name", zx_utf8(p->r, p->token));
  gs_next(p);
}

static double gs_literal(GsParser *p, int integer) {
  int neg = !integer && gs_take(p, "-");
  char *end;
  double v = ascii_strtod(p->token, &end);
  if ((!gs_digit(*p->token) && *p->token != '.') || end == p->token ||
      (*end && strcmp(end, integer ? "u" : "f")) || !isfinite(v) ||
      (integer ? (v > UINT32_MAX || strpbrk(p->token, ".eE") != NULL)
               : !isfinite((float)v))) {
    gs_fail(p, integer ? "Expected a u32 literal" : "Expected an f32 literal");
    return 0;
  }
  gs_next(p);
  return integer ? v : (float)(neg ? -v : v);
}

static void gs_override(GsParser *p) {
  ZxRuntime *r = p->r;
  ZxValue obj = own_fields(r);
  gs_name(p, obj, p->overrides);
  zx_array_push(r, p->overrides, obj);
  gs_need(p, ":");
  int integer = gs_take(p, "u32");
  if (!integer) {
    gs_need(p, "f32");
  }
  put(r, obj, "type", zx_utf8(r, integer ? "u32" : "f32"));
  put(r, obj, "value", gs_take(p, "=") ? zx_number(gs_literal(p, integer)) : zx_void());
  gs_need(p, ";");
}

/* Canonicalize vecN<T> and the shorthand aliases before checking interfaces. */
static void gs_type(GsParser *p, char type[64]) {
  strcpy(type, p->token);
  gs_next(p);
  if (!strcmp(type, "f32") || !strcmp(type, "u32")) {
    return;
  }
  if (strncmp(type, "vec", 3) || type[3] < '2' || type[3] > '4') {
    gs_fail(p, "Unsupported WGSL type");
    return;
  }
  if (!type[4]) {
    gs_need(p, "<");
    if (gs_take(p, "u32")) {
      type[4] = 'u';
    } else {
      gs_need(p, "f32");
      type[4] = 'f';
    }
    type[5] = 0;
    gs_need(p, ">");
  }
  if (type[5] || (type[4] != 'u' && type[4] != 'f')) {
    gs_fail(p, "Unsupported vector type");
  }
}

static void gs_io(GsParser *p, ZxValue list, ZxValue io, const char *stage,
                  int output) {
  ZxRuntime *r = p->r;
  char builtin[64] = "", type[64];
  double location = -1;
  gs_need(p, "@");
  if (gs_take(p, "builtin")) {
    gs_need(p, "(");
    strcpy(builtin, p->token);
    gs_next(p);
  } else {
    gs_need(p, "location");
    gs_need(p, "(");
    location = gs_literal(p, 1);
  }
  gs_need(p, ")");
  if (!output) {
    gs_name(p, io, list);
    gs_need(p, ":");
    for (size_t i = 0; i < list.heap->length; i++) {
      ZxValue prev = list.heap->items[i];
      if (location >= 0 ? field(r, prev, "location").number == location
                        : gb_is(r, prev, "builtin", builtin)) {
        gs_fail(p, "Duplicate shader input");
      }
    }
    zx_array_push(r, list, io);
  } else {
    put(r, io, "name", zx_utf8(r, ""));
  }
  gs_type(p, type);
  int vertex = !strcmp(stage, "vertex"), compute = !strcmp(stage, "compute");
  int valid = 0;
  if (output) {
    valid = !strcmp(type, "vec4f") &&
            (vertex ? !strcmp(builtin, "position") : location >= 0);
  } else if (location >= 0) {
    valid = !compute && (!strcmp(type, "f32") || (*type == 'v' && type[4] == 'f'));
  } else if (compute) {
    valid = !strcmp(builtin, "local_invocation_index")
                ? !strcmp(type, "u32")
                : token_in("global_invocation_id local_invocation_id workgroup_id "
                           "num_workgroups",
                           builtin) &&
                      !strcmp(type, "vec3u");
  } else if (vertex) {
    valid = token_in("vertex_index instance_index", builtin) && !strcmp(type, "u32");
  } else {
    valid = !strcmp(builtin, "position") && !strcmp(type, "vec4f");
  }
  if (!valid) {
    gs_fail(p, "Invalid shader stage interface");
  }
  put(r, io, "type", zx_utf8(r, type));
  put(r, io, "builtin", zx_utf8(r, builtin));
  put(r, io, "location", zx_number(location));
}

/* Each constructor flattens into at most four literal, override or input
 * components. A single scalar constructor argument splats to every lane. */
static void gs_expr(GsParser *p, ZxValue inputs, ZxValue lanes, unsigned depth,
                    int cast) {
  ZxRuntime *r = p->r;
  size_t start = lanes.heap->length;
  if (p->error || depth > 16 || start >= 4) {
    gs_fail(p, "Invalid shader expression size");
    return;
  }
  int input = gs_find(p, inputs, p->token), index = gs_find(p, p->overrides, p->token);
  if (input >= 0 || index >= 0) {
    ZxValue src =
        input >= 0 ? inputs.heap->items[input] : p->overrides.heap->items[index];
    char type[64];
    member_name(field(r, src, "type"), type);
    int width = *type == 'v' ? type[3] - '0' : 1;
    if (!cast && (*type == 'u' || (*type == 'v' && type[4] == 'u'))) {
      gs_fail(p, "Expected f32 shader expression");
    }
    gs_next(p);
    const char *components = "xyzw";
    char mask[64] = "xyzw";
    mask[width] = 0;
    if (gs_take(p, ".")) {
      strcpy(mask, p->token);
      if (strchr("rgba", *mask)) {
        components = "rgba";
      }
      if (width == 1 || !*mask || strlen(mask) > 4) {
        gs_fail(p, "Invalid vector swizzle");
      }
      gs_next(p);
    }
    for (size_t i = 0; mask[i] && !p->error; i++) {
      const char *axis = strchr(components, mask[i]);
      if (!axis || axis - components >= width || lanes.heap->length == 4) {
        gs_fail(p, "Invalid vector component");
        return;
      }
      if (input < 0) {
        zx_array_push(r, lanes, src);
      } else {
        zx_array_push(r, lanes, zx_number(-1 - input * 4 - (axis - components)));
      }
    }
  } else if (gs_alpha(*p->token)) {
    char type[64];
    gs_type(p, type);
    int scalar = !strcmp(type, "f32");
    if (!scalar && (*type != 'v' || type[4] != 'f')) {
      gs_fail(p, "Expected float constructor");
      return;
    }
    size_t width = scalar ? 1 : (size_t)(type[3] - '0');
    gs_need(p, "(");
    if (gs_take(p, ")")) {
      zx_array_push(r, lanes, zx_number(0));
    } else {
      do {
        gs_expr(p, inputs, lanes, depth + 1, scalar);
      } while (gs_take(p, ",") && strcmp(p->token, ")"));
      gs_need(p, ")");
    }
    if (lanes.heap->length == start + 1) {
      while (lanes.heap->length < start + width && start + width <= 4) {
        zx_array_push(r, lanes, lanes.heap->items[start]);
      }
    }
    if (lanes.heap->length != start + width) {
      gs_fail(p, "Wrong vector constructor width");
    }
  } else {
    double v = gs_literal(p, 0);
    ZxValue literal = own_fields(r);
    put(r, literal, "value", zx_number(v));
    zx_array_push(r, lanes, literal);
  }
}

static inline int gpu_shader_eval(ZxRuntime *r, ZxValue entry, ZxValue constants,
                                  const double inputs[][4], double out[4]) {
  ZxValue lanes = field(r, entry, "lanes");
  if (lanes.type != ZX_ARRAY || lanes.heap->length != 4) {
    return 0;
  }
  for (unsigned i = 0; i < 4; i++) {
    ZxValue lane = lanes.heap->items[i];
    if (lane.type == ZX_NUMBER) {
      if (lane.number == 0) {
        out[i] = 0;
        continue;
      }
      if (!inputs) {
        return 0;
      }
      unsigned component = (unsigned)(-1 - lane.number);
      out[i] = (float)inputs[component / 4][component % 4];
    } else {
      ZxValue name = field(r, lane, "name"), value = field(r, lane, "value");
      if (name.type != ZX_VOID && constants.type == ZX_OBJECT) {
        ZxValue supplied = zx_get(r, constants, name);
        if (supplied.type != ZX_VOID) {
          value = supplied;
        }
      }
      if (value.type != ZX_NUMBER) {
        return 0;
      }
      out[i] = (float)value.number;
    }
  }
  return 1;
}

static void gs_size(GsParser *p, ZxValue sizes) {
  ZxRuntime *r = p->r;
  gs_need(p, "(");
  unsigned i = 0;
  do {
    if (i == 3) {
      gs_fail(p, "Too many workgroup dimensions");
      return;
    }
    int k = gs_find(p, p->overrides, p->token);
    if (k >= 0) {
      ZxValue def = p->overrides.heap->items[k];
      if (!gb_is(r, def, "type", "u32")) {
        gs_fail(p, "Workgroup override must be u32");
      }
      sizes.heap->items[i++] = field(r, def, "name");
      gs_next(p);
    } else {
      double n = gs_literal(p, 1);
      if (n == 0) {
        gs_fail(p, "Workgroup dimensions must be positive");
      }
      sizes.heap->items[i++] = zx_number(n);
    }
  } while (gs_take(p, ",") && strcmp(p->token, ")"));
  gs_need(p, ")");
}

static void gs_entry(GsParser *p) {
  ZxRuntime *r = p->r;
  ZxValue entry = own_fields(r), dims[] = {zx_number(1), zx_number(1), zx_number(1)};
  ZxValue sizes = zx_array(r, dims, 3), inputs = zx_array(r, NULL, 0);
  put(r, entry, "workgroupSize", sizes);
  put(r, entry, "inputs", inputs);
  gs_need(p, "@");
  if (!strcmp(p->token, "group") || !strcmp(p->token, "binding")) {
    /* gd_validate parses the entire declaration and checks binding collisions. */
    p->storage = 1;
    while (!p->error && *p->token && !gs_take(p, ";")) {
      gs_next(p);
    }
    return;
  }
  int size = gs_take(p, "workgroup_size");
  if (size) {
    gs_size(p, sizes);
    gs_need(p, "@");
  }
  const char *stage = gs_take(p, "compute")    ? "compute"
                      : gs_take(p, "vertex")   ? "vertex"
                      : gs_take(p, "fragment") ? "fragment"
                                               : NULL;
  if (!stage) {
    gs_fail(p, "Unsupported WGSL declaration or shader stage");
    return;
  }
  int compute = !strcmp(stage, "compute");
  if (compute && !size) {
    gs_need(p, "@");
    gs_need(p, "workgroup_size");
    gs_size(p, sizes);
  }
  if (!compute && (size || p->storage)) {
    gs_fail(p, "Unsupported render shader attributes or bindings");
  }
  gs_need(p, "fn");
  gs_name(p, entry, p->entries);
  zx_array_push(r, p->entries, entry);
  put(r, entry, "stage", zx_utf8(r, stage));
  gs_need(p, "(");
  if (strcmp(p->token, ")")) {
    do {
      gs_io(p, inputs, own_fields(r), stage, 0);
    } while (gs_take(p, ",") && strcmp(p->token, ")"));
  }
  gs_need(p, ")");
  if (compute) {
    gs_need(p, "{");
    if (!p->error && (p->storage || strcmp(p->token, "}"))) {
      if (!gd_validate(r, p->code, field(r, entry, "name"))) {
        gs_fail(p, "Invalid or unsupported compute kernel");
        return;
      }
      while (!p->error && *p->token && strcmp(p->token, "}")) {
        gs_next(p);
      }
      p->storage = 0;
    }
  } else {
    gs_need(p, "->");
    ZxValue output = own_fields(r);
    put(r, entry, "output", output);
    gs_io(p, inputs, output, stage, 1);
    gs_need(p, "{");
    gs_need(p, "return");
    ZxValue lanes = zx_array(r, NULL, 0);
    put(r, entry, "lanes", lanes);
    gs_expr(p, inputs, lanes, 0, 0);
    if (lanes.heap->length != 4) {
      gs_fail(p, "Expected vec4f shader result");
    }
    gs_need(p, ";");
  }
  gs_need(p, "}");
}

static ZxValue gs_message(GsParser *p, ZxValue scope) {
  ZxRuntime *r = p->r;
  size_t line = 1, pos = 1;
  for (size_t i = 0; i < p->start; i++) {
    unsigned c = gs_at(p, i);
    if (c == '\r' || c == '\n') {
      if (c == '\r' || !i || gs_at(p, i - 1) != '\r') {
        line++;
      }
      pos = 1;
    } else {
      pos++;
    }
  }
  ZxValue s = own_fields(r);
  put(r, s, "message", zx_utf8(r, p->error));
  put(r, s, "type", zx_utf8(r, "error"));
  put(r, s, "lineNum", zx_number(line));
  put(r, s, "linePos", zx_number(pos));
  put(r, s, "offset", zx_number(p->start));
  put(r, s, "length", zx_number(p->end - p->start));
  return gpu_new(r, scope, "GPUCompilationMessage", s);
}

static ZxValue gpu_shader_call(ZxRuntime *r, ZxValue state, const char *method,
                               const ZxValue *args, size_t count) {
  if (!strcmp(method, "getCompilationInfo")) {
    return field(r, state, "info");
  }
  if (!count || !webidl_object(args[0])) {
    dom_exception(r, "TypeError", "Expected shader descriptor");
  }
  ZxValue scope = field(r, state, "scope"), s = own_fields(r);
  ZxRoots roots = {r->roots, &s, 1};
  r->roots = &roots;
  ZxValue code = field(r, args[0], "code");
  if (code.type == ZX_VOID) {
    dom_exception(r, "TypeError", "Missing shader code");
  }
  code = zx_text(r, code);
  put(r, s, "code", code);
  ZxValue hints = field(r, args[0], "compilationHints");
  if (hints.type != ZX_VOID && (hints.type != ZX_ARRAY || hints.heap->length)) {
    dom_exception(r, "TypeError", "Unsupported shader compilation hints");
  }
  ZxValue label = field(r, args[0], "label");
  put(r, s, "label", label.type == ZX_VOID ? zx_utf8(r, "") : zx_text(r, label));
  put(r, s, "deviceState", state);
  GsParser parser = {.r = r,
                     .code = code,
                     .entries = zx_array(r, NULL, 0),
                     .overrides = zx_array(r, NULL, 0)},
           *p = &parser;
  put(r, s, "entries", p->entries);
  put(r, s, "overrides", p->overrides);
  gs_next(p);
  while (!p->error && *p->token) {
    if (gs_take(p, "override")) {
      gs_override(p);
    } else {
      gs_entry(p);
    }
  }
  if (p->storage) {
    gs_fail(p, "Expected compute entry after storage declaration");
  }
  ZxValue messages = zx_array(r, NULL, 0), info = own_fields(r);
  if (p->error) {
    zx_array_push(r, messages, gs_message(p, scope));
  }
  put(r, info, "messages", frozen_list(r, messages));
  put(r, s, "info", gpu_new(r, scope, "GPUCompilationInfo", info));
  put(r, s, "valid", zx_boolean(!p->error));
  put(r, s, "invalid", zx_boolean(p->error != NULL));
  if (p->error) {
    gpu_validation(r, state, p->error);
  }
  ZxValue module = gpu_new(r, scope, "GPUShaderModule", s);
  r->roots = roots.parent;
  return module;
}
