/* WebGL offsets into a view count elements. GPU offsets and sizes count bytes.
 * Complete conversions before borrowing storage or entering the GLES context. */
static int webgl_span(ZxRuntime *r, WebGLDevice *d, ZxValue value, size_t offset,
                      size_t count, int read, unsigned char **bytes, size_t *length) {
  if (!read && zx_buffer_fixed_private(value)) {
    ZxValue init[] = {zx_number(ZX_TA_U8), zx_number(ZX_TA_NEW), value};
    value = zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMERIC_ARRAY), init, 3);
  }
  ZxValue buffer = zx_view_storage(value);
  if (!zx_buffer_fixed_private(buffer) || !zx_buffer_attached(buffer)) {
    dom_exception(r, "TypeError", "Expected fixed, attached WebGL buffer storage");
  }
  int kind = 0;
  size_t total = 0;
  unsigned char *data = (unsigned char *)zx_numeric_elements(value, &kind, &total);
  size_t width = zx_typed_bytes(kind);
  if (!width || (!data && total)) {
    dom_exception(r, "TypeError", "Expected a typed array");
  }
  if (offset > total || count > total - offset) {
    webgl_error(d, GL_INVALID_VALUE);
    return 0;
  }
  *length = (count ? count : total - offset) * width;
  *bytes = offset ? data + offset * width : data;
  return 1;
}

static int webgl_usage(GLenum usage, int second) {
  switch (usage) {
  case GL_STATIC_DRAW:
  case GL_DYNAMIC_DRAW:
  case GL_STREAM_DRAW:
    return 1;
  case GL_STATIC_READ:
  case GL_DYNAMIC_READ:
  case GL_STREAM_READ:
  case GL_STATIC_COPY:
  case GL_DYNAMIC_COPY:
  case GL_STREAM_COPY:
    return second;
  default:
    return 0;
  }
}

static ZxValue webgl_buffer_call(ZxRuntime *r, WebGLDevice *d, int op, const int64_t *a,
                                 const ZxValue *args, size_t n) {
  GLenum target = a[0], binding = webgl_buffer_binding(target, d->second);
  unsigned char *bytes = NULL;
  size_t size = 0;
  int allocate = op == WG_DATA && args[1].type == ZX_NUMBER;
  ZxValue result = op == WG_BUFFER_INFO ? zx_null() : zx_void();
  if (!binding || (op == WG_COPY && !webgl_buffer_binding(a[1], 1)) ||
      (op == WG_DATA && !webgl_usage(a[2], d->second)) ||
      (op == WG_BUFFER_INFO && a[1] != GL_BUFFER_SIZE && a[1] != GL_BUFFER_USAGE)) {
    webgl_error(d, GL_INVALID_ENUM);
    return result;
  }
  if (allocate) {
    double requested = trunc(args[1].number);
    if (!isfinite(requested) || requested < 0 || requested > INT_MAX) {
      webgl_error(d, GL_INVALID_VALUE);
      return result;
    }
    size = (size_t)requested;
  } else if (op == WG_DATA || op == WG_SUB_DATA || op == WG_READ) {
    size_t offset = d->second && n > 3 ? webidl_uint32(r, args[3]) : 0;
    size_t count = d->second && n > 4 ? webidl_uint32(r, args[4]) : 0;
    ZxValue view = args[op == WG_DATA ? 1 : 2];
    if (view.type == ZX_NULL) {
      webgl_error(d, GL_INVALID_VALUE);
      return result;
    }
    if (!webgl_span(r, d, view, offset, count, op == WG_READ, &bytes, &size)) {
      return result;
    }
  }
  WebGLBinding old;
  if (!webgl_bind(d, &old)) {
    return result;
  }
  GLint id = 0, available = 0;
  dom_gl.GetIntegerv(binding, &id);
  if (!id) {
    webgl_error(d, GL_INVALID_OPERATION);
  } else if (op == WG_BUFFER_INFO) {
    GLint value = 0;
    dom_gl.GetBufferParameteriv(target, a[1], &value);
    result = zx_number(value);
  } else if (op == WG_DATA) {
    /* Unlike GLES, WebGL size-only allocations must read back as zeros. */
    if (allocate && size) {
      bytes = calloc(1, size);
    }
    if (size && !bytes) {
      webgl_error(d, GL_OUT_OF_MEMORY);
    } else {
      dom_gl.BufferData(target, size, bytes, a[2]);
    }
    if (allocate) {
      free(bytes);
    }
  } else if (op == WG_COPY) {
    dom_gl.CopyBufferSubData(target, a[1], a[2], a[3], a[4]);
  } else {
    dom_gl.GetBufferParameteriv(target, GL_BUFFER_SIZE, &available);
    if (a[1] < 0 || a[1] > available || size > (size_t)(available - a[1])) {
      webgl_error(d, GL_INVALID_VALUE);
    } else if (op == WG_SUB_DATA) {
      dom_gl.BufferSubData(target, a[1], size, bytes);
    } else if (size) {
      const void *mapped = dom_gl.MapBufferRange(target, a[1], size, GL_MAP_READ_BIT);
      if (mapped) {
        memcpy(bytes, mapped, size);
        if (!dom_gl.UnmapBuffer(target)) {
          webgl_error(d, GL_INVALID_OPERATION);
        }
      }
    }
  }
  webgl_unbind(d, old);
  return result;
}
