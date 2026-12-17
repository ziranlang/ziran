/* ArrayBuffer storage and numeric views. Every view traces the
 * same buffer object. Use memcpy for scalar access so mixed views have no
 * alignment or C aliasing requirements. */
#include "numeric_views.h"

/* A shared memory grow creates a new buffer with a larger visible length.
 * Old views keep their bounds and access the same backing bytes. */
typedef struct {
  size_t references;
  unsigned char *data;
} SharedBytes;

typedef struct {
  size_t size, maximum, references;
  int detached, linear, resizable, shareable;
  SharedBytes *shared;
  unsigned char bytes[];
} NumericBuffer;

typedef struct {
  ZxViewSpan span;
  ZxValue buffer;
  size_t offset, length;
  int kind;
  unsigned width;
  ZxRuntime *runtime;
  size_t initial_offset, initial_length;
  int tracking;
} NumericView;

_Static_assert(offsetof(NumericView, span) == 0,
               "compiled fixed word accesses use the numeric view prefix");

static void trace_view(void *p, void (*mark)(ZxValue)) {
  mark(((NumericView *)p)->buffer);
}

static void release_buffer(void *data) {
  NumericBuffer *buffer = data;
  if (--buffer->references) {
    return;
  }
  if (buffer->shared && !--buffer->shared->references) {
    free(buffer->shared->data);
    free(buffer->shared);
  }
  free(buffer);
}

static unsigned char *view_bytes(NumericView *view) {
  if (view->span.data) {
    return view->span.data;
  }
  NumericBuffer *buffer = view->buffer.heap->data;
  return buffer->shared->data + view->offset;
}

static const ZxClass buffer_class = {"ArrayBuffer", release_buffer, NULL};
static const ZxClass shared_buffer_class = {"SharedArrayBuffer", release_buffer, NULL};

static NumericBuffer *as_buffer(ZxValue v) {
  NumericBuffer *b = zx_userdata_data(v, &buffer_class);
  return b ? b : zx_userdata_data(v, &shared_buffer_class);
}

/* Offsets and fixed lengths are restored when a formerly out-of-bounds
 * view comes back into range. Tracking views expose only complete elements. */
static int refresh_view(NumericView *view) {
  NumericBuffer *b = as_buffer(view->buffer);
  size_t off = view->initial_offset;
  if (b->detached || off > b->size ||
      (!view->tracking && view->initial_length > (b->size - off) / view->width)) {
    view->length = view->offset = 0;
    return 0;
  }
  view->offset = off;
  view->length = view->tracking ? (b->size - off) / view->width : view->initial_length;
  return 1;
}

static const ZxClass view_class = {"TypedArray", free, trace_view};

static NumericView *as_view(ZxValue v) {
  NumericView *view = zx_userdata_data(v, &view_class);
  if (view) {
    refresh_view(view);
  }
  return view;
}

static int typed_array_object(ZxValue value) {
  return as_view(value) != NULL;
}

static int typed_array_valid_index(ZxValue value, double index) {
  NumericView *view = as_view(value);
  return view && isfinite(index) && index >= 0 && !signbit(index) &&
         trunc(index) == index && index < view->length;
}

/* CanonicalNumericIndexString keeps invalid indices separate from ordinary
 * named properties. In particular, the string "-0" never names an element. */
static int typed_index(ZxRuntime *r, ZxValue key, double *index) {
  if (key.type == ZX_NUMBER) {
    *index = key.number == 0 ? 0 : key.number;
    return 1;
  }
  if (key.type != ZX_STRING) {
    return 0;
  }
  if (named(key, "-0")) {
    *index = -0.0;
    return 1;
  }
  ZxValue number = zx_builtin_number(r, &key, 1);
  if (!equal(zx_text(r, number), key)) {
    return 0;
  }
  *index = number.number;
  return 1;
}

