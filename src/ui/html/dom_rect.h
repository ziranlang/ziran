#include "zx/numeric_views.h"

/* A rectangle owns four unrestricted doubles. The edges are computed on each
 * read, including for negative dimensions. Keep the state off the property
 * list so that a snapshot can be extended without exposing its storage. */
enum {
  RECT_X,
  RECT_Y,
  RECT_WIDTH,
  RECT_HEIGHT,
  RECT_TOP,
  RECT_RIGHT,
  RECT_BOTTOM,
  RECT_LEFT,
  RECT_FIELDS
};

static const char *const rect_names[] = {"x",   "y",     "width",  "height",
                                         "top", "right", "bottom", "left"};
static int node_class_named(const char *);

static ZxValue make_rect(ZxRuntime *r, Node *doc, int writable, ZxValue *values) {
  const char *name = writable ? "DOMRect" : "DOMRectReadOnly";
  ZxValue proto = node_prototype(r, doc, node_class_named(name));
  ZxValue args[] = {zx_void(), host_state(r).heap->items[HOST_RECT_KEY],
                    zx_utf8(r, name), zx_array(r, values, 4), proto};
  push(r, args[3], zx_boolean(writable));
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), args, 5);
}

static ZxValue *rect_state(ZxRuntime *r, ZxValue receiver, int writable) {
  ZxValue args[] = {receiver, host_state(r).heap->items[HOST_RECT_KEY]};
  ZxValue state = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), args, 2);
  if (state.type != ZX_ARRAY || (writable && !zx_truth(state.heap->items[4]))) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  return state.heap->items;
}

static ZxValue rect_value(ZxValue *v, int slot) {
  if (slot < 4) {
    return v[slot];
  }
  int axis = slot == RECT_TOP || slot == RECT_BOTTOM;
  double start = v[axis].number, end = start + v[axis + 2].number;
  if (isnan(end)) {
    return zx_number(end);
  }
  return zx_number(slot == RECT_TOP || slot == RECT_LEFT ? fmin(start, end)
                                                         : fmax(start, end));
}

static ZxValue rect_get(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  /* The mutable prototype redeclares its four getters with a narrower brand. */
  int slot = (int)args[0].number;
  return rect_value(rect_state(r, args[1].heap->items[0], slot >= RECT_FIELDS),
                    slot % RECT_FIELDS);
}

static int rect_symbol_or_bigint(ZxValue value) {
  return zx_is_symbol(value) || (value.type == ZX_USERDATA &&
                                 !strcmp(value.heap->userdata_class->name, "BigInt"));
}

static ZxValue rect_number(ZxRuntime *r, ZxValue value) {
  if (rect_symbol_or_bigint(value)) {
    dom_exception(r, "TypeError", "Cannot convert to a double.");
  }
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMBER), &value, 1);
}

static ZxValue rect_set(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  ZxValue *v = rect_state(r, args[1].heap->items[0], 1);
  ZxValue value = args[1].heap->length > 1 ? args[1].heap->items[1] : zx_void();
  v[(int)args[0].number] = rect_number(r, value);
  return zx_void();
}

static ZxValue rect_json(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  ZxValue *v = rect_state(r, args[1].heap->items[0], 0);
  ZxValue object = zx_object(r, NULL, NULL, 0);
  for (int i = 0; i < RECT_FIELDS; i++) {
    put(r, object, rect_names[i], rect_value(v, i));
  }
  return object;
}

/* Geometry objects share a realm and private coordinate storage. Matrix slots
 * are column-major, matching the Web IDL sequence and typed-array order. */
enum {
  GEO_POINT_RO,
  GEO_POINT,
  GEO_MATRIX_RO,
  GEO_MATRIX,
  GEO_QUAD,
  GEO_SVG_POINT,
  GEO_SVG_MATRIX,
  GEO_SVG_RECT,
  GEO_COUNT
};

enum { GEO_KIND, GEO_DOC, GEO_2D, GEO_DATA };

static const char *const geo_types[] = {
    "DOMPointReadOnly", "DOMPoint", "DOMMatrixReadOnly", "DOMMatrix",
    "DOMQuad",          "SVGPoint", "SVGMatrix",         "SVGRect"};
