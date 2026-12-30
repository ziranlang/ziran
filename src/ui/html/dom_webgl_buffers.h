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

static const void *webgl_sequence(ZxRuntime *r, ZxValue value, int kind,
                                  size_t *length) {
  if (value.type == ZX_ARRAY) {
    ZxValue init[] = {zx_number(kind), zx_number(ZX_TA_NEW), value};
    value = zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMERIC_ARRAY), init, 3);
  }
  int actual = 0;
  const void *data = zx_numeric_elements(value, &actual, length);
  if (actual != kind || !zx_buffer_fixed_private(zx_view_storage(value)) ||
      !zx_buffer_attached(zx_view_storage(value))) {
    dom_exception(r, "TypeError", "Expected a compatible WebGL numeric sequence");
  }
  return data;
}

static const struct {
  const char *name;
  GLenum internal, format, type;
  int channels;
} webgl_norm16[] = {
    {"R16_EXT", GL_R16_EXT, GL_RED, GL_UNSIGNED_SHORT, 1},
    {"R16_SNORM_EXT", GL_R16_SNORM_EXT, GL_RED, GL_SHORT, 1},
    {"RG16_EXT", GL_RG16_EXT, GL_RG, GL_UNSIGNED_SHORT, 2},
    {"RG16_SNORM_EXT", GL_RG16_SNORM_EXT, GL_RG, GL_SHORT, 2},
    {"RGB16_EXT", GL_RGB16_EXT, GL_RGB, GL_UNSIGNED_SHORT, 3},
    {"RGB16_SNORM_EXT", GL_RGB16_SNORM_EXT, GL_RGB, GL_SHORT, 3},
    {"RGBA16_EXT", GL_RGBA16_EXT, GL_RGBA, GL_UNSIGNED_SHORT, 4},
    {"RGBA16_SNORM_EXT", GL_RGBA16_SNORM_EXT, GL_RGBA, GL_SHORT, 4},
};

static int webgl_norm16_format(GLenum internal) {
  for (size_t i = 0; i < sizeof webgl_norm16 / sizeof *webgl_norm16; i++) {
    if (webgl_norm16[i].internal == internal) {
      return 1;
    }
  }
  return 0;
}

/* WebGL texture uploads take element offsets, while GLES consumes an aligned
 * byte span. No unpack row skips or PBOs are allowed for client pointers. */
static void webgl_upload_pixels(WebGLDevice *d, const GLint *a, int volume, int sub,
                                const unsigned char *data, size_t bytes, int empty) {
  int start = sub ? 4 + volume : 3;
  GLint w = a[start], h = a[start + 1], depth = volume ? a[start + 2] : 1;
  GLenum format = a[6 + volume + sub * volume], type = a[7 + volume + sub * volume];
  if (w < 0 || h < 0 || depth < 0 || (!sub && a[5 + volume])) {
    webgl_error(d, GL_INVALID_VALUE);
    return;
  }
  int pixel = format == GL_RGBA && type == GL_UNSIGNED_BYTE ? 4 : 0;
  if (d->norm16 && (type == GL_SHORT || type == GL_UNSIGNED_SHORT)) {
    for (size_t i = 0; i < sizeof webgl_norm16 / sizeof *webgl_norm16; i++) {
      if (format == webgl_norm16[i].format && type == webgl_norm16[i].type) {
        if (!sub && (GLenum)a[2] != webgl_norm16[i].internal) {
          webgl_error(d, GL_INVALID_OPERATION);
          return;
        }
        pixel = 2 * webgl_norm16[i].channels;
        break;
      }
    }
  }
  if (!pixel || (!sub && !d->norm16 && webgl_norm16_format(a[2]))) {
    webgl_error(d, GL_INVALID_ENUM);
    return;
  }
  GLint buffer = 0, align = 4;
  if (d->second) {
    dom_gl.GetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &buffer);
  }
  if (buffer || (empty && sub)) {
    webgl_error(d, GL_INVALID_OPERATION);
    return;
  }
  dom_gl.GetIntegerv(GL_UNPACK_ALIGNMENT, &align);
  if (w > INT_MAX / pixel || (depth && h > INT_MAX / depth)) {
    webgl_error(d, GL_INVALID_VALUE);
    return;
  }
  size_t row = (size_t)w * pixel, stride = (row + align - 1) & ~(size_t)(align - 1),
         rows = (size_t)h * depth;
  if (rows && stride > INT_MAX / rows) {
    webgl_error(d, GL_INVALID_VALUE);
    return;
  }
  size_t size = rows ? (rows - 1) * stride + row : 0;
  if (!empty && size > bytes) {
    webgl_error(d, GL_INVALID_OPERATION);
    return;
  }
  unsigned char *zeros = NULL;
  if (empty && size) {
    zeros = calloc(size, 1);
    if (!zeros) {
      webgl_error(d, GL_OUT_OF_MEMORY);
      return;
    }
    data = zeros;
  }
  if (volume) {
    if (sub) {
      dom_gl.TexSubImage3D(a[0], a[1], a[2], a[3], a[4], w, h, depth, format, type,
                           data);
    } else {
      dom_gl.TexImage3D(a[0], a[1], a[2], w, h, depth, 0, format, type, data);
    }
  } else if (sub) {
    dom_gl.TexSubImage2D(a[0], a[1], a[2], a[3], w, h, format, type, data);
  } else {
    dom_gl.TexImage2D(a[0], a[1], a[2], w, h, 0, format, type, data);
  }
  free(zeros);
}