static ZxValue view_read(NumericView *view, size_t index) {
  if ((view->buffer.heap && !refresh_view(view)) || index >= view->length) {
    return zx_void();
  }
  const unsigned char *bytes = view_bytes(view) + index * view->width;
  switch (view->kind) {
  case ZX_TA_I8:
    return zx_number(*bytes < 128 ? *bytes : (int)*bytes - 256);
  case ZX_TA_U8:
  case ZX_TA_CLAMPED:
    return zx_number(*bytes);
  case ZX_TA_I16:
  case ZX_TA_U16: {
    uint16_t bits;
    memcpy(&bits, bytes, sizeof bits);
    return zx_number(view->kind == ZX_TA_I16 && bits >= 32768 ? (int)bits - 65536
                                                              : bits);
  }
  case ZX_TA_I32:
  case ZX_TA_U32: {
    uint32_t bits;
    memcpy(&bits, bytes, sizeof bits);
    return zx_number(view->kind == ZX_TA_I32 ? signed32(bits) : (double)bits);
  }
  case ZX_TA_BIG_I64:
  case ZX_TA_BIG_U64: {
    uint64_t bits;
    memcpy(&bits, bytes, sizeof bits);
    int negative = view->kind == ZX_TA_BIG_I64 && (bits >> 63);
    return big_value(view->runtime, big_parts(negative ? 0 - bits : bits, negative));
  }
  case ZX_TA_F16: {
    uint16_t bits;
    memcpy(&bits, bytes, sizeof bits);
    return zx_number(decode_half(bits));
  }
  case ZX_TA_F32: {
    float value;
    memcpy(&value, bytes, sizeof value);
    return zx_number(value);
  }
  case ZX_TA_F64: {
    double value;
    memcpy(&value, bytes, sizeof value);
    return zx_number(value);
  }
  default:
    zx_error("invalid view format");
  }
}

static unsigned char clamped_byte(double x) {
  if (!(x > 0)) {
    return 0;
  }
  if (x >= 255) {
    return 255;
  }
  unsigned lower = (unsigned)x;
  double delta = x - lower;
  return (unsigned char)(lower + (delta > 0.5 || (delta == 0.5 && (lower & 1))));
}

static ZxValue view_value(NumericView *view, ZxValue value) {
  return view->kind == ZX_TA_BIG_I64 || view->kind == ZX_TA_BIG_U64
             ? property_bigint(view->runtime, value)
             : zx_number(property_number(view->runtime, value));
}

/* Coercion can resize or detach the backing store. Only use a converted
 * value here, after the caller has finished running user code. */
static void view_write_converted(NumericView *view, size_t index, ZxValue value) {
  if ((view->buffer.heap && !refresh_view(view)) || index >= view->length) {
    return;
  }
  unsigned char *bytes = view_bytes(view) + index * view->width;
  if (big_data(value)) {
    uint64_t bits = big_low64(big_data(value));
    memcpy(bytes, &bits, sizeof bits);
    return;
  }
  double x = value.number;
  switch (view->kind) {
  case ZX_TA_I8:
  case ZX_TA_U8:
    *bytes = (unsigned char)uint32(x);
    break;
  case ZX_TA_CLAMPED:
    *bytes = clamped_byte(x);
    break;
  case ZX_TA_I16:
  case ZX_TA_U16: {
    uint16_t bits = (uint16_t)uint32(x);
    memcpy(bytes, &bits, sizeof bits);
    break;
  }
  case ZX_TA_I32:
  case ZX_TA_U32: {
    uint32_t bits = uint32(x);
    memcpy(bytes, &bits, sizeof bits);
    break;
  }
  case ZX_TA_F16: {
    uint16_t bits = encode_half(x);
    memcpy(bytes, &bits, sizeof bits);
    break;
  }
  case ZX_TA_F32: {
    float element = (float)x;
    memcpy(bytes, &element, sizeof element);
    break;
  }
  case ZX_TA_F64:
    memcpy(bytes, &x, sizeof x);
    break;
  default:
    zx_error("invalid view format");
  }
}

static void view_write(NumericView *view, size_t index, ZxValue value) {
  view_write_converted(view, index, view_value(view, value));
}

/* A Number index on a concrete numeric view needs neither a property string
 * nor an accessor call. Keep BigInt and effectful conversions in view_access.
 * The scalar helpers refresh the bounds, including after resize or detach. */
static bool typed_number_element(ZxValue target, ZxValue key, ZxValue *value,
                                 bool store) {
  NumericView *view = zx_userdata_data(target, &view_class);
  size_t index;
  if (!view || view->kind == ZX_TA_BIG_I64 || view->kind == ZX_TA_BIG_U64 ||
      !array_key(key, &index)) {
    return false;
  }
  if (store) {
    view_write_converted(view, index, *value);
  } else {
    *value = view_read(view, index);
  }
  return true;
}