static const char *const geo_coords[] = {"x", "y", "z", "w"};
static const char *const geo_points[] = {"p1", "p2", "p3", "p4"};
static const char *const geo_fields[] = {
    "m11", "m12", "m13", "m14", "m21", "m22", "m23",  "m24",
    "m31", "m32", "m33", "m34", "m41", "m42", "m43",  "m44",
    "a",   "b",   "c",   "d",   "e",   "f",   "is2D", "isIdentity"};
static const int geo_affine[] = {0, 1, 4, 5, 12, 13};

static int geo_kind(const char *name) {
  for (int i = 0; i < GEO_COUNT; i++) {
    if (!strcmp(name, geo_types[i])) {
      return i;
    }
  }
  return -1;
}

static ZxValue *geo_state(ZxRuntime *r, ZxValue object, int kind) {
  ZxValue *s = webidl_state(r, object, HOST_GEOMETRY_KEY).heap->items;
  if (s[GEO_KIND].number != kind && !((kind == GEO_POINT_RO || kind == GEO_MATRIX_RO) &&
                                      s[GEO_KIND].number == kind + 1)) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  return s;
}

static ZxValue geo_make(ZxRuntime *r, Node *doc, int kind, const double *data, int flat,
                        const ZxValue *points) {
  ZxValue s[GEO_DATA + 16] = {zx_number(kind), doc->self, zx_boolean(flat)};
  int n =
      (kind == GEO_MATRIX || kind == GEO_MATRIX_RO || kind == GEO_SVG_MATRIX) ? 16 : 4;
  for (int i = 0; i < n; i++) {
    s[GEO_DATA + i] = points ? points[i] : zx_number(data[i]);
  }
  const char *name = geo_types[kind];
  ZxValue proto = node_prototype(r, doc, node_class_named(name));
  return webidl_instance(r, HOST_GEOMETRY_KEY, name, zx_array(r, s, GEO_DATA + n),
                         proto);
}

static ZxValue geo_member(ZxRuntime *r, ZxValue dict, const char *key) {
  if (dict.type == ZX_NULL || dict.type == ZX_VOID) {
    return zx_void();
  }
  if (!webidl_object(dict)) {
    dom_exception(r, "TypeError", "Expected a geometry dictionary");
  }
  return field(r, dict, key);
}

static double geo_double(ZxRuntime *r, ZxValue v, double def) {
  return v.type == ZX_VOID ? def : webidl_number(r, v).number;
}

static void geo_point_init(ZxRuntime *r, ZxValue init, double *p) {
  const int order[] = {3, 0, 1, 2};
  for (int i = 0; i < 4; i++) {
    int k = order[i];
    p[k] = geo_double(r, geo_member(r, init, geo_coords[k]), k == 3);
  }
}

static int geo_flat_slot(int i) {
  return i == 0 || i == 1 || i == 4 || i == 5 || i == 12 || i == 13;
}

static void geo_identity(double *m) {
  for (int i = 0; i < 16; i++) {
    m[i] = i % 5 == 0;
  }
}

static int geo_matrix_init(ZxRuntime *r, ZxValue init, double *m) {
  geo_identity(m);
  double values[6];
  int given[6], conflict = 0;
  for (int i = 0; i < 6; i++) {
    ZxValue v = geo_member(r, init, geo_fields[16 + i]);
    given[i] = v.type != ZX_VOID;
    values[i] = geo_double(r, v, 0);
  }
  for (int i = 0; i < 6; i++) {
    int k = geo_affine[i];
    ZxValue v = geo_member(r, init, geo_fields[k]);
    m[k] = geo_double(r, v, given[i] ? values[i] : m[k]);
    if (given[i] && m[k] != values[i] && !(isnan(values[i]) && isnan(m[k]))) {
      conflict = 1;
    }
  }
  ZxValue is2d = geo_member(r, init, "is2D");
  int flat = 1;
  for (int i = 0; i < 16; i++) {
    if (!geo_flat_slot(i)) {
      m[i] = geo_double(r, geo_member(r, init, geo_fields[i]), m[i]);
      if (m[i] != (i % 5 == 0)) {
        flat = 0;
      }
    }
  }
  if (conflict || (!flat && zx_truth(is2d))) {
    dom_exception(r, "TypeError", "Inconsistent DOMMatrixInit members");
  }
  return flat && (is2d.type == ZX_VOID || zx_truth(is2d));
}