static ZxValue webgl_texture_parameter(WebGLDevice *d, GLuint id, GLenum key,
                                       int sampler) {
  GLfloat v[4] = {0};
  switch (key) {
  case GL_TEXTURE_MIN_FILTER:
  case GL_TEXTURE_MAG_FILTER:
  case GL_TEXTURE_WRAP_S:
  case GL_TEXTURE_WRAP_T:
    break;
  case GL_TEXTURE_IMMUTABLE_FORMAT:
  case GL_TEXTURE_IMMUTABLE_LEVELS:
  case GL_TEXTURE_BASE_LEVEL:
  case GL_TEXTURE_MAX_LEVEL:
    if (sampler) {
      webgl_error(d, GL_INVALID_ENUM);
      return zx_null();
    }
  /* fall through */
  case GL_TEXTURE_MIN_LOD:
  case GL_TEXTURE_MAX_LOD:
  case GL_TEXTURE_WRAP_R:
  case GL_TEXTURE_COMPARE_FUNC:
  case GL_TEXTURE_COMPARE_MODE:
    if (d->second) {
      break;
    }
  /* fall through */
  default:
    webgl_error(d, GL_INVALID_ENUM);
    return zx_null();
  }
  if (sampler) {
    dom_gl.GetSamplerParameterfv(id, key, v);
  } else {
    dom_gl.GetTexParameterfv(id, key, v);
  }
  return key == GL_TEXTURE_IMMUTABLE_FORMAT ? zx_boolean(v[0] != 0) : zx_number(v[0]);
}

static ZxValue webgl_attachment(ZxValue state, const GLint *a) {
  GLint v = 0, type = 0;
  if (a[2] == GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME) {
    dom_gl.GetFramebufferAttachmentParameteriv(
        a[0], a[1], GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &type);
    if (type != GL_TEXTURE && type != GL_RENDERBUFFER) {
      return zx_null();
    }
  }
  dom_gl.GetFramebufferAttachmentParameteriv(a[0], a[1], a[2], &v);
  return type
             ? webgl_lookup(state, type == GL_TEXTURE ? WG_TEXTURE : WG_RENDERBUFFER, v)
             : zx_number(v);
}

enum {
  WI_STORE,
  WI_STATUS,
  WI_TEXTURE,
  WI_RENDERBUFFER,
  WI_ATTACHMENT,
  WI_RENDER_INFO,
  WI_RENDER,
  WI_COPY,
  WI_COPY_SUB,
  WI_MIPMAP,
  WI_TEX_INFO,
  WI_TEX_I,
  WI_TEX_F,
  WI_IMAGE,
  WI_SUB,
  WI_COMPRESSED,
  WI_COMPRESSED_SUB,
  WI_SAMPLER_F,
  WI_SAMPLER_I,
  WI_SAMPLER_INFO,
  WI_CLEAR_F,
  WI_CLEAR_I,
  WI_CLEAR_U,
  WI_CLEAR_FI,
  WI_READ,
  WI_DRAW,
  WI_MULTI,
  WI_FORMAT,
  WI_INVALIDATE,
  WI_INVALIDATE_SUB,
  WI_BLIT,
  WI_STORAGE,
  WI_LAYER,
  WI_STORAGE3,
  WI_IMAGE3,
  WI_SUB3,
  WI_COPY_SUB3,
  WI_COMPRESSED3,
  WI_COMPRESSED_SUB3
};