static ZxValue buffer_method(ZxRuntime *, ZxValue, const ZxValue *, size_t);

/* Typed array indices and bound methods use view_access. Metadata follows
 * ordinary descriptors, including after a getter is removed or replaced. */
static int typed_metadata(ZxValue key) {
  return named(key, "length") || named(key, "byteLength") || named(key, "byteOffset") ||
         named(key, "buffer") || named(key, "BYTES_PER_ELEMENT");
}

static int numeric_record_property(ZxValue target, ZxValue key) {
  return buffer_or_data_view(target) ||
         (typed_metadata(key) && typed_array_object(target));
}

/* Internal slots belong to the receiver, even when a proxy or an inherited
 * property led us to a different buffer or view during lookup. */
static ZxValue buffer_get_as(ZxRuntime *r, ZxValue target, ZxValue key,
                             ZxValue receiver) {
  ZxValue fields = property_storage(r, target, 0);
  if (own_field(r, fields, key)) {
    return read_record_as(r, fields, key, receiver);
  }
  ZxValue proto = object_prototype(r, target);
  if (proto.type == ZX_OBJECT) {
    return read_record_as(r, proto, key, receiver);
  }
  if (proto.type == ZX_NULL) {
    return zx_void();
  }
  ZxValue params[] = {proto, key, receiver};
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_REFLECT_GET), params, 3);
}

/* Both GET followed by CALL and a direct METHOD must respect derived views.
 * Keep absence distinct from an explicit undefined or non-callable override. */
static int view_member(ZxRuntime *r, ZxValue value, ZxValue key, ZxValue *out) {
  ZxValue fields = property_storage(r, value, 0);
  if (own_field(r, fields, key)) {
    *out = read_record_as(r, fields, key, value);
    return 1;
  }
  ZxValue proto = value.heap->items[1];
  if (proto.type == ZX_OBJECT && zx_has(r, proto, key)) {
    *out = read_record_as(r, proto, key, value);
    return 1;
  }
  return 0;
}

static ZxValue view_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  ZxValue key = args[1];
  if (count == 2 && typed_metadata(key)) {
    return buffer_get_as(r, args[0], key, args[0]);
  }
  double numeric;
  if (typed_index(r, key, &numeric)) {
    key = zx_number(numeric);
    if (signbit(numeric)) {
      key = zx_number(NAN);
    }
  } else if (count == 2) {
    ZxValue member;
    if (view_member(r, args[0], key, &member)) {
      return member;
    }
  }
  if (count == 2 && named(key, "constructor")) {
    return zx_get(r, object_prototype(r, args[0]), key);
  }
  NumericView *view = as_view(args[0]);
  if (!view) {
    zx_error("unsupported ArrayBuffer member");
  }
  if (key.type == ZX_NUMBER) {
    if (!isfinite(key.number) || key.number < 0 || key.number > UINT32_MAX ||
        trunc(key.number) != key.number) {
      if (count == 3) {
        view_write(view, SIZE_MAX, args[2]);
      }
      return zx_void();
    }
    size_t index = (size_t)key.number;
    if (count == 3) {
      view_write(view, index, args[2]);
      return zx_void();
    }
    return index < view->length ? view_read(view, index) : zx_void();
  }
  if (count == 3) {
    if (!record_write(r, args[0], property_key(r, key), args[2], args[0])) {
      property_error(r, "cannot assign typed array property");
    }
    return zx_void();
  }
  if (view->kind != ZX_TA_DATA_VIEW && zx_is_symbol(key) &&
      equal(key, well_known_key(r, "iterator"))) {
    key = zx_utf8(r, "values");
  }
  if (view->kind != ZX_TA_DATA_VIEW &&
      (named(key, "keys") || named(key, "values") || named(key, "entries") ||
       named(key, "toLocaleString"))) {
    return sequence_member(r, ZX_USERDATA, args[0], key);
  }
  /* Dynamic receivers use GET then CALL instead of a direct METHOD opcode.
   * Bind exactly the operations supported by typed_method. */
  static const char *const methods[] = {
      "at",       "copyWithin",  "every",    "fill",          "filter",
      "find",     "findIndex",   "findLast", "findLastIndex", "forEach",
      "includes", "indexOf",     "join",     "lastIndexOf",   "map",
      "reduce",   "reduceRight", "reverse",  "set",           "slice",
      "some",     "sort",        "subarray", "toReversed",    "toSorted",
      "toString", "valueOf",     "with"};
  int supported = view->kind == ZX_TA_U8 &&
                  (named(key, "setFromBase64") || named(key, "setFromHex") ||
                   named(key, "toBase64") || named(key, "toHex"));
  for (size_t i = 0; !supported && i < sizeof methods / sizeof *methods; i++) {
    supported = named(key, methods[i]);
  }
  if (supported) {
    return sequence_member(r, ZX_USERDATA, args[0], key);
  }
  /* Missing properties, including the then property read during promise
     resolution, have the same value as on an ordinary object. */
  return zx_void();
}

