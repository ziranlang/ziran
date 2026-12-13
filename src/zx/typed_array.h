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
  ZxValue buffer;
  size_t offset, length;
  unsigned char *data;
  int kind;
  unsigned width;
  ZxRuntime *runtime;
  size_t initial_offset, initial_length;
  int tracking;
} NumericView;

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
  if (view->data) {
    return view->data;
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

static ZxValue view_read(NumericView *view, size_t index) {
  if (index >= view->length) {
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

static void view_write(NumericView *view, size_t index, ZxValue value) {
  value = view_value(view, value);
  /* Coercion may resize or detach the backing store. DataView uses a
   * single stack element here and validates its own buffer afterwards. */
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

static ZxValue buffer_method(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static ZxValue view_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  if (count != 2 && count != 3) {
    zx_error("invalid buffer access");
  }
  ZxValue key = args[1];
  NumericBuffer *buffer = as_buffer(args[0]);
  if (buffer) {
    ZxValue fields = property_storage(r, args[0], count == 3);
    if (count == 3) {
      if (named(key, "byteLength") || named(key, "maxByteLength") ||
          named(key, buffer->shareable ? "growable" : "resizable") ||
          (!buffer->shareable && named(key, "detached")) ||
          !record_write(r, fields, property_key(r, key), args[2], args[0])) {
        property_error(r, "cannot set ArrayBuffer property");
      }
      return zx_void();
    }
    if (own_field(r, fields, key)) {
      return read_record_as(r, fields, key, args[0]);
    }
  }
  if (count == 2 && named(key, "constructor")) {
    return zx_get(r, object_prototype(r, args[0]), key);
  }
  if (buffer && count == 2) {
    /* Buffer accessors belong to the intrinsic prototype. A custom newTarget
     * can allocate real storage without inheriting those accessors. */
    ZxValue proto = args[0].heap->items[1];
    if (proto.type != ZX_VOID) {
      ZxValue expected =
          known_prototype(r, buffer->shareable ? "SharedArrayBuffer" : "ArrayBuffer");
      while (proxy_object(proto) && !equal(proto, expected)) {
        proto = object_prototype(r, proto);
      }
      if (!equal(proto, expected)) {
        return zx_void();
      }
    }
    if (named(key, "byteLength")) {
      return zx_number(buffer->size);
    }
    if (named(key, "maxByteLength")) {
      return zx_number(buffer->detached    ? 0
                       : buffer->resizable ? buffer->maximum
                                           : buffer->size);
    }
    if (named(key, buffer->shareable ? "growable" : "resizable")) {
      return zx_boolean(buffer->resizable);
    }
    if (!buffer->shareable && named(key, "detached")) {
      return zx_boolean(buffer->detached);
    }
    if (named(key, "slice") || named(key, buffer->shareable ? "grow" : "resize") ||
        (!buffer->shareable &&
         (named(key, "transfer") || named(key, "transferToFixedLength")))) {
      return zx_native_closure(r, buffer_method, args, 2);
    }
    return zx_void();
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
    zx_error("typed array metadata is read only");
  }
  if (named(key, "length")) {
    return zx_number((double)view->length);
  }
  if (named(key, "byteLength")) {
    return zx_number((double)(view->length * view->width));
  }
  if (named(key, "byteOffset")) {
    return zx_number((double)view->offset);
  }
  if (named(key, "BYTES_PER_ELEMENT")) {
    return zx_number(view->width);
  }
  if (named(key, "buffer")) {
    return view->buffer;
  }
  if (view->kind != ZX_TA_DATA_VIEW && zx_is_symbol(key) &&
      equal(key, well_known_key(r, "iterator"))) {
    key = zx_utf8(r, "values");
  }
  if (view->kind != ZX_TA_DATA_VIEW &&
      (named(key, "keys") || named(key, "values") || named(key, "entries"))) {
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
  zx_error("unsupported typed array member");
}

static ZxValue buffer_object(ZxRuntime *r, NumericBuffer *data) {
  ZxValue fields = zx_void();
  return zx_userdata(r, data->shareable ? &shared_buffer_class : &buffer_class, data,
                     zx_native_closure(r, view_access, &fields, 1));
}

static ZxValue allocate_buffer(ZxRuntime *r, size_t size, size_t maximum, int resizable,
                               int shareable) {
  /* Keep addresses stable for waiters and overlapping views. calloc reserves
   * zero-filled storage. Truncated bytes are erased before reuse. */
  if (size > maximum || maximum > UINT32_MAX ||
      maximum > SIZE_MAX - sizeof(NumericBuffer)) {
    ZxValue msg = zx_utf8(r, "invalid buffer capacity");
    zx_throw(r, error_new(r, ZX_BUILTIN_RANGE_ERROR, &msg, 1));
  }
  NumericBuffer *data = allocate(sizeof *data + maximum);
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
  if (!storage || storage->detached || !width || offset % width ||
      offset > storage->size || length > (storage->size - offset) / width) {
    zx_error("invalid or misaligned typed array view");
  }
  NumericView *view = malloc(sizeof *view);
  if (!view) {
    zx_error("out of memory");
  }
  *view = (NumericView){
      buffer, offset, length, storage->shared ? NULL : storage->bytes + offset,
      kind,   width,  r,      offset,
      length, 0};
  return zx_userdata(r, &view_class, view, zx_native_closure(r, view_access, NULL, 0));
}

static ZxValue allocate_view(ZxRuntime *r, int kind, size_t length) {
  unsigned width = zx_typed_bytes(kind);
  if (!width || length > UINT32_MAX / width) {
    zx_error("invalid typed array length");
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
  size_t count = sequence_length(source);
  if (offset > dest->length || count > dest->length - offset) {
    zx_error("source does not fit in typed array");
  }
  NumericView *other = as_view(source);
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

static size_t buffer_index(ZxRuntime *r, ZxValue value) {
  double index = trunc(property_number(r, value));
  if (index < 0 || index > UINT32_MAX) {
    numeric_range_error(r, "invalid buffer index");
  }
  return isnan(index) ? 0 : (size_t)index;
}

static ZxValue array_callback(ZxRuntime *, ZxValue, ZxValue *, size_t);

#include "typed_encoding.h"
#include "data_view.h"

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
    zx_error("expected a numeric view");
  }
  if (!refresh_view(view)) {
    property_error(r, "out-of-bounds DataView");
  }
  ZxValue args[] = {buffer, zx_number(view->offset), zx_number(view->length)};
  return new_data_view(r, args, view->tracking ? 2 : 3);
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
  if (zx_buffer_kind(kind)) {
    if (kind == ZX_TA_BUFFER && op == ZX_TA_IS_VIEW) {
      return zx_boolean(
          count && (as_view(args[0]) || zx_userdata_data(args[0], &data_view_class)));
    }
    if (op != ZX_TA_NEW) {
      zx_error("invalid buffer constructor");
    }
    size_t size = count ? buffer_index(r, args[0]) : 0;
    ZxValue maximum = count >= 2 && proxy_object(args[1])
                          ? zx_get(r, args[1], zx_utf8(r, "maxByteLength"))
                          : zx_void();
    int variable = maximum.type != ZX_VOID;
    return allocate_buffer(r, size, variable ? buffer_index(r, maximum) : size,
                           variable, kind == ZX_TA_SHARED_BUFFER);
  }
  if (kind == ZX_TA_DATA_VIEW) {
    if (op != ZX_TA_NEW) {
      zx_error("invalid DataView operation");
    }
    return new_data_view(r, args, count);
  }
  if (op == ZX_TA_FROM_BASE64 || op == ZX_TA_FROM_HEX) {
    if (kind != ZX_TA_U8) {
      zx_error("byte codecs require Uint8Array");
    }
    return decode_view(r, NULL, op == ZX_TA_FROM_HEX, args, count);
  }
  if (op == ZX_TA_OF) {
    ZxValue result = allocate_view(r, kind, count);
    for (size_t i = 0; i < count; i++) {
      view_write(as_view(result), i, args[i]);
    }
    return result;
  }
  if ((op == ZX_TA_FROM && (count < 1 || count > 2)) || op == ZX_TA_IS_VIEW ||
      count > 3) {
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
    if (offset > storage->size ||
        (remainder && !storage->resizable && (storage->size - offset) % width)) {
      zx_error("invalid typed array byte range");
    }
    size_t length =
        remainder ? (storage->size - offset) / width : buffer_index(r, args[2]);
    ZxValue result = new_view(r, kind, source, offset, length);
    as_view(result)->tracking = remainder && storage->resizable;
    return result;
  }
  size_t length = sequence_length(source);
  ZxValue result = allocate_view(r, kind, length);
  if (op == ZX_TA_FROM && count == 2) {
    if (args[1].type != ZX_FUNCTION) {
      zx_error("typed array mapper must be a function");
    }
    ZxValue live[] = {result, source.type == ZX_ARRAY
                                  ? zx_array(r, source.heap->items, length)
                                  : view_snapshot(r, as_view(source))};
    ZxRoots roots = {r->roots, live, 2};
    r->roots = &roots;
    for (size_t i = 0; i < length; i++) {
      ZxValue call[] = {live[1].heap->items[i], zx_number((double)i)};
      view_write(as_view(result), i, array_callback(r, args[1], call, 2));
    }
    r->roots = roots.parent;
  } else {
    set_view(r, as_view(result), 0, source);
  }
  return result;
}