static int geo_sequence(ZxRuntime *r, ZxValue value, double *m, int expected) {
  if (expected) {
    int actual = 0;
    size_t length = 0;
    zx_numeric_elements(value, &actual, &length);
    if (actual != expected || !zx_buffer_attached(zx_view_storage(value))) {
      dom_exception(r, "TypeError", "Expected an attached floating point array");
    }
  }
  ZxValue array = zx_call(r, zx_builtin(r, ZX_BUILTIN_ARRAY_FROM), &value, 1);
  size_t n = array.heap->length;
  if (n != 6 && n != 16) {
    dom_exception(r, "TypeError", "A matrix requires 6 or 16 values");
  }
  geo_identity(m);
  for (size_t i = 0; i < n; i++) {
    m[n == 6 ? geo_affine[i] : (int)i] = webidl_number(r, array.heap->items[i]).number;
  }
  return n == 6;
}

static int geo_css_matrix(ZxRuntime *r, ZxValue value, double *m) {
  char *text = zx_to_utf8(r, zx_text(r, value));
  geo_identity(m);
  if (!*text || !strcasecmp(text, "none")) {
    free(text);
    return 1;
  }
  int valid = !strchr(text, '%') && css_supports_declaration("transform", text);
  int flat = strncasecmp(text, "matrix3d(", 9) != 0;
  if (valid && flat) {
    size_t n = strlen(text) + 256;
    char *buf = malloc(n);
    if (!buf) {
      zx_error("out of memory");
    }
    strcpy(buf, text);
    free(text);
    text = buf;
    computed_transform(text, n, 0, 0);
    valid = !strncmp(text, "matrix(", 7);
  }
  if (valid) {
    const char *p = text + (flat ? 7 : 9);
    int n = flat ? 6 : 16;
    for (int i = 0; i < n; i++) {
      char *end;
      double v = ascii_strtod(p, &end);
      if (end == p || !isfinite(v)) {
        valid = 0;
        break;
      }
      m[flat ? geo_affine[i] : i] = v;
      p = end + strspn(end, " \t\r\n");
      if (*p != (i == n - 1 ? ')' : ',')) {
        valid = 0;
        break;
      }
      p++;
    }
    if (valid && p[strspn(p, " \t\r\n")]) {
      valid = 0;
    }
  }
  free(text);
  if (!valid) {
    throw_dom_exception(r, "SyntaxError", "Invalid CSS transformation matrix");
  }
  return flat;
}

enum { GEO_NEW, GEO_FROM_DICT, GEO_FROM_RECT, GEO_FROM_F32, GEO_FROM_F64 };

static ZxValue geo_init(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count,
                        int mode) {
  Node *doc = unwrap(fn.heap->items[0]);
  int kind = (int)fn.heap->items[1].number;
  double data[16] = {0};
  int flat = 1;
  ZxValue init = count ? args[0] : zx_void();
  if (kind == GEO_QUAD) {
    ZxValue points[4] = {zx_void(), zx_void(), zx_void(), zx_void()};
    ZxRoots roots = {r->roots, points, 4};
    r->roots = &roots;
    if (mode == GEO_FROM_RECT) {
      const int order[] = {3, 2, 0, 1};
      for (int i = 0; i < 4; i++) {
        int k = order[i];
        data[k] = geo_double(r, geo_member(r, init, rect_names[k]), 0);
      }
    }
    for (int i = 0; i < 4; i++) {
      double p[] = {data[0], data[1], 0, 1};
      if (mode == GEO_FROM_RECT) {
        if (i == 1 || i == 2) {
          p[0] += data[2];
        }
        if (i >= 2) {
          p[1] += data[3];
        }
      } else {
        geo_point_init(r,
                       mode == GEO_FROM_DICT ? geo_member(r, init, geo_points[i])
                       : (size_t)i < count   ? args[i]
                                             : zx_void(),
                       p);
      }
      points[i] = geo_make(r, doc, GEO_POINT, p, 1, NULL);
    }
    ZxValue result = geo_make(r, doc, kind, NULL, 1, points);
    r->roots = roots.parent;
    return result;
  }
  if (kind <= GEO_POINT) {
    if (mode == GEO_FROM_DICT) {
      geo_point_init(r, init, data);
    } else {
      for (int i = 0; i < 4; i++) {
        data[i] = geo_double(r, (size_t)i < count ? args[i] : zx_void(), i == 3);
      }
    }
  } else if (mode == GEO_FROM_DICT) {
    flat = geo_matrix_init(r, init, data);
  } else if (mode == GEO_FROM_F32 || mode == GEO_FROM_F64) {
    flat = geo_sequence(r, init, data, mode == GEO_FROM_F32 ? ZX_TA_F32 : ZX_TA_F64);
  } else if (init.type == ZX_VOID) {
    geo_identity(data);
  } else if (webidl_object(init) &&
             zx_get(r, init, well_known(r, "iterator")).type != ZX_VOID) {
    flat = geo_sequence(r, init, data, 0);
  } else {
    flat = geo_css_matrix(r, init, data);
  }
  return geo_make(r, doc, kind, data, flat, NULL);
}