static ZxValue buffer_object(ZxRuntime *r, NumericBuffer *data) {
  return zx_userdata(r, data->shareable ? &shared_buffer_class : &buffer_class, data,
                     zx_void());
}

static ZxValue allocate_buffer(ZxRuntime *r, size_t size, size_t maximum, int resizable,
                               int shareable) {
  /* Keep addresses stable for waiters and overlapping views. calloc reserves
   * zero-filled storage. Truncated bytes are erased before reuse. */
  if (size > maximum || maximum > UINT32_MAX ||
      maximum > SIZE_MAX - sizeof(NumericBuffer)) {
    numeric_range_error(r, "invalid buffer capacity");
  }
  NumericBuffer *data = calloc(1, sizeof *data + maximum);
  if (!data) {
    numeric_range_error(r, "cannot allocate buffer storage");
  }
  data->size = size;
  data->maximum = maximum;
  data->resizable = resizable;
  data->shareable = shareable;
  data->references = 1;
  r->allocation_bytes += maximum;
  return buffer_object(r, data);
}

static ZxValue new_buffer(ZxRuntime *r, size_t size) {
  return allocate_buffer(r, size, size, 0, 0);
}

static ZxValue new_view(ZxRuntime *r, int kind, ZxValue buffer, size_t offset,
                        size_t length) {
  NumericBuffer *storage = as_buffer(buffer);
  unsigned width = zx_typed_bytes(kind);
  if (storage && storage->detached) {
    property_error(r, "detached typed array buffer");
  }
  if (!storage || !width || offset % width || offset > storage->size ||
      length > (storage->size - offset) / width) {
    numeric_range_error(r, "invalid or misaligned typed array view");
  }
  NumericView *view = malloc(sizeof *view);
  if (!view) {
    zx_error("out of memory");
  }
  *view = (NumericView){
      .span = {storage->shared ? NULL : storage->bytes + offset, &storage->detached},
      .buffer = buffer,
      .offset = offset,
      .length = length,
      .kind = kind,
      .width = width,
      .runtime = r,
      .initial_offset = offset,
      .initial_length = length};
  ZxValue result =
      zx_userdata(r, &view_class, view, zx_native_closure(r, view_access, NULL, 0));
  if (kind == ZX_TA_U32 && !storage->shared && !storage->resizable &&
      !storage->shareable && length <= UINT32_MAX / sizeof(uint32_t)) {
    result.heap->fixed_words = (uint32_t)length;
  }
  return result;
}

static ZxValue allocate_view(ZxRuntime *r, int kind, size_t length) {
  unsigned width = zx_typed_bytes(kind);
  if (!width || length > UINT32_MAX / width) {
    numeric_range_error(r, "invalid typed array length");
  }
  return new_view(r, kind, new_buffer(r, length * width), 0, length);
}

static size_t sequence_length(ZxValue value) {
  if (value.type == ZX_ARRAY) {
    return value.heap->length;
  }
  NumericView *view = as_view(value);
  if (!view) {
    zx_error("expected an array or numeric view");
  }
  return view->length;
}

static ZxValue sequence_item(ZxValue value, size_t index) {
  return value.type == ZX_ARRAY ? array_item(value.heap, index)
                                : view_read(as_view(value), index);
}

static ZxValue view_snapshot(ZxRuntime *r, NumericView *view) {
  ZxValue result = heap(r, ZX_ARRAY, view->length);
  for (size_t i = 0; i < view->length; i++) {
    result.heap->items[i] = view_read(view, i);
  }
  return result;
}

