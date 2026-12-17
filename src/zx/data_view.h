/* DataView offsets are relative to the view, can be unaligned, and default to
 * big-endian. Reuse the numeric view conversions on a single local element. */
static const ZxClass data_view_class = {"DataView", free, trace_view};

static ZxValue data_view_method(ZxRuntime *r, NumericView *view, int kind, int writing,
                                const ZxValue *args, size_t count) {
  size_t required = writing ? 2 : 1;
  unsigned width = zx_typed_bytes(kind);
  size_t offset = count ? buffer_index(r, args[0]) : 0;
  int little = count > required && zx_truth(args[required]);
  const uint16_t one = 1;
  int reverse = width > 1 && little != *(const unsigned char *)&one;
  unsigned char bytes[8];
  NumericView element = {
      .length = 1, .span.data = bytes, .kind = kind, .width = width, .runtime = r};
  ZxValue value =
      writing ? view_value(&element, count > 1 ? args[1] : zx_void()) : zx_void();
  if (!refresh_view(view)) {
    property_error(r, "out-of-bounds DataView");
  }
  if (offset > view->length || width > view->length - offset) {
    numeric_range_error(r, "DataView offset is out of bounds");
  }
  /* Resolve the address only after both conversions and range checks.
   * Scalar access uses memcpy, so even an unaligned element can alias the
   * backing store directly when the requested byte order is native. */
  unsigned char *at = view_bytes(view) + offset;
  if (!reverse) {
    element.span.data = at;
  }
  if (writing) {
    view_write_converted(&element, 0, value);
    if (reverse) {
      for (unsigned i = 0; i < width; i++) {
        at[width - 1 - i] = bytes[i];
      }
    }
    return zx_void();
  }
  if (reverse) {
    for (unsigned i = 0; i < width; i++) {
      bytes[i] = at[width - 1 - i];
    }
  }
  return view_read(&element, 0);
}

static void initialize_data_view(ZxRuntime *r, ZxValue proto) {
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
    define_numeric_member(r, proto, ZX_TA_DATA_VIEW, methods[i].read, 1,
                          methods[i].kind);
    define_numeric_member(r, proto, ZX_TA_DATA_VIEW, methods[i].write, 2,
                          methods[i].kind);
  }
}

static ZxValue new_data_view(ZxRuntime *r, const ZxValue *args, size_t count,
                             ZxValue new_target) {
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
  /* ToIndex(byteLength) may resize the buffer. The first bounds check
   * uses the snapshot taken before conversion, the second uses live bounds
   * after GetPrototypeFromConstructor has also had a chance to run. */
  size_t available = buffer->size - offset;
  int omitted = count < 3 || args[2].type == ZX_VOID;
  int tracking = omitted && buffer->resizable;
  size_t length = omitted ? available : buffer_index(r, args[2]);
  if (length > available) {
    numeric_range_error(r, "invalid DataView length");
  }
  ZxValue proto = numeric_prototype(r, new_target, ZX_TA_DATA_VIEW);
  /* Resolve the default prototype once in the creating realm. Store the
   * object, not its methods, so later property and prototype edits stay live. */
  if (proto.type == ZX_VOID) {
    proto = intrinsic_prototype(r, zx_utf8(r, zx_view_names[ZX_TA_DATA_VIEW]));
  }
  if (buffer->detached) {
    property_error(r, "detached DataView buffer");
  }
  if (offset > buffer->size || (!tracking && length > buffer->size - offset)) {
    numeric_range_error(r, "invalid DataView length");
  }
  NumericView *view = allocate(sizeof *view);
  *view = (NumericView){
      .span = {buffer->shared ? NULL : buffer->bytes + offset, &buffer->detached},
      .buffer = args[0],
      .offset = offset,
      .length = length,
      .kind = ZX_TA_DATA_VIEW,
      .width = 1,
      .runtime = r,
      .initial_offset = offset,
      .initial_length = length,
      .tracking = tracking};
  ZxValue result = zx_userdata(r, &data_view_class, view, zx_void());
  result.heap->items[1] = proto;
  return result;
}