static ZxValue geo_factory(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  return geo_init(r, fn, args, count, (int)fn.heap->items[2].number);
}

static ZxValue geo_read(ZxValue *s, int i) {
  if (i == 22) {
    return s[GEO_2D];
  }
  if (i == 23) {
    for (int j = 0; j < 16; j++) {
      if (s[GEO_DATA + j].number != (j % 5 == 0)) {
        return zx_boolean(0);
      }
    }
    return zx_boolean(1);
  }
  return s[GEO_DATA + (i < 16 ? i : geo_affine[i - 16])];
}

static void svg_rect_read(ZxValue);
static void svg_geometry_write(ZxRuntime *, ZxValue, int, int, ZxValue);

static ZxValue geo_access(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  int op = (int)args[0].number, kind = abs(op) / 32, i = abs(op) % 32;
  ZxValue *s = geo_state(r, args[1].heap->items[0], kind);
  if (op >= 0) {
    if (kind == GEO_SVG_RECT) {
      svg_rect_read(webidl_state(r, args[1].heap->items[0], HOST_GEOMETRY_KEY));
    }
    return geo_read(s, i);
  }
  int k = i < 16 ? i : geo_affine[i - 16];
  ZxValue v =
      webidl_number(r, args[1].heap->length > 1 ? args[1].heap->items[1] : zx_void());
  if (kind >= GEO_SVG_POINT && !isfinite(v.number)) {
    dom_exception(r, "TypeError", "Expected a finite SVG coordinate");
  }
  if (kind >= GEO_SVG_POINT) {
    svg_geometry_write(r, webidl_state(r, args[1].heap->items[0], HOST_GEOMETRY_KEY),
                       kind, k, v);
    return zx_void();
  }
  s[GEO_DATA + k] = v;
  if (kind == GEO_MATRIX && !geo_flat_slot(k) && v.number != (k % 5 == 0)) {
    s[GEO_2D] = zx_boolean(0);
  }
  return zx_void();
}

/* Post-multiplication composes a transform in local coordinates. */
static void geo_product(double *out, const double *a, const double *b) {
  double result[16] = {0};
  for (int j = 0; j < 4; j++) {
    for (int i = 0; i < 4; i++) {
      for (int k = 0; k < 4; k++) {
        result[4 * j + i] += a[4 * k + i] * b[4 * j + k];
      }
    }
  }
  memcpy(out, result, sizeof result);
}

static void geo_translate(double *m, double x, double y, double z) {
  for (int i = 0; i < 4; i++) {
    m[12 + i] += m[i] * x + m[4 + i] * y + m[8 + i] * z;
  }
}

static void geo_rotate(double *m, double x, double y, double z, double angle) {
  double length = hypot(x, hypot(y, z));
  if (!length) {
    return;
  }
  x /= length;
  y /= length;
  z /= length;
  double a = angle * (acos(-1) / 180), c = cos(a), s = sin(a), t = 1 - c;
  double rot[] = {t * x * x + c,
                  t * x * y + s * z,
                  t * x * z - s * y,
                  0,
                  t * x * y - s * z,
                  t * y * y + c,
                  t * y * z + s * x,
                  0,
                  t * x * z + s * y,
                  t * y * z - s * x,
                  t * z * z + c,
                  0,
                  0,
                  0,
                  0,
                  1};
  geo_product(m, m, rot);
}