static void set_view(ZxRuntime *r, NumericView *dest, size_t offset, ZxValue source) {
  NumericView *other = as_view(source);
  if (!refresh_view(dest) || (other && !refresh_view(other))) {
    property_error(r, "out-of-bounds typed array");
  }
  size_t count = sequence_length(source);
  if (offset > dest->length || count > dest->length - offset) {
    numeric_range_error(r, "source does not fit in typed array");
  }
  if (other && other->kind == dest->kind) {
    memmove(view_bytes(dest) + offset * dest->width, view_bytes(other),
            count * dest->width);
    return;
  }
  if (other && other->buffer.heap == dest->buffer.heap) {
    source = view_snapshot(r, other);
  }
  // C word snapshots and 32-bit typed arrays store the same bit pattern.
  // Resolve the view once per span and avoid a modulo for in-range words.
  if (count && source.type == ZX_ARRAY &&
      (dest->kind == ZX_TA_I32 || dest->kind == ZX_TA_U32)) {
    unsigned char *bytes = view_bytes(dest) + offset * sizeof(uint32_t);
    for (size_t i = 0; i < count; i++) {
      ZxValue item = array_item(source.heap, i);
      if (item.type != ZX_NUMBER) {
        for (; i < count; i++) {
          view_write(dest, offset + i, array_item(source.heap, i));
        }
        return;
      }
      double x = item.number;
      uint32_t bits = x >= 0 && x <= UINT32_MAX ? (uint32_t)x : uint32(x);
      memcpy(bytes + i * sizeof bits, &bits, sizeof bits);
    }
    return;
  }
  for (size_t i = 0; i < count; i++) {
    view_write(dest, offset + i, sequence_item(source, i));
  }
}

/* ToIndex accepts the entire safe integer range. The storage limit is
 * checked at allocation, after observable constructor and option getters. */
static double buffer_to_index(ZxRuntime *r, ZxValue value) {
  double index = trunc(property_number(r, value));
  if (index < 0 || index > 9007199254740991.0) {
    numeric_range_error(r, "invalid buffer index");
  }
  return isnan(index) ? 0 : index;
}

static size_t buffer_index(ZxRuntime *r, ZxValue value) {
  double index = buffer_to_index(r, value);
  if (index > (double)SIZE_MAX) {
    numeric_range_error(r, "buffer index exceeds address space");
  }
  return (size_t)index;
}

static ZxValue array_callback(ZxRuntime *, ZxValue, ZxValue *, size_t);

#include "typed_encoding.h"

static ZxValue typed_byte_decoder(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  int hex = zx_truth(fn.heap->items[0]);
  size_t limit = hex ? 1 : 2;
  return decode_view(r, NULL, hex, args, count < limit ? count : limit);
}

static ZxValue numeric_prototype(ZxRuntime *, ZxValue, int);

/* The closure describes the intrinsic, never the object it was read from.
 * A negative arity denotes an accessor. DataView operations also carry a scalar format.
 */
static void define_numeric_member(ZxRuntime *r, ZxValue proto, int kind,
                                  const char *name, int arity, int format) {
  ZxValue key = zx_utf8(r, name);
  ZxValue captures[] = {zx_number(kind), key, zx_number(format)};
  ZxValue fn = zx_native_closure(r, numeric_member, captures, 3);
  ZxValue fields = function_fields(r, fn, 1);
  ZxValue label = arity >= 0 ? key : zx_binary(r, 0, zx_utf8(r, "get "), key);
  builtin_field(r, fields, "name", label, PROP_CONFIG);
  builtin_field(r, fields, "length", zx_number(arity < 0 ? 0 : arity), PROP_CONFIG);
  if (arity >= 0) {
    builtin_field(r, proto, name, fn, PROP_WRITE | PROP_CONFIG);
  } else {
    put_field(r, proto, key, zx_void());
    save_state(r, proto, key,
               (PropertyState){.flags = PROP_CONFIG | PROP_ACCESSOR, .get = fn});
  }
}

#include "data_view.h"

/* Concrete numeric kinds start at one. The shared getters accept every
 * typed array kind and take the element width from the actual receiver. */
enum { TYPED_ARRAY_GETTER = 0 };

