/* DataView offsets are relative to the view, can be unaligned, and default to
 * big-endian. Reuse the numeric view conversions on a single local element. */
static const ZxClass data_view_class = {"DataView", free, trace_view};

static ZxValue data_view_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  NumericView *view = zx_userdata_data(fn.heap->items[0], &data_view_class);
  int kind = (int)fn.heap->items[1].number;
  int writing = zx_truth(fn.heap->items[2]);
  size_t required = writing ? 2 : 1;
  unsigned width = zx_typed_bytes(kind);
  if (!view) {
    property_error(r, "invalid DataView receiver");
  }
  size_t offset = count ? buffer_index(r, args[0]) : 0;
  int little = count > required && zx_truth(args[required]);
  const uint16_t one = 1;
  int reverse = little != *(const unsigned char *)&one;
  unsigned char bytes[8];
  NumericView element = {
      .length = 1, .data = bytes, .kind = kind, .width = width, .runtime = r};
  if (writing) {
    view_write(&element, 0, count > 1 ? args[1] : zx_void());
  }
  if (!refresh_view(view)) {
    property_error(r, "out-of-bounds DataView");
  }
  if (offset > view->length || width > view->length - offset) {
    numeric_range_error(r, "DataView offset is out of bounds");
  }
  for (unsigned i = 0; i < width; i++) {
    size_t at = offset + (reverse ? width - 1 - i : i);
    if (writing) {
      view_bytes(view)[at] = bytes[i];
    } else {
      bytes[i] = view_bytes(view)[at];
    }
  }
  return writing ? zx_void() : view_read(&element, 0);
}

static ZxValue data_view_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  if (count != 2) {
    zx_error("DataView metadata is read only");
  }
  NumericView *view = zx_userdata_data(args[0], &data_view_class);
  ZxValue key = args[1];
  if (named(key, "constructor")) {
    return zx_get(r, object_prototype(r, args[0]), key);
  }
  if (named(key, "buffer")) {
    return view->buffer;
  }
  if ((named(key, "byteLength") || named(key, "byteOffset")) && !refresh_view(view)) {
    property_error(r, "out-of-bounds DataView");
  }
  if (named(key, "byteLength")) {
    return zx_number((double)view->length);
  }
  if (named(key, "byteOffset")) {
    return zx_number((double)view->offset);
  }

  static const struct {
    const char *read, *write;
    int kind;
  } methods[] = {{"getInt8", "setInt8", ZX_TA_I8},
                 {"getUint8", "setUint8", ZX_TA_U8},
                 {"getInt16", "setInt16", ZX_TA_I16},
                 {"getUint16", "setUint16", ZX_TA_U16},
                 {"getInt32", "setInt32", ZX_TA_I32},
                 {"getUint32", "setUint32", ZX_TA_U32},
                 {"getFloat16", "setFloat16", ZX_TA_F16},
                 {"getFloat32", "setFloat32", ZX_TA_F32},
                 {"getFloat64", "setFloat64", ZX_TA_F64},
                 {"getBigInt64", "setBigInt64", ZX_TA_BIG_I64},
                 {"getBigUint64", "setBigUint64", ZX_TA_BIG_U64}};

  for (size_t i = 0; i < sizeof methods / sizeof *methods; i++) {
    int write = named(key, methods[i].write);
    if (write || named(key, methods[i].read)) {
      ZxValue captures[] = {args[0], zx_number(methods[i].kind), zx_boolean(write)};
      return zx_native_closure(r, data_view_method, captures, 3);
    }
  }
  zx_error("unsupported DataView member");
}

static ZxValue new_data_view(ZxRuntime *r, const ZxValue *args, size_t count) {
  NumericBuffer *buffer = count ? as_buffer(args[0]) : NULL;
  if (!buffer) {
    property_error(r, "DataView requires a buffer");
  }
  size_t offset = count > 1 ? buffer_index(r, args[1]) : 0;
  if (buffer->detached) {
    property_error(r, "detached DataView buffer");
  }
  if (offset > buffer->size) {
    numeric_range_error(r, "invalid DataView offset");
  }
  size_t length = count > 2 && args[2].type != ZX_VOID ? buffer_index(r, args[2])
                                                       : buffer->size - offset;
  if (buffer->detached) {
    property_error(r, "detached DataView buffer");
  }
  if (offset > buffer->size || length > buffer->size - offset) {
    numeric_range_error(r, "invalid DataView length");
  }
  NumericView *view = allocate(sizeof *view);
  *view = (NumericView){args[0],
                        offset,
                        length,
                        buffer->shared ? NULL : buffer->bytes + offset,
                        ZX_TA_DATA_VIEW,
                        1,
                        r,
                        offset,
                        length,
                        buffer->resizable && (count < 3 || args[2].type == ZX_VOID)};
  return zx_userdata(r, &data_view_class, view,
                     zx_native_closure(r, data_view_access, NULL, 0));
}