/* Object parameters carry their required WebGL namespace. */
static const struct {
  const char *name, *sig;
} webgl_images[] = {[WI_STORE] = {"pixelStorei", "ii"},
                    [WI_STATUS] = {"checkFramebufferStatus", "i"},
                    [WI_TEXTURE] = {"framebufferTexture2D", "iiiti"},
                    [WI_RENDERBUFFER] = {"framebufferRenderbuffer", "iiir"},
                    [WI_ATTACHMENT] = {"getFramebufferAttachmentParameter", "iii"},
                    [WI_RENDER_INFO] = {"getRenderbufferParameter", "ii"},
                    [WI_RENDER] = {"renderbufferStorage", "iiii"},
                    [WI_COPY] = {"copyTexImage2D", "iiiiiiii"},
                    [WI_COPY_SUB] = {"copyTexSubImage2D", "iiiiiiii"},
                    [WI_MIPMAP] = {"generateMipmap", "i"},
                    [WI_TEX_INFO] = {"getTexParameter", "ii"},
                    [WI_TEX_I] = {"texParameteri", "iii"},
                    [WI_TEX_F] = {"texParameterf", "iif"},
                    [WI_IMAGE] = {"texImage2D", "iiiiiiiiv"},
                    [WI_SUB] = {"texSubImage2D", "iiiiiiiiv"},
                    [WI_COMPRESSED] = {"compressedTexImage2D", "iiiiiiv"},
                    [WI_COMPRESSED_SUB] = {"compressedTexSubImage2D", "iiiiiiiv"},
                    [WI_SAMPLER_F] = {"samplerParameterf", "sif"},
                    [WI_SAMPLER_I] = {"samplerParameteri", "sii"},
                    [WI_SAMPLER_INFO] = {"getSamplerParameter", "si"},
                    [WI_CLEAR_F] = {"clearBufferfv", "iiv"},
                    [WI_CLEAR_I] = {"clearBufferiv", "iiv"},
                    [WI_CLEAR_U] = {"clearBufferuiv", "iiv"},
                    [WI_CLEAR_FI] = {"clearBufferfi", "iifi"},
                    [WI_READ] = {"readBuffer", "i"},
                    [WI_DRAW] = {"drawBuffers", "v"},
                    [WI_MULTI] = {"renderbufferStorageMultisample", "iiiii"},
                    [WI_FORMAT] = {"getInternalformatParameter", "iii"},
                    [WI_INVALIDATE] = {"invalidateFramebuffer", "iv"},
                    [WI_INVALIDATE_SUB] = {"invalidateSubFramebuffer", "iviiii"},
                    [WI_BLIT] = {"blitFramebuffer", "iiiiiiiiii"},
                    [WI_STORAGE] = {"texStorage2D", "iiiii"},
                    [WI_LAYER] = {"framebufferTextureLayer", "iitii"},
                    [WI_STORAGE3] = {"texStorage3D", "iiiiii"},
                    [WI_IMAGE3] = {"texImage3D", "iiiiiiiiiv"},
                    [WI_SUB3] = {"texSubImage3D", "iiiiiiiiiiv"},
                    [WI_COPY_SUB3] = {"copyTexSubImage3D", "iiiiiiiii"},
                    [WI_COMPRESSED3] = {"compressedTexImage3D", "iiiiiiiv"},
                    [WI_COMPRESSED_SUB3] = {"compressedTexSubImage3D", "iiiiiiiiiv"}};