static int geo_inverse(double *m) {
  double work[4][8];
  for (int i = 0; i < 4; i++) {
    for (int j = 0; j < 4; j++) {
      work[i][j] = m[4 * j + i];
      work[i][j + 4] = i == j;
    }
  }
  for (int k = 0; k < 4; k++) {
    int best = k;
    for (int i = k + 1; i < 4; i++) {
      if (fabs(work[i][k]) > fabs(work[best][k])) {
        best = i;
      }
    }
    double pivot = work[best][k];
    if (!pivot || !isfinite(pivot)) {
      for (int j = 0; j < 16; j++) {
        m[j] = NAN;
      }
      return 0;
    }
    for (int j = 0; j < 8; j++) {
      double v = work[best][j];
      work[best][j] = work[k][j];
      work[k][j] = v / pivot;
    }
    for (int i = 0; i < 4; i++) {
      if (i != k) {
        double scale = work[i][k];
        for (int j = 0; j < 8; j++) {
          work[i][j] -= scale * work[k][j];
        }
      }
    }
  }
  for (int i = 0; i < 4; i++) {
    for (int j = 0; j < 4; j++) {
      m[4 * j + i] = work[i][4 + j];
    }
  }
  return 1;
}

static ZxValue geo_string(ZxRuntime *r, const double *m, int flat) {
  char text[768];
  size_t used =
      (size_t)snprintf(text, sizeof text, "%s(", flat ? "matrix" : "matrix3d");
  for (int i = 0; i < (flat ? 6 : 16); i++) {
    double value = m[flat ? geo_affine[i] : i];
    if (!isfinite(value)) {
      throw_dom_exception(r, "InvalidStateError",
                          "Cannot serialize non-finite matrix values");
    }
    char *v = zx_to_utf8(r, zx_text(r, zx_number(value)));
    used += (size_t)snprintf(text + used, sizeof text - used, "%s%s", i ? ", " : "", v);
    free(v);
  }
  text[used++] = ')';
  return zx_utf8_bytes(r, text, used);
}

static int geo_transform(ZxRuntime *r, const char *method, double *m, int flat,
                         const ZxValue *args, size_t n) {
  double t[16];
  geo_identity(t);
  ZxValue first = n ? args[0] : zx_void();
  if (!strcmp(method, "setMatrixValue")) {
    return geo_css_matrix(r, first, m);
  }
  if (token_in("multiply multiplySelf preMultiplySelf", method)) {
    int other = geo_matrix_init(r, first, t);
    if (!strcmp(method, "preMultiplySelf")) {
      geo_product(m, t, m);
    } else {
      geo_product(m, m, t);
    }
    return flat && other;
  }
  if (token_in("inverse invertSelf", method)) {
    return geo_inverse(m) && flat;
  }
  if (token_in("flipX flipY", method)) {
    int start = method[4] == 'X' ? 0 : 4;
    for (int i = 0; i < 4; i++) {
      m[i + start] = -m[i + start];
    }
    return flat;
  }
  int uniform = !strncmp(method, "scale3d", 7), scaling = !strncmp(method, "scale", 5);
  int limit = uniform                                    ? 4
              : !strcmp(method, "scaleNonUniform")       ? 2
              : scaling                                  ? 6
              : !strncmp(method, "skew", 4)              ? 1
              : !strncmp(method, "rotateFromVector", 16) ? 2
              : !strncmp(method, "rotateAxisAngle", 15)  ? 4
                                                         : 3;
  double v[6] = {0};
  for (int i = 0; i < limit; i++) {
    double def = scaling && i == 0 ? 1 : 0;
    if (scaling && !uniform) {
      if (i == 1) {
        def = !strcmp(method, "scaleNonUniform") ? 1 : v[0];
      }
      if (i == 2) {
        def = 1;
      }
    }
    v[i] = geo_double(r, (size_t)i < n ? args[i] : zx_void(), def);
  }
  if (scaling) {
    double *o = v + (uniform ? 1 : 3);
    double factor[] = {v[0], uniform ? v[0] : v[1],
                       uniform      ? v[0]
                       : limit == 2 ? 1
                                    : v[2]};
    geo_translate(m, o[0], o[1], o[2]);
    for (int i = 0; i < 12; i++) {
      m[i] *= factor[i / 4];
    }
    geo_translate(m, -o[0], -o[1], -o[2]);
    return flat && factor[2] == 1 && o[2] == 0;
  }
  if (!strncmp(method, "translate", 9)) {
    geo_translate(m, v[0], v[1], v[2]);
    return flat && v[2] == 0;
  }
  if (!strncmp(method, "skew", 4)) {
    t[method[4] == 'X' ? 4 : 1] = tan(v[0] * (acos(-1) / 180));
    geo_product(m, m, t);
    return flat;
  }
  if (!strncmp(method, "rotateFromVector", 16)) {
    geo_rotate(m, 0, 0, 1, atan2(v[1], v[0]) * (180 / acos(-1)));
    return flat;
  }
  if (!strncmp(method, "rotateAxisAngle", 15)) {
    geo_rotate(m, v[0], v[1], v[2], v[3]);
    return flat && v[0] == 0 && v[1] == 0;
  }
  if ((n < 2 || args[1].type == ZX_VOID) && (n < 3 || args[2].type == ZX_VOID)) {
    v[2] = v[0];
    v[0] = 0;
  }
  geo_rotate(m, 0, 0, 1, v[2]);
  geo_rotate(m, 0, 1, 0, v[1]);
  geo_rotate(m, 1, 0, 0, v[0]);
  return flat && !v[0] && !v[1];
}