static void initialize_typed_array_getters(ZxRuntime *r, ZxValue proto) {
  define_numeric_member(r, proto, TYPED_ARRAY_GETTER, "buffer", -1, 0);
  define_numeric_member(r, proto, TYPED_ARRAY_GETTER, "byteLength", -1, 0);
  define_numeric_member(r, proto, TYPED_ARRAY_GETTER, "byteOffset", -1, 0);
  define_numeric_member(r, proto, TYPED_ARRAY_GETTER, "length", -1, 0);
}

static int buffer_or_data_view(ZxValue value) {
  return as_buffer(value) || zx_userdata_data(value, &data_view_class);
}

static void initialize_buffer_prototype(ZxRuntime *r, ZxValue proto, int kind) {
  ZxValue tag = well_known_key(r, "toStringTag");
  put_field(r, proto, tag, zx_utf8(r, zx_view_names[kind]));
  save_state(r, proto, tag, (PropertyState){.flags = PROP_CONFIG});
  if (kind == ZX_TA_DATA_VIEW) {
    define_numeric_member(r, proto, kind, "buffer", -1, 0);
    define_numeric_member(r, proto, kind, "byteLength", -1, 0);
    define_numeric_member(r, proto, kind, "byteOffset", -1, 0);
    initialize_data_view(r, proto);
    return;
  }
  int shared = kind == ZX_TA_SHARED_BUFFER;
  define_numeric_member(r, proto, kind, "byteLength", -1, 0);
  define_numeric_member(r, proto, kind, "maxByteLength", -1, 0);
  define_numeric_member(r, proto, kind, shared ? "growable" : "resizable", -1, 0);
  define_numeric_member(r, proto, kind, shared ? "grow" : "resize", 1, 0);
  define_numeric_member(r, proto, kind, "slice", 2, 0);
  if (!shared) {
    define_numeric_member(r, proto, kind, "detached", -1, 0);
    define_numeric_member(r, proto, kind, "transfer", 0, 0);
    define_numeric_member(r, proto, kind, "transferToFixedLength", 0, 0);
  }
}

static ZxValue numeric_member(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  return numeric_dispatch(r, fn, zx_void(), args, n);
}

static ZxValue numeric_dispatch(ZxRuntime *r, ZxValue fn, ZxValue receiver,
                                const ZxValue *args, size_t n) {
  int kind = (int)fn.heap->items[0].number;
  ZxValue key = fn.heap->items[1];
  if (kind == TYPED_ARRAY_GETTER) {
    NumericView *view = as_view(receiver);
    if (!view) {
      property_error(r, "incompatible TypedArray receiver");
    }
    if (named(key, "buffer")) {
      return view->buffer;
    }
    if (named(key, "byteOffset")) {
      return zx_number(view->offset);
    }
    return zx_number(named(key, "byteLength") ? view->length * view->width
                                              : view->length);
  }
  if (kind == ZX_TA_DATA_VIEW) {
    NumericView *view = zx_userdata_data(receiver, &data_view_class);
    if (!view) {
      property_error(r, "invalid DataView receiver");
    }
    int format = (int)fn.heap->items[2].number;
    if (format) {
      return data_view_method(r, view, format, key.heap->text[0] == 's', args, n);
    }
    if (named(key, "buffer")) {
      return view->buffer;
    }
    if (!refresh_view(view)) {
      property_error(r, "out-of-bounds DataView");
    }
    return zx_number(named(key, "byteOffset") ? view->offset : view->length);
  }
  NumericBuffer *buffer = as_buffer(receiver);
  if (!buffer || buffer->shareable != (kind == ZX_TA_SHARED_BUFFER)) {
    property_error(r, "incompatible buffer receiver");
  }
  if (named(key, "byteLength")) {
    return zx_number(buffer->size);
  }
  if (named(key, "maxByteLength")) {
    return zx_number(buffer->detached    ? 0
                     : buffer->resizable ? buffer->maximum
                                         : buffer->size);
  }
  if (named(key, "resizable") || named(key, "growable")) {
    return zx_boolean(buffer->resizable);
  }
  if (named(key, "detached")) {
    return zx_boolean(buffer->detached);
  }
  /* A detached resizable buffer still has its maximum slot. Coercion
   * precedes the detached check, unlike a fixed buffer's slot failure. */
  if (buffer->detached && n && !named(key, "slice")) {
    if (named(key, "resize")) {
      if (buffer->resizable) {
        property_number(r, args[0]);
      }
    } else {
      buffer_to_index(r, args[0]);
    }
  }
  ZxValue captured[] = {receiver, key};
  return zx_call(r, zx_native_closure(r, buffer_method, captured, 2), args, n);
}