static ZxValue webgl_image_call(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  (void)count;
  int slot = args[0].number, second = slot < 0, op = second ? -1 - slot : slot;
  ZxValue *call = args[1].heap->items;
  ZxValue state = webidl_state(r, call[0], second ? HOST_WEBGL2_KEY : HOST_WEBGL_KEY);
  Canvas *c = zx_userdata_data(state.heap->items[0], &canvas_class);
  WebGLDevice *d = c->gl;
  const char *sig = webgl_images[op].sig;
  size_t n = strlen(sig), argc = args[1].heap->length - 1;
  need_arguments(r, second ? "WebGL2RenderingContext" : "WebGLRenderingContext",
                 webgl_images[op].name, argc, n);
  GLint a[11] = {0};
  GLfloat f = 0;
  for (size_t i = 0; i < n; i++) {
    if (sig[i] == 'i') {
      a[i] = (GLint)webidl_uint32(r, call[i + 1]);
    }
    if (sig[i] == 'f') {
      f = webidl_number(r, call[i + 1]).number;
    }
  }
  for (size_t i = 0; i < n; i++) {
    int kind = sig[i] == 'r'   ? WG_RENDERBUFFER
               : sig[i] == 's' ? WG_SAMPLER
               : sig[i] == 't' ? WG_TEXTURE
                               : -1;
    if (kind < 0 || (kind != WG_SAMPLER && call[i + 1].type == ZX_NULL)) {
      continue;
    }
    WebGLObject *o = webgl_find(state, kind, 0, call[i + 1]);
    if (!o) {
      webgl_error(d, GL_INVALID_OPERATION);
      return zx_null();
    }
    a[i] = o->id;
  }
  const void *data = NULL;
  size_t length = 0;
  int empty = 0;
  if (op == WI_IMAGE || op == WI_SUB || op == WI_IMAGE3 || op == WI_SUB3) {
    size_t offset = second && argc > n ? webidl_uint32(r, call[n + 1]) : 0;
    empty = call[n].type == ZX_NULL;
    if (!empty) {
      int kind = 0;
      data = zx_numeric_elements(call[n], &kind, &length);
      GLenum type = a[n - 2];
      int expected = type == GL_SHORT            ? ZX_TA_I16
                     : type == GL_UNSIGNED_SHORT ? ZX_TA_U16
                                                 : ZX_TA_U8;
      if (kind != expected || !zx_buffer_fixed_private(zx_view_storage(call[n])) ||
          !zx_buffer_attached(zx_view_storage(call[n])) || offset > length) {
        webgl_error(d, GL_INVALID_OPERATION);
        return zx_void();
      }
      if (offset) {
        data = (const unsigned char *)data + offset * zx_typed_bytes(kind);
      }
      length = (length - offset) * zx_typed_bytes(kind);
    }
  } else if (op >= WI_CLEAR_F && op <= WI_CLEAR_U) {
    size_t offset = argc > n ? webidl_uint32(r, call[n + 1]) : 0;
    int kind = op == WI_CLEAR_F ? ZX_TA_F32 : op == WI_CLEAR_I ? ZX_TA_I32 : ZX_TA_U32;
    data = webgl_sequence(r, call[3], kind, &length);
    if (offset > length || length - offset < (a[0] == GL_COLOR ? 4u : 1u)) {
      webgl_error(d, GL_INVALID_VALUE);
      return zx_void();
    }
    data = (const unsigned char *)data + offset * 4;
  } else if (op == WI_DRAW || op == WI_INVALIDATE || op == WI_INVALIDATE_SUB) {
    data = webgl_sequence(r, call[op == WI_DRAW ? 1 : 2], ZX_TA_U32, &length);
    if (length > INT_MAX) {
      webgl_error(d, GL_INVALID_VALUE);
      return zx_void();
    }
  }
  WebGLBinding old;
  if (!webgl_bind(d, &old)) {
    return zx_null();
  }
  ZxValue result = zx_void();
  GLint v = 0, *samples = NULL;
  switch (op) {
  case WI_STORE:
    if (a[0] != GL_UNPACK_ALIGNMENT && a[0] != GL_PACK_ALIGNMENT) {
      webgl_error(d, GL_INVALID_ENUM);
    } else {
      dom_gl.PixelStorei(a[0], a[1]);
    }
    break;
  case WI_STATUS:
    result = zx_number(dom_gl.CheckFramebufferStatus(a[0]));
    break;
  case WI_TEXTURE:
    dom_gl.FramebufferTexture2D(a[0], a[1], a[2], a[3], a[4]);
    break;
  case WI_RENDERBUFFER:
    dom_gl.FramebufferRenderbuffer(a[0], a[1], a[2], a[3]);
    break;
  case WI_ATTACHMENT:
    result = webgl_attachment(state, a);
    break;
  case WI_RENDER_INFO:
    dom_gl.GetRenderbufferParameteriv(a[0], a[1], &v);
    result = zx_number(v);
    break;
  case WI_RENDER:
    dom_gl.RenderbufferStorage(a[0], a[1], a[2], a[3]);
    break;
  case WI_COPY:
    dom_gl.CopyTexImage2D(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
    break;
  case WI_COPY_SUB:
    dom_gl.CopyTexSubImage2D(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
    break;
  case WI_MIPMAP:
    dom_gl.GenerateMipmap(a[0]);
    break;
  case WI_TEX_INFO:
  case WI_SAMPLER_INFO:
    result = webgl_texture_parameter(d, a[0], a[1], op == WI_SAMPLER_INFO);
    break;
  case WI_TEX_I:
    dom_gl.TexParameteri(a[0], a[1], a[2]);
    break;
  case WI_TEX_F:
    dom_gl.TexParameterf(a[0], a[1], f);
    break;
  case WI_IMAGE:
  case WI_SUB:
  case WI_IMAGE3:
  case WI_SUB3:
    webgl_upload_pixels(d, a, op == WI_IMAGE3 || op == WI_SUB3,
                        op == WI_SUB || op == WI_SUB3, data, length, empty);
    break;
  case WI_COMPRESSED:
  case WI_COMPRESSED_SUB:
  case WI_COMPRESSED3:
  case WI_COMPRESSED_SUB3:
    /* Compressed internal formats require an enabled compression extension. */
    webgl_error(d, GL_INVALID_ENUM);
    break;
  case WI_SAMPLER_I:
    dom_gl.SamplerParameteri(a[0], a[1], a[2]);
    break;
  case WI_SAMPLER_F:
    dom_gl.SamplerParameterf(a[0], a[1], f);
    break;
  case WI_CLEAR_F:
    dom_gl.ClearBufferfv(a[0], a[1], data);
    d->dirty = 1;
    break;
  case WI_CLEAR_I:
    dom_gl.ClearBufferiv(a[0], a[1], data);
    d->dirty = 1;
    break;
  case WI_CLEAR_U:
    dom_gl.ClearBufferuiv(a[0], a[1], data);
    d->dirty = 1;
    break;
  case WI_CLEAR_FI:
    dom_gl.ClearBufferfi(a[0], a[1], f, a[3]);
    d->dirty = 1;
    break;
  case WI_READ:
    dom_gl.ReadBuffer(a[0]);
    break;
  case WI_DRAW:
    dom_gl.DrawBuffers(length, data);
    break;
  case WI_MULTI:
    dom_gl.RenderbufferStorageMultisample(a[0], a[1], a[2], a[3], a[4]);
    break;
  case WI_FORMAT:
    if (a[2] != GL_SAMPLES) {
      webgl_error(d, GL_INVALID_ENUM);
      result = zx_null();
      break;
    }
    dom_gl.GetInternalformativ(a[0], a[1], GL_NUM_SAMPLE_COUNTS, 1, &v);
    if (v > 0) {
      samples = calloc(v, sizeof *samples);
      if (samples) {
        dom_gl.GetInternalformativ(a[0], a[1], GL_SAMPLES, v, samples);
      } else {
        webgl_error(d, GL_OUT_OF_MEMORY);
      }
    }
    break;
  case WI_INVALIDATE:
    dom_gl.InvalidateFramebuffer(a[0], length, data);
    break;
  case WI_INVALIDATE_SUB:
    dom_gl.InvalidateSubFramebuffer(a[0], length, data, a[2], a[3], a[4], a[5]);
    break;
  case WI_BLIT:
    dom_gl.BlitFramebuffer(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9]);
    d->dirty = 1;
    break;
  case WI_STORAGE:
  case WI_STORAGE3:
    if (!d->norm16 && webgl_norm16_format(a[2])) {
      webgl_error(d, GL_INVALID_ENUM);
    } else if (op == WI_STORAGE) {
      dom_gl.TexStorage2D(a[0], a[1], a[2], a[3], a[4]);
    } else {
      dom_gl.TexStorage3D(a[0], a[1], a[2], a[3], a[4], a[5]);
    }
    break;
  case WI_LAYER:
    dom_gl.FramebufferTextureLayer(a[0], a[1], a[2], a[3], a[4]);
    break;

  case WI_COPY_SUB3:
    dom_gl.CopyTexSubImage3D(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8]);
    break;
  }
  webgl_unbind(d, old);
  if (op == WI_FORMAT && (samples || v == 0) && a[2] == GL_SAMPLES) {
    result = zx_numeric_array(r, ZX_TA_I32, samples, v);
  }
  free(samples);
  return result;
}

static void webgl_image_methods(ZxRuntime *r, ZxValue proto, int second) {
  for (size_t i = 0; i < sizeof webgl_images / sizeof *webgl_images; i++) {
    if (!second && i >= WI_SAMPLER_F) {
      break;
    }
    int slot = second ? -1 - (int)i : (int)i;
    const char *name = webgl_images[i].name;
    put(r, proto, name,
        receiver_function(r, webgl_image_call, zx_number(slot), name,
                          strlen(webgl_images[i].sig)));
  }
}