static const char *const geo_methods[] = {
    "toJSON matrixTransform",
    "",
    "toJSON toString toFloat32Array toFloat64Array transformPoint multiply rotate "
    "rotateAxisAngle rotateFromVector scale scale3d scaleNonUniform skewX skewY "
    "translate flipX flipY inverse",
    "multiplySelf preMultiplySelf rotateSelf rotateAxisAngleSelf rotateFromVectorSelf "
    "scaleSelf scale3dSelf skewXSelf skewYSelf translateSelf invertSelf setMatrixValue",
    "toJSON getBounds",
    "matrixTransform",
    "multiply inverse translate scale scaleNonUniform rotate rotateFromVector flipX "
    "flipY skewX skewY",
    ""};

static ZxValue geo_method(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  ZxValue *info = args[0].heap->items, *call = args[1].heap->items;
  int kind = (int)info[0].number;
  char name[64];
  member_name(info[1], name);
  ZxValue *s = geo_state(r, call[0], kind);
  Node *doc = unwrap(s[GEO_DOC]);
  size_t n = args[1].heap->length - 1;
  ZxValue first = n ? call[1] : zx_void();
  if (kind == GEO_SVG_POINT) {
    ZxValue *a = geo_state(r, first, GEO_SVG_MATRIX) + GEO_DATA;
    double x = s[GEO_DATA].number, y = s[GEO_DATA + 1].number;
    double q[] = {a[0].number * x + a[4].number * y + a[12].number,
                  a[1].number * x + a[5].number * y + a[13].number, 0, 1};
    return geo_make(r, doc, GEO_SVG_POINT, q, 1, NULL);
  }
  if (!strcmp(name, "toJSON")) {
    ZxValue result = zx_object(r, NULL, NULL, 0);
    int matrix = kind == GEO_MATRIX_RO;
    const char *const *names = matrix             ? geo_fields
                               : kind == GEO_QUAD ? geo_points
                                                  : geo_coords;
    for (int i = 0; i < (matrix ? 24 : 4); i++) {
      put(r, result, names[i], geo_read(s, i));
    }
    return result;
  }
  if (kind == GEO_QUAD) {
    double lo[] = {INFINITY, INFINITY}, hi[] = {-INFINITY, -INFINITY};
    for (int i = 0; i < 4; i++) {
      ZxValue *p = geo_state(r, s[GEO_DATA + i], GEO_POINT);
      for (int j = 0; j < 2; j++) {
        double x = p[GEO_DATA + j].number;
        if (isnan(x) || x < lo[j]) {
          lo[j] = x;
        }
        if (isnan(x) || x > hi[j]) {
          hi[j] = x;
        }
      }
    }
    ZxValue box[] = {zx_number(lo[0]), zx_number(lo[1]), zx_number(hi[0] - lo[0]),
                     zx_number(hi[1] - lo[1])};
    return make_rect(r, doc, 1, box);
  }
  double m[16], p[4];
  int flat = zx_truth(s[GEO_2D]);
  if (kind == GEO_POINT_RO) {
    geo_matrix_init(r, first, m);
    for (int i = 0; i < 4; i++) {
      p[i] = s[GEO_DATA + i].number;
    }
  } else {
    for (int i = 0; i < 16; i++) {
      m[i] = s[GEO_DATA + i].number;
    }
  }
  if (kind == GEO_POINT_RO || !strcmp(name, "transformPoint")) {
    if (kind != GEO_POINT_RO) {
      geo_point_init(r, first, p);
    }
    double q[4] = {0};
    for (int i = 0; i < 4; i++) {
      for (int j = 0; j < 4; j++) {
        q[i] += m[4 * j + i] * p[j];
      }
    }
    return geo_make(r, doc, GEO_POINT, q, 1, NULL);
  }
  if (!strcmp(name, "toString")) {
    return geo_string(r, m, flat);
  }
  if (!strncmp(name, "toFloat", 7)) {
    ZxValue init[] = {zx_number(name[7] == '3' ? ZX_TA_F32 : ZX_TA_F64),
                      zx_number(ZX_TA_NEW), zx_array(r, s + GEO_DATA, 16)};
    return zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMERIC_ARRAY), init, 3);
  }
  if (kind == GEO_SVG_MATRIX) {
    if (!strcmp(name, "multiply")) {
      ZxValue *other = geo_state(r, first, GEO_SVG_MATRIX) + GEO_DATA;
      double right[16];
      for (int i = 0; i < 16; i++) {
        right[i] = other[i].number;
      }
      geo_product(m, m, right);
    } else if (!strcmp(name, "inverse")) {
      if (!geo_inverse(m)) {
        throw_dom_exception(r, "InvalidStateError", "Matrix cannot be inverted");
      }
    } else {
      size_t required = token_in("translate scaleNonUniform rotateFromVector", name) ? 2
                        : token_in("flipX flipY", name)                              ? 0
                                                        : 1;
      if (n < required) {
        dom_exception(r, "TypeError", "Missing SVGMatrix argument");
      }
      ZxValue operands[2];
      for (size_t i = 0; i < required; i++) {
        operands[i] = webidl_number(r, call[i + 1]);
      }
      if (!strcmp(name, "rotateFromVector") &&
          (!operands[0].number || !operands[1].number)) {
        throw_dom_exception(r, "InvalidAccessError", "Invalid rotation vector");
      }
      geo_transform(r, name, m, 1, operands, required);
    }
    return geo_make(r, doc, GEO_SVG_MATRIX, m, 1, NULL);
  }
  flat = geo_transform(r, name, m, flat, call + 1, n);
  if (kind == GEO_MATRIX_RO) {
    return geo_make(r, doc, GEO_MATRIX, m, flat, NULL);
  }
  for (int i = 0; i < 16; i++) {
    s[GEO_DATA + i] = zx_number(m[i]);
  }
  s[GEO_2D] = zx_boolean(flat);
  return call[0];
}