/* A detached buffer retains its allocation until all views die, but no
 * existing view can read or modify those bytes after ownership changes. */
int zx_buffer_attached(ZxValue value) {
  NumericBuffer *buffer = as_buffer(value);
  return buffer && !buffer->detached;
}

int zx_buffer_transferable(ZxValue value) {
  NumericBuffer *buffer = zx_userdata_data(value, &buffer_class);
  return buffer && !buffer->detached && !buffer->linear;
}

ZxValue zx_linear_buffer(ZxRuntime *r, ZxValue previous, size_t bytes, int shared) {
  NumericBuffer *old = zx_userdata_data(previous, &buffer_class);
  if (old && (old->detached || !old->linear || !!old->shared != !!shared ||
              bytes < old->size)) {
    zx_error("invalid linear memory growth");
  }
  ZxValue value = new_buffer(r, shared ? 0 : bytes);
  NumericBuffer *buffer = zx_userdata_data(value, &buffer_class);
  buffer->linear = 1;
  if (!shared) {
    if (old) {
      memcpy(buffer->bytes, old->bytes, old->size);
      old->size = 0;
      old->detached = 1;
    }
    return value;
  }
  SharedBytes *storage = old ? old->shared : allocate(sizeof *storage);
  size_t length = old ? old->size : 0;
  unsigned char *data = realloc(storage->data, bytes ? bytes : 1);
  if (!data) {
    if (!old) {
      free(storage);
    }
    zx_error("out of memory");
  }
  memset(data + length, 0, bytes - length);
  storage->data = data;
  storage->references++;
  buffer->shared = storage;
  buffer->size = bytes;
  r->allocation_bytes += bytes - length;
  return value;
}

void zx_buffer_detach(ZxValue value) {
  NumericBuffer *buffer = zx_userdata_data(value, &buffer_class);
  if (!zx_buffer_transferable(value)) {
    zx_error("invalid buffer transfer");
  }
  buffer->size = 0;
  buffer->detached = 1;
}

ZxValue zx_buffer_copy(ZxRuntime *r, ZxValue value) {
  NumericBuffer *from = as_buffer(value);
  if (!from || from->detached || from->shared) {
    return zx_void();
  }
  if (from->shareable) {
    from->references++;
    return buffer_object(r, from);
  }
  ZxValue copy = allocate_buffer(r, from->size, from->maximum, from->resizable, 0);
  NumericBuffer *to = zx_userdata_data(copy, &buffer_class);
  memcpy(to->bytes, from->bytes, from->size);
  return copy;
}

ZxValue zx_numeric_array(ZxRuntime *r, int kind, const void *elements, size_t count) {
  ZxValue value = allocate_view(r, kind, count);
  NumericView *view = zx_userdata_data(value, &view_class);
  if (count) {
    memcpy(view_bytes(view), elements, count * view->width);
  }
  return value;
}

const void *zx_numeric_elements(ZxValue value, int *kind, size_t *count) {
  NumericView *view = as_view(value);
  if (!view) {
    return NULL;
  }
  *kind = view->kind;
  *count = view->length;
  return view_bytes(view);
}

ZxValue zx_view_storage(ZxValue value) {
  NumericView *view = as_view(value);
  if (!view) {
    view = zx_userdata_data(value, &data_view_class);
  }
  return view ? view->buffer : zx_void();
}

ZxValue zx_copy_view(ZxRuntime *r, ZxValue source, ZxValue buffer) {
  NumericView *view = as_view(source);
  if (view) {
    if (!refresh_view(view)) {
      property_error(r, "out-of-bounds typed array");
    }
    ZxValue result = new_view(r, view->kind, buffer, view->offset, view->length);
    as_view(result)->tracking = view->tracking;
    return result;
  }
  view = zx_userdata_data(source, &data_view_class);
  if (!view) {
    property_error(r, "expected a numeric view");
  }
  if (!refresh_view(view)) {
    property_error(r, "out-of-bounds DataView");
  }
  ZxValue args[] = {buffer, zx_number(view->offset), zx_number(view->length)};
  return new_data_view(r, args, view->tracking ? 2 : 3, zx_void());
}