static void geo_members(ZxRuntime *r, ZxValue type, ZxValue proto, int kind) {
  int matrix = kind == GEO_MATRIX || kind == GEO_MATRIX_RO,
      write = kind == GEO_POINT || kind == GEO_MATRIX || kind >= GEO_SVG_POINT;
  const char *const *fields = matrix             ? geo_fields
                              : kind == GEO_QUAD ? geo_points
                                                 : geo_coords;
  if (kind == GEO_SVG_RECT) {
    fields = rect_names;
  }
  if (kind == GEO_SVG_MATRIX) {
    fields = geo_fields;
  }
  int first = kind == GEO_SVG_MATRIX ? 16 : 0;
  int end = kind == GEO_SVG_POINT    ? 2
            : kind == GEO_SVG_MATRIX ? 22
            : matrix                 ? (write ? 22 : 24)
                                     : 4;
  for (int i = first; i < end; i++) {
    int slot = kind * 32 + i;
    char label[48];
    snprintf(label, sizeof label, "get %s", fields[i]);
    ZxValue desc = zx_object(r, NULL, NULL, 0);
    put(r, desc, "get", receiver_function(r, geo_access, zx_number(slot), label, 0));
    if (write) {
      label[0] = 's';
      put(r, desc, "set", receiver_function(r, geo_access, zx_number(-slot), label, 1));
    }
    put(r, desc, "enumerable", zx_boolean(1));
    put(r, desc, "configurable", zx_boolean(1));
    define_with(r, proto, zx_utf8(r, fields[i]), desc);
  }
  for (const char *p = geo_methods[kind]; *p;) {
    size_t len = strcspn(p, " ");
    char name[48];
    memcpy(name, p, len);
    name[len] = 0;
    p += len;
    if (*p) {
      p++;
    }
    ZxValue info[] = {zx_number(kind), zx_utf8(r, name)};
    ZxValue method = receiver_function(r, geo_method, zx_array(r, info, 2), name,
                                       !strcmp(name, "setMatrixValue"));
    define_with(r, proto, info[1], property_of(r, method, 1, 1));
  }
  if (kind >= GEO_SVG_POINT) {
    return;
  }
  const char *factories[] = {NULL,
                             matrix             ? "fromMatrix"
                             : kind == GEO_QUAD ? "fromQuad"
                                                : "fromPoint",
                             "fromRect", "fromFloat32Array", "fromFloat64Array"};
  for (int i = GEO_FROM_DICT; i <= GEO_FROM_F64; i++) {
    if ((i == GEO_FROM_RECT && kind != GEO_QUAD) || (i >= GEO_FROM_F32 && !matrix)) {
      continue;
    }
    ZxValue data[] = {type.heap->items[0], zx_number(kind), zx_number(i)};
    ZxValue f = zx_native_closure(r, geo_factory, data, 3);
    define_hidden(r, f, "name", zx_utf8(r, factories[i]), 0);
    define_hidden(r, f, "length", zx_number(i >= GEO_FROM_F32), 0);
    define_with(r, type, zx_utf8(r, factories[i]), property_of(r, f, 1, 1));
  }
}

static ZxValue rect_init(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count,
                         int dictionary) {
  if (fn.heap->items[1].type == ZX_NUMBER) {
    return geo_init(r, fn, args, count, GEO_NEW);
  }
  ZxValue init = dictionary && count ? args[0] : zx_void(), values[4];
  if (rect_symbol_or_bigint(init) || init.type == ZX_BOOLEAN ||
      init.type == ZX_NUMBER || init.type == ZX_STRING) {
    dom_exception(r, "TypeError", "Expected a DOMRectInit dictionary.");
  }
  /* Web IDL reads dictionary members in lexicographic order. */
  const int order[] = {RECT_HEIGHT, RECT_WIDTH, RECT_X, RECT_Y};
  for (int i = 0; i < 4; i++) {
    int slot = dictionary ? order[i] : i;
    ZxValue value = zx_void();
    if (dictionary) {
      if (init.type != ZX_VOID && init.type != ZX_NULL) {
        value = field(r, init, rect_names[slot]);
      }
    } else if ((size_t)i < count) {
      value = args[i];
    }
    values[slot] = value.type == ZX_VOID ? zx_number(0) : rect_number(r, value);
  }
  return make_rect(r, unwrap(fn.heap->items[0]), zx_truth(fn.heap->items[1]), values);
}

static ZxValue new_rect(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  dom_exception(r, "TypeError", "Please use the 'new' operator.");
}

static ZxValue rect_from(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  return rect_init(r, fn, args, count, 1);
}

static void rect_members(ZxRuntime *r, ZxValue type, ZxValue proto, int writable) {
  ZxValue from = zx_native_closure(r, rect_from, type.heap->items, 2);
  define_hidden(r, from, "name", zx_utf8(r, "fromRect"), 0);
  define_with(r, type, zx_utf8(r, "fromRect"), property_of(r, from, 1, 1));
  for (int i = 0; i < (writable ? 4 : RECT_FIELDS); i++) {
    ZxValue desc = zx_object(r, NULL, NULL, 0);
    char title[24];
    snprintf(title, sizeof title, "get %s", rect_names[i]);
    put(r, desc, "get",
        receiver_function(r, rect_get, zx_number(i + RECT_FIELDS * writable), title,
                          0));
    if (writable) {
      title[0] = 's';
      put(r, desc, "set", receiver_function(r, rect_set, zx_number(i), title, 1));
    }
    put(r, desc, "enumerable", zx_boolean(1));
    put(r, desc, "configurable", zx_boolean(1));
    define_with(r, proto, zx_utf8(r, rect_names[i]), desc);
  }
  if (!writable) {
    ZxValue method = receiver_function(r, rect_json, zx_void(), "toJSON", 0);
    define_with(r, proto, zx_utf8(r, "toJSON"), property_of(r, method, 1, 1));
  }
}