static ZxValue construct_storage(ZxRuntime *r, int kind, const ZxValue *args,
                                 size_t count, ZxValue new_target) {
  if (kind == ZX_TA_DATA_VIEW) {
    return new_data_view(r, args, count, new_target);
  }
  double size = count ? buffer_to_index(r, args[0]) : 0;
  ZxValue maximum = count >= 2 && proxy_object(args[1])
                        ? zx_get(r, args[1], zx_utf8(r, "maxByteLength"))
                        : zx_void();
  int variable = maximum.type != ZX_VOID;
  double capacity = variable ? buffer_to_index(r, maximum) : size;
  if (size > capacity) {
    numeric_range_error(r, "initial buffer size exceeds maximum");
  }
  ZxValue proto = numeric_prototype(r, new_target, kind);
  if (capacity > UINT32_MAX) {
    numeric_range_error(r, "buffer capacity exceeds storage limit");
  }
  ZxValue result = allocate_buffer(r, (size_t)size, (size_t)capacity, variable,
                                   kind == ZX_TA_SHARED_BUFFER);
  result.heap->items[1] = proto;
  return result;
}

static ZxValue numeric_constructor(ZxRuntime *r, const ZxValue *args, size_t count) {
  if (count < 2 || args[0].type != ZX_NUMBER || args[1].type != ZX_NUMBER ||
      !(args[0].number >= ZX_TA_BUFFER && args[0].number < ZX_TA_COUNT) ||
      !(args[1].number >= ZX_TA_NEW && args[1].number <= ZX_TA_FROM_BASE64) ||
      trunc(args[0].number) != args[0].number ||
      trunc(args[1].number) != args[1].number) {
    zx_error("invalid numeric constructor");
  }
  int kind = (int)args[0].number, op = (int)args[1].number;
  args += 2;
  count -= 2;
  if (kind == ZX_TA_BUFFER && op == ZX_TA_IS_VIEW) {
    return zx_boolean(
        count && (as_view(args[0]) || zx_userdata_data(args[0], &data_view_class)));
  }
  if (zx_buffer_or_data_view(kind)) {
    if (op != ZX_TA_NEW) {
      zx_error("invalid buffer constructor");
    }
    return construct_storage(r, kind, args, count, zx_void());
  }
  if (op == ZX_TA_FROM_BASE64 || op == ZX_TA_FROM_HEX) {
    if (kind != ZX_TA_U8) {
      property_error(r, "byte codecs require Uint8Array");
    }
    size_t limit = op == ZX_TA_FROM_HEX ? 1 : 2;
    return decode_view(r, NULL, op == ZX_TA_FROM_HEX, args,
                       count < limit ? count : limit);
  }
  if (op == ZX_TA_OF || op == ZX_TA_FROM) {
    return typed_create(r, kind, op, zx_void(), args, count);
  }
  if (op != ZX_TA_NEW || count > 3) {
    zx_error("invalid typed array arguments");
  }
  ZxValue source = count ? args[0] : zx_void();
  if (op == ZX_TA_NEW && !proxy_object(source)) {
    return allocate_view(r, kind, buffer_index(r, source));
  }
  NumericBuffer *storage = as_buffer(source);
  if (op == ZX_TA_NEW && storage) {
    size_t offset = count >= 2 ? buffer_index(r, args[1]) : 0;
    unsigned width = zx_typed_bytes(kind);
    int remainder = count < 3 || args[2].type == ZX_VOID;
    if (offset % width) {
      numeric_range_error(r, "misaligned typed array offset");
    }
    size_t length = remainder ? 0 : buffer_index(r, args[2]);
    if (storage->detached) {
      property_error(r, "detached typed array buffer");
    }
    if (offset > storage->size ||
        (remainder && !storage->resizable && (storage->size - offset) % width)) {
      numeric_range_error(r, "invalid typed array byte range");
    }
    if (remainder) {
      length = (storage->size - offset) / width;
    }
    ZxValue result = new_view(r, kind, source, offset, length);
    as_view(result)->tracking = remainder && storage->resizable;
    return result;
  }
  size_t length = sequence_length(source);
  ZxValue result = allocate_view(r, kind, length);
  set_view(r, as_view(result), 0, source);
  return result;
}
