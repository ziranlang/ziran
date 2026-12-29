/* GLES owns compilation, linking and reflection. Copy results while the
 * context is current, then create the corresponding Web IDL values. */
enum {
  WP_SOURCE,
  WP_COMPILE,
  WP_SHADER_SOURCE,
  WP_SHADER_LOG,
  WP_SHADER_PARAMETER,
  WP_ATTACH,
  WP_DETACH,
  WP_ATTACHED,
  WP_BIND_ATTRIBUTE,
  WP_LINK,
  WP_VALIDATE,
  WP_USE,
  WP_PROGRAM_LOG,
  WP_PROGRAM_PARAMETER,
  WP_ATTRIBUTE,
  WP_UNIFORM,
  WP_ATTRIBUTE_LOCATION,
  WP_UNIFORM_LOCATION,
  WP_FRAG_LOCATION,
  WP_BLOCK_INDEX,
  WP_BLOCK_NAME,
  WP_BLOCK_PARAMETER,
  WP_BLOCK_BINDING,
  WP_VARYING,
  WP_VARYINGS,
  WP_UNIFORM_INDICES,
  WP_UNIFORM_INFO,
  WP_BEGIN,
  WP_END,
  WP_PAUSE,
  WP_RESUME
};

static const struct {
  const char *name;
  int op;
  const char *sig;
} webgl_program_ops[] = {{"shaderSource", WP_SOURCE, "st"},
                         {"compileShader", WP_COMPILE, "s"},
                         {"getShaderSource", WP_SHADER_SOURCE, "s"},
                         {"getShaderInfoLog", WP_SHADER_LOG, "s"},
                         {"getShaderParameter", WP_SHADER_PARAMETER, "si"},
                         {"attachShader", WP_ATTACH, "ps"},
                         {"detachShader", WP_DETACH, "ps"},
                         {"getAttachedShaders", WP_ATTACHED, "p"},
                         {"bindAttribLocation", WP_BIND_ATTRIBUTE, "pit"},
                         {"linkProgram", WP_LINK, "p"},
                         {"validateProgram", WP_VALIDATE, "p"},
                         {"useProgram", WP_USE, "p"},
                         {"getProgramInfoLog", WP_PROGRAM_LOG, "p"},
                         {"getProgramParameter", WP_PROGRAM_PARAMETER, "pi"},
                         {"getActiveAttrib", WP_ATTRIBUTE, "pi"},
                         {"getActiveUniform", WP_UNIFORM, "pi"},
                         {"getAttribLocation", WP_ATTRIBUTE_LOCATION, "pt"},
                         {"getUniformLocation", WP_UNIFORM_LOCATION, "pt"},
                         {"getFragDataLocation", WP_FRAG_LOCATION, "pt"},
                         {"getUniformBlockIndex", WP_BLOCK_INDEX, "pt"},
                         {"getActiveUniformBlockName", WP_BLOCK_NAME, "pi"},
                         {"getActiveUniformBlockParameter", WP_BLOCK_PARAMETER, "pii"},
                         {"uniformBlockBinding", WP_BLOCK_BINDING, "pii"},
                         {"getTransformFeedbackVarying", WP_VARYING, "pi"},
                         {"transformFeedbackVaryings", WP_VARYINGS, "pai"},
                         {"getUniformIndices", WP_UNIFORM_INDICES, "pa"},
                         {"getActiveUniforms", WP_UNIFORM_INFO, "pai"},
                         {"beginTransformFeedback", WP_BEGIN, "i"},
                         {"endTransformFeedback", WP_END, ""},
                         {"pauseTransformFeedback", WP_PAUSE, ""},
                         {"resumeTransformFeedback", WP_RESUME, ""}};

static ZxValue webgl_active_info(ZxRuntime *r, ZxValue state, const char *name,
                                 GLint size, GLenum type) {
  ZxValue ctor = webgl_object_type(r, state.heap->items[1], WG_ACTIVE_INFO);
  ZxValue info = zx_object(r, NULL, NULL, 0);
  ZxRoots roots = {r->roots, &info, 1};
  r->roots = &roots;
  link_parent(r, info, field(r, ctor, "prototype"));
  define_hidden(r, info, "name", zx_utf8(r, name), 0);
  define_hidden(r, info, "type", zx_number(type), 0);
  define_hidden(r, info, "size", zx_number(size), 0);
  r->roots = roots.parent;
  return info;
}

static ZxValue webgl_program_parameter(WebGLDevice *d, GLuint id, GLenum key,
                                       int shader) {
  GLint value = 0;
  int flag = key == GL_DELETE_STATUS;
  if (shader) {
    if (key == GL_COMPILE_STATUS) {
      flag = 1;
    } else if (!flag && key != GL_SHADER_TYPE) {
      webgl_error(d, GL_INVALID_ENUM);
      return zx_null();
    }
    dom_gl.GetShaderiv(id, key, &value);
  } else {
    if (key == GL_LINK_STATUS || key == GL_VALIDATE_STATUS) {
      flag = 1;
    } else if (!flag && key != GL_ATTACHED_SHADERS && key != GL_ACTIVE_ATTRIBUTES &&
               key != GL_ACTIVE_UNIFORMS &&
               !(d->second && (key == GL_ACTIVE_UNIFORM_BLOCKS ||
                               key == GL_TRANSFORM_FEEDBACK_VARYINGS ||
                               key == GL_TRANSFORM_FEEDBACK_BUFFER_MODE))) {
      webgl_error(d, GL_INVALID_ENUM);
      return zx_null();
    }
    dom_gl.GetProgramiv(id, key, &value);
  }
  return flag ? zx_boolean(value) : zx_number(value);
}

static char *webgl_program_text(GLuint id, int op, GLuint index, GLenum *type,
                                GLint *size) {
  GLint capacity = 0;
  switch (op) {
  case WP_SHADER_SOURCE:
  case WP_SHADER_LOG:
    dom_gl.GetShaderiv(
        id, op == WP_SHADER_SOURCE ? GL_SHADER_SOURCE_LENGTH : GL_INFO_LOG_LENGTH,
        &capacity);
    break;
  case WP_PROGRAM_LOG:
    dom_gl.GetProgramiv(id, GL_INFO_LOG_LENGTH, &capacity);
    break;
  case WP_BLOCK_NAME:
    dom_gl.GetActiveUniformBlockiv(id, index, GL_UNIFORM_BLOCK_NAME_LENGTH, &capacity);
    break;
  default:
    dom_gl.GetProgramiv(id,
                        op == WP_ATTRIBUTE ? GL_ACTIVE_ATTRIBUTE_MAX_LENGTH
                        : op == WP_UNIFORM ? GL_ACTIVE_UNIFORM_MAX_LENGTH
                                           : GL_TRANSFORM_FEEDBACK_VARYING_MAX_LENGTH,
                        &capacity);
  }
  if (capacity <= 0) {
    return NULL;
  }
  char *text = calloc(capacity, 1);
  if (!text) {
    return NULL;
  }
  switch (op) {
  case WP_SHADER_SOURCE:
    dom_gl.GetShaderSource(id, capacity, NULL, text);
    break;
  case WP_SHADER_LOG:
    dom_gl.GetShaderInfoLog(id, capacity, NULL, text);
    break;
  case WP_PROGRAM_LOG:
    dom_gl.GetProgramInfoLog(id, capacity, NULL, text);
    break;
  case WP_BLOCK_NAME:
    dom_gl.GetActiveUniformBlockName(id, index, capacity, NULL, text);
    break;
  case WP_ATTRIBUTE:
    dom_gl.GetActiveAttrib(id, index, capacity, NULL, size, type, text);
    break;
  case WP_UNIFORM:
    dom_gl.GetActiveUniform(id, index, capacity, NULL, size, type, text);
    break;
  case WP_VARYING:
    dom_gl.GetTransformFeedbackVarying(id, index, capacity, NULL, size, type, text);
    break;
  }
  return text;
}

/* Arrays of uniform indices and feedback names are converted before binding. */
static ZxValue webgl_program_list(ZxRuntime *r, WebGLDevice *d, ZxValue state,
                                  ZxValue owner, int op, ZxValue values, GLenum key) {
  if (values.type != ZX_ARRAY || values.heap->length > INT_MAX) {
    dom_exception(r, "TypeError", "Expected a WebGL sequence");
  }
  size_t n = values.heap->length;
  ZxValue strings = zx_array(r, NULL, 0);
  ZxRoots roots = {r->roots, &strings, 1};
  r->roots = &roots;
  for (size_t i = 0; i < n; i++) {
    ZxValue item = zx_get(r, values, zx_number(i));
    push(r, strings,
         op == WP_UNIFORM_INFO ? zx_number(webidl_uint32(r, item)) : zx_text(r, item));
  }
  WebGLObject *program = webgl_find(state, WG_PROGRAM, 0, owner);
  if (!program) {
    r->roots = roots.parent;
    webgl_error(d, GL_INVALID_OPERATION);
    return zx_null();
  }
  GLuint id = program->id;
  GLuint *indices = calloc(n + 1, sizeof *indices);
  GLint *data = calloc(n + 1, sizeof *data);
  char **names = calloc(n + 1, sizeof *names);
  if (!indices || !data || !names) {
    zx_error("out of memory");
  }
  for (size_t i = 0; i < n; i++) {
    if (op == WP_UNIFORM_INFO) {
      indices[i] = strings.heap->items[i].number;
    } else {
      names[i] = zx_to_utf8(r, strings.heap->items[i]);
    }
  }
  WebGLBinding old;
  ZxValue result = zx_void();
  if (webgl_bind(d, &old)) {
    if (op == WP_VARYINGS) {
      dom_gl.TransformFeedbackVaryings(id, n, (const char *const *)names, key);
    } else if (op == WP_UNIFORM_INDICES) {
      dom_gl.GetUniformIndices(id, n, (const char *const *)names, indices);
    } else {
      dom_gl.GetActiveUniformsiv(id, n, indices, key, data);
    }
    webgl_unbind(d, old);
    if (op != WP_VARYINGS) {
      result = zx_array(r, NULL, 0);
      strings = result;
      for (size_t i = 0; i < n; i++) {
        push(r, result,
             op == WP_UNIFORM_INDICES         ? zx_number(indices[i])
             : key == GL_UNIFORM_IS_ROW_MAJOR ? zx_boolean(data[i])
                                              : zx_number(data[i]));
      }
    }
  }
  for (size_t i = 0; i < n; i++) {
    free(names[i]);
  }
  free(names);
  free(indices);
  free(data);
  r->roots = roots.parent;
  return result;
}

static ZxValue webgl_program_call(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  (void)fn;
  (void)count;
  int slot = args[0].number, second = slot < 0, i = second ? -1 - slot : slot;
  int op = webgl_program_ops[i].op;
  const char *sig = webgl_program_ops[i].sig;
  ZxValue *call = args[1].heap->items;
  ZxValue state = webidl_state(r, call[0], second ? HOST_WEBGL2_KEY : HOST_WEBGL_KEY);
  Canvas *c = zx_userdata_data(state.heap->items[0], &canvas_class);
  WebGLDevice *d = c->gl;
  need_arguments(r, second ? "WebGL2RenderingContext" : "WebGLRenderingContext",
                 webgl_program_ops[i].name, args[1].heap->length - 1, strlen(sig));
  GLuint a[3] = {0};
  ZxValue text = zx_void();
  for (size_t k = 0; sig[k]; k++) {
    if (sig[k] == 'i') {
      a[k] = webidl_uint32(r, call[k + 1]);
    }
    if (sig[k] == 't') {
      text = zx_text(r, call[k + 1]);
    }
  }
  WebGLObject *program = NULL, *shader = NULL;
  for (size_t k = 0; sig[k]; k++) {
    if (sig[k] != 'p' && sig[k] != 's') {
      continue;
    }
    if (op == WP_USE && call[1].type == ZX_NULL) {
      continue;
    }
    WebGLObject *o =
        webgl_find(state, sig[k] == 'p' ? WG_PROGRAM : WG_SHADER, 0, call[k + 1]);
    if (!o) {
      webgl_error(d, GL_INVALID_OPERATION);
      return zx_null();
    }
    a[k] = o->id;
    if (sig[k] == 's') {
      shader = o;
    }
    if (sig[k] == 'p') {
      program = o;
    }
  }
  GLuint id = a[0];
  if (op == WP_VARYINGS || op == WP_UNIFORM_INDICES || op == WP_UNIFORM_INFO) {
    return webgl_program_list(r, d, state, call[1], op, call[2], a[2]);
  }
  char *input = text.type == ZX_STRING ? zx_to_utf8(r, text) : NULL, *output = NULL;
  WebGLBinding old;
  if (!webgl_bind(d, &old)) {
    free(input);
    return zx_null();
  }
  ZxValue result = zx_void();
  GLuint shaders[2] = {0};
  GLint size = 0, location = -1;
  GLenum type = 0;
  switch (op) {
  case WP_SOURCE:
    dom_gl.ShaderSource(id, 1, (const char *const *)&input, NULL);
    break;
  case WP_COMPILE: {
    /* A driver cache hit can leave the previous failed compilation's log
     * intact. Suppress only that unchanged log, preserving new warnings. */
    GLint success = 0;
    dom_gl.GetShaderiv(id, GL_COMPILE_STATUS, &success);
    char *prior = success && !shader->stale_log
                      ? NULL
                      : webgl_program_text(id, WP_SHADER_LOG, 0, NULL, NULL);
    dom_gl.CompileShader(id);
    dom_gl.GetShaderiv(id, GL_COMPILE_STATUS, &success);
    shader->stale_log = 0;
    if (success && prior && *prior) {
      char *current = webgl_program_text(id, WP_SHADER_LOG, 0, NULL, NULL);
      shader->stale_log = current && !strcmp(prior, current);
      free(current);
    }
    free(prior);
    break;
  }
  case WP_SHADER_SOURCE:
  case WP_SHADER_LOG:
  case WP_PROGRAM_LOG:
  case WP_BLOCK_NAME:
  case WP_ATTRIBUTE:
  case WP_UNIFORM:
  case WP_VARYING:
    if (op != WP_SHADER_LOG || !shader->stale_log) {
      output = webgl_program_text(id, op, a[1], &type, &size);
    }
    break;
  case WP_PROGRAM_PARAMETER:
  case WP_SHADER_PARAMETER:
    result = webgl_program_parameter(d, id, a[1], op == WP_SHADER_PARAMETER);
    break;
  case WP_ATTACH:
    dom_gl.AttachShader(id, a[1]);
    break;
  case WP_DETACH:
    dom_gl.DetachShader(id, a[1]);
    break;
  case WP_ATTACHED:
    dom_gl.GetAttachedShaders(id, 2, &size, shaders);
    break;
  case WP_BIND_ATTRIBUTE:
    dom_gl.BindAttribLocation(id, a[1], input);
    break;
  case WP_LINK:
    dom_gl.LinkProgram(id);
    webgl_invalidate_locations(state, program);
    break;
  case WP_USE:
    dom_gl.UseProgram(id);
    break;
  case WP_VALIDATE:
    dom_gl.ValidateProgram(id);
    break;
  case WP_ATTRIBUTE_LOCATION:
    result = zx_number(dom_gl.GetAttribLocation(id, input));
    break;
  case WP_FRAG_LOCATION:
    result = zx_number(dom_gl.GetFragDataLocation(id, input));
    break;
  case WP_UNIFORM_LOCATION:
    location = dom_gl.GetUniformLocation(id, input);
    if (location >= 0) {
      GLint total = 0;
      dom_gl.GetProgramiv(id, GL_ACTIVE_UNIFORMS, &total);
      for (GLint k = 0; k < total; k++) {
        char *name = webgl_program_text(id, WP_UNIFORM, k, &type, &size);
        if (!name) {
          continue;
        }
        GLint start = dom_gl.GetUniformLocation(id, name);
        free(name);
        if (start >= 0 && location >= start && location - start < size) {
          break;
        }
      }
    }
    break;
  case WP_BLOCK_INDEX:
    result = zx_number(dom_gl.GetUniformBlockIndex(id, input));
    break;
  case WP_BLOCK_BINDING:
    dom_gl.UniformBlockBinding(id, a[1], a[2]);
    break;
  case WP_BLOCK_PARAMETER:
    switch (a[2]) {
    case GL_UNIFORM_BLOCK_BINDING:
    case GL_UNIFORM_BLOCK_DATA_SIZE:
    case GL_UNIFORM_BLOCK_ACTIVE_UNIFORMS:
    case GL_UNIFORM_BLOCK_REFERENCED_BY_VERTEX_SHADER:
    case GL_UNIFORM_BLOCK_REFERENCED_BY_FRAGMENT_SHADER:
      dom_gl.GetActiveUniformBlockiv(id, a[1], a[2], &size);
      result = a[2] == GL_UNIFORM_BLOCK_REFERENCED_BY_VERTEX_SHADER ||
                       a[2] == GL_UNIFORM_BLOCK_REFERENCED_BY_FRAGMENT_SHADER
                   ? zx_boolean(size)
                   : zx_number(size);
      break;
    default:
      webgl_error(d, GL_INVALID_ENUM);
      result = zx_null();
    }
    break;
  case WP_BEGIN:
    dom_gl.BeginTransformFeedback(id);
    break;
  case WP_END:
    dom_gl.EndTransformFeedback();
    break;
  case WP_PAUSE:
    dom_gl.PauseTransformFeedback();
    break;
  case WP_RESUME:
    dom_gl.ResumeTransformFeedback();
    break;
  }
  webgl_unbind(d, old);
  free(input);
  if (op == WP_ATTACHED) {
    ZxValue items[2];
    for (int j = 0; j < size; j++) {
      items[j] = webgl_lookup(state, WG_SHADER, shaders[j]);
    }
    result = zx_array(r, items, size);
  } else if (op == WP_ATTRIBUTE || op == WP_UNIFORM || op == WP_VARYING) {
    result =
        output && *output ? webgl_active_info(r, state, output, size, type) : zx_null();
  } else if (op == WP_SHADER_SOURCE || op == WP_SHADER_LOG || op == WP_PROGRAM_LOG ||
             op == WP_BLOCK_NAME) {
    result = zx_utf8(r, output ? output : "");
  } else if (op == WP_UNIFORM_LOCATION) {
    result = location < 0 ? zx_null()
                          : webgl_wrap(r, state,
                                       (WebGLObject){.kind = WG_LOCATION,
                                                     .id = id,
                                                     .location = location,
                                                     .target = type,
                                                     .owner = program->object});
  }
  free(output);
  return result;
}

static void webgl_program_methods(ZxRuntime *r, ZxValue proto, int second) {
  for (size_t i = 0; i < sizeof webgl_program_ops / sizeof *webgl_program_ops; i++) {
    if (!second && webgl_program_ops[i].op >= WP_FRAG_LOCATION) {
      continue;
    }
    const char *name = webgl_program_ops[i].name;
    int slot = second ? -1 - (int)i : (int)i;
    put(r, proto, name,
        receiver_function(r, webgl_program_call, zx_number(slot), name,
                          strlen(webgl_program_ops[i].sig)));
  }
}

/* Convert sequences before looking up a location. A JS getter may have
 * relinked the program or deleted it while the values were being converted. */
typedef union {
  GLfloat f[16];
  GLint i[16];
  GLuint u[16];
} WebGLValues;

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

static void webgl_components(ZxRuntime *r, WebGLValues *v, int kind,
                             const ZxValue *args, int n) {
  for (int i = 0; i < n; i++) {
    if (kind == ZX_TA_F32) {
      v->f[i] = webidl_number(r, args[i]).number;
    } else if (kind == ZX_TA_U32) {
      v->u[i] = webidl_uint32(r, args[i]);
    } else {
      v->i[i] = (GLint)webidl_uint32(r, args[i]);
    }
  }
}

typedef struct {
  const char *name;
  GLenum type;
  int kind, width, vector, matrix, modern;
} WebGLUniform;

static const WebGLUniform webgl_uniforms[] = {
    {"getUniform", 0, 0, 0, 0, 0, 0},
#define COMPONENTS(n, suffix, type, kind)                                              \
  {"uniform" #n #suffix, type, kind, n, 0, 0, kind == ZX_TA_U32}, {                    \
    "uniform" #n #suffix "v", type, kind, n, 1, 0, kind == ZX_TA_U32                   \
  }
    COMPONENTS(1, f, GL_FLOAT, ZX_TA_F32),
    COMPONENTS(2, f, GL_FLOAT_VEC2, ZX_TA_F32),
    COMPONENTS(3, f, GL_FLOAT_VEC3, ZX_TA_F32),
    COMPONENTS(4, f, GL_FLOAT_VEC4, ZX_TA_F32),
    COMPONENTS(1, i, GL_INT, ZX_TA_I32),
    COMPONENTS(2, i, GL_INT_VEC2, ZX_TA_I32),
    COMPONENTS(3, i, GL_INT_VEC3, ZX_TA_I32),
    COMPONENTS(4, i, GL_INT_VEC4, ZX_TA_I32),
    COMPONENTS(1, ui, GL_UNSIGNED_INT, ZX_TA_U32),
    COMPONENTS(2, ui, GL_UNSIGNED_INT_VEC2, ZX_TA_U32),
    COMPONENTS(3, ui, GL_UNSIGNED_INT_VEC3, ZX_TA_U32),
    COMPONENTS(4, ui, GL_UNSIGNED_INT_VEC4, ZX_TA_U32),
#undef COMPONENTS
#define MATRIX(dim, n, modern)                                                         \
  {"uniformMatrix" #dim "fv", GL_FLOAT_MAT##dim, ZX_TA_F32, n, 1, 1, modern}
    MATRIX(2, 4, 0),
    MATRIX(3, 9, 0),
    MATRIX(4, 16, 0),
    MATRIX(2x3, 6, 1),
    MATRIX(2x4, 8, 1),
    MATRIX(3x2, 6, 1),
    MATRIX(3x4, 12, 1),
    MATRIX(4x2, 8, 1),
    MATRIX(4x3, 12, 1)
#undef MATRIX
};

static void webgl_upload(GLenum type, GLint loc, GLsizei n, const void *data) {
  switch (type) {
  case GL_FLOAT:
    dom_gl.Uniform1fv(loc, n, data);
    break;
  case GL_FLOAT_VEC2:
    dom_gl.Uniform2fv(loc, n, data);
    break;
  case GL_FLOAT_VEC3:
    dom_gl.Uniform3fv(loc, n, data);
    break;
  case GL_FLOAT_VEC4:
    dom_gl.Uniform4fv(loc, n, data);
    break;
  case GL_INT:
    dom_gl.Uniform1iv(loc, n, data);
    break;
  case GL_INT_VEC2:
    dom_gl.Uniform2iv(loc, n, data);
    break;
  case GL_INT_VEC3:
    dom_gl.Uniform3iv(loc, n, data);
    break;
  case GL_INT_VEC4:
    dom_gl.Uniform4iv(loc, n, data);
    break;
  case GL_UNSIGNED_INT:
    dom_gl.Uniform1uiv(loc, n, data);
    break;
  case GL_UNSIGNED_INT_VEC2:
    dom_gl.Uniform2uiv(loc, n, data);
    break;
  case GL_UNSIGNED_INT_VEC3:
    dom_gl.Uniform3uiv(loc, n, data);
    break;
  case GL_UNSIGNED_INT_VEC4:
    dom_gl.Uniform4uiv(loc, n, data);
    break;
#define MATRIX(dim)                                                                    \
  case GL_FLOAT_MAT##dim:                                                              \
    dom_gl.UniformMatrix##dim##fv(loc, n, GL_FALSE, data);                             \
    break
    MATRIX(2);
    MATRIX(3);
    MATRIX(4);
    MATRIX(2x3);
    MATRIX(2x4);
    MATRIX(3x2);
    MATRIX(3x4);
    MATRIX(4x2);
    MATRIX(4x3);
#undef MATRIX
  }
}

static ZxValue webgl_read_uniform(ZxRuntime *r, WebGLDevice *d, WebGLObject *loc) {
  int kind = ZX_TA_I32, n = 1,
      boolean = loc->target >= GL_BOOL && loc->target <= GL_BOOL_VEC4;
  if (boolean) {
    n = loc->target - GL_BOOL + 1;
  }
  for (size_t j = 1; j < sizeof webgl_uniforms / sizeof *webgl_uniforms; j++) {
    if (webgl_uniforms[j].type == loc->target) {
      kind = webgl_uniforms[j].kind;
      n = webgl_uniforms[j].width;
      break;
    }
  }
  WebGLValues v = {0};
  WebGLBinding old;
  if (!webgl_bind(d, &old)) {
    return zx_null();
  }
  if (kind == ZX_TA_F32) {
    dom_gl.GetUniformfv(loc->id, loc->location, v.f);
  } else if (kind == ZX_TA_U32) {
    dom_gl.GetUniformuiv(loc->id, loc->location, v.u);
  } else {
    dom_gl.GetUniformiv(loc->id, loc->location, v.i);
  }
  webgl_unbind(d, old);
  if (boolean) {
    ZxValue flags[4];
    for (int i = 0; i < n; i++) {
      flags[i] = zx_boolean(v.i[i]);
    }
    return n == 1 ? flags[0] : zx_array(r, flags, n);
  }
  if (n > 1) {
    return zx_numeric_array(r, kind, &v, n);
  }
  if (kind == ZX_TA_F32) {
    return zx_number(v.f[0]);
  }
  return kind == ZX_TA_U32 ? zx_number(v.u[0]) : zx_number(v.i[0]);
}

static int webgl_uniform_arity(const WebGLUniform *u) {
  return !u->type ? 2 : u->vector ? 2 + u->matrix : u->width + 1;
}

static ZxValue webgl_uniform_call(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  (void)fn;
  (void)count;
  int slot = args[0].number, second = slot < 0, i = second ? -1 - slot : slot;
  const WebGLUniform *u = &webgl_uniforms[i];
  ZxValue *call = args[1].heap->items;
  ZxValue state = webidl_state(r, call[0], second ? HOST_WEBGL2_KEY : HOST_WEBGL_KEY);
  Canvas *c = zx_userdata_data(state.heap->items[0], &canvas_class);
  WebGLDevice *d = c->gl;
  size_t argc = args[1].heap->length - 1, required = webgl_uniform_arity(u);
  need_arguments(r, second ? "WebGL2RenderingContext" : "WebGLRenderingContext",
                 u->name, argc, required);
  WebGLValues values = {0};
  const void *data = &values;
  size_t n = u->width;
  if (i && call[1].type == ZX_NULL) {
    return zx_void();
  }
  if (u->vector) {
    size_t offset =
        second && argc > required ? webidl_uint32(r, call[required + 1]) : 0;
    size_t length =
        second && argc > required + 1 ? webidl_uint32(r, call[required + 2]) : 0;
    data = webgl_sequence(r, call[required], u->kind, &n);
    if ((u->matrix && zx_truth(call[2])) || offset > n || length > n - offset) {
      webgl_error(d, GL_INVALID_VALUE);
      return zx_void();
    }
    n = length ? length : n - offset;
    if (!n || n > INT_MAX || n % u->width) {
      webgl_error(d, GL_INVALID_VALUE);
      return zx_void();
    }
    data = (const unsigned char *)data + offset * 4;
  } else if (i) {
    webgl_components(r, &values, u->kind, call + 2, u->width);
  }
  WebGLObject *loc = webgl_find(state, WG_LOCATION, 0, call[i ? 1 : 2]);
  WebGLObject *p = loc ? webgl_find(state, WG_PROGRAM, 0, loc->owner) : NULL;
  if (!p || (!i && !zx_same_value(call[1], p->object))) {
    webgl_error(d, GL_INVALID_OPERATION);
    return i ? zx_void() : zx_null();
  }
  if (!i) {
    return webgl_read_uniform(r, d, loc);
  }
  WebGLBinding old;
  if (webgl_bind(d, &old)) {
    GLint current = 0;
    dom_gl.GetIntegerv(GL_CURRENT_PROGRAM, &current);
    if ((GLuint)current != p->id) {
      webgl_error(d, GL_INVALID_OPERATION);
    } else {
      webgl_upload(u->type, loc->location, n / u->width, data);
    }
    webgl_unbind(d, old);
  }
  return zx_void();
}

static void webgl_uniform_methods(ZxRuntime *r, ZxValue proto, int second) {
  for (size_t i = 0; i < sizeof webgl_uniforms / sizeof *webgl_uniforms; i++) {
    const WebGLUniform *u = &webgl_uniforms[i];
    if (!second && u->modern) {
      continue;
    }
    int slot = second ? -1 - (int)i : (int)i;
    put(r, proto, u->name,
        receiver_function(r, webgl_uniform_call, zx_number(slot), u->name,
                          webgl_uniform_arity(u)));
  }
}

/* Constant attributes belong to the context. Array formats, bindings and
 * offsets belong to the current VAO and are queried directly from GLES. */
enum {
  WA_FLOAT,
  WA_ENABLE,
  WA_DISABLE,
  WA_POINTER,
  WA_OFFSET,
  WA_GET,
  WA_ARRAYS,
  WA_ELEMENTS,
  WA_INT,
  WA_UINT,
  WA_IPOINTER,
  WA_DIVISOR,
  WA_INSTANCED,
  WA_INDEXED,
  WA_RANGE
};

static const struct {
  const char *name;
  int op, width, vector, arity;
} webgl_attributes_ops[] = {

#define ATTR(name, op, n)                                                              \
  {"vertexAttrib" #name, op, n, 0, n + 1}, {"vertexAttrib" #name "v", op, n, 1, 2}
    ATTR(1f, WA_FLOAT, 1),
    ATTR(2f, WA_FLOAT, 2),
    ATTR(3f, WA_FLOAT, 3),
    ATTR(4f, WA_FLOAT, 4),
    ATTR(I4i, WA_INT, 4),
    ATTR(I4ui, WA_UINT, 4),
#undef ATTR
    {"enableVertexAttribArray", WA_ENABLE, 0, 0, 1},
    {"disableVertexAttribArray", WA_DISABLE, 0, 0, 1},
    {"vertexAttribPointer", WA_POINTER, 0, 0, 6},
    {"getVertexAttribOffset", WA_OFFSET, 0, 0, 2},
    {"getVertexAttrib", WA_GET, 0, 0, 2},
    {"vertexAttribIPointer", WA_IPOINTER, 0, 0, 5},
    {"vertexAttribDivisor", WA_DIVISOR, 0, 0, 2},
    {"drawArrays", WA_ARRAYS, 0, 0, 3},
    {"drawElements", WA_ELEMENTS, 0, 0, 4},
    {"drawArraysInstanced", WA_INSTANCED, 0, 0, 4},
    {"drawElementsInstanced", WA_INDEXED, 0, 0, 5},
    {"drawRangeElements", WA_RANGE, 0, 0, 6}};

static void webgl_draw(WebGLDevice *d, int op, const GLuint *a) {
  GLint program = 0;
  dom_gl.GetIntegerv(GL_CURRENT_PROGRAM, &program);
  if (!program) {
    webgl_error(d, GL_INVALID_OPERATION);
    return;
  }
  if (op == WA_ARRAYS || op == WA_INSTANCED) {
    if (op == WA_ARRAYS) {
      dom_gl.DrawArrays(a[0], a[1], a[2]);
    } else {
      dom_gl.DrawArraysInstanced(a[0], a[1], a[2], a[3]);
    }
  } else {
    int k = op == WA_RANGE ? 3 : 1;
    GLsizei count = a[k];
    GLenum type = a[k + 1];
    GLuint offset = a[k + 2];
    int size = type == GL_UNSIGNED_BYTE               ? 1
               : type == GL_UNSIGNED_SHORT            ? 2
               : d->second && type == GL_UNSIGNED_INT ? 4
                                                      : 0;
    if (!size) {
      webgl_error(d, GL_INVALID_ENUM);
      return;
    }
    if (count < 0 || offset > INT_MAX) {
      webgl_error(d, GL_INVALID_VALUE);
      return;
    }
    GLint buffer = 0, bytes = 0;
    dom_gl.GetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &buffer);
    if (buffer) {
      dom_gl.GetBufferParameteriv(GL_ELEMENT_ARRAY_BUFFER, GL_BUFFER_SIZE, &bytes);
    }
    if (!buffer || offset % size || (int64_t)offset + (int64_t)size * count > bytes) {
      webgl_error(d, GL_INVALID_OPERATION);
      return;
    }
    const void *indices = (const void *)(uintptr_t)offset;
    if (op == WA_ELEMENTS) {
      dom_gl.DrawElements(a[0], count, type, indices);
    } else if (op == WA_RANGE) {
      dom_gl.DrawRangeElements(a[0], a[1], a[2], count, type, indices);
    } else {
      dom_gl.DrawElementsInstanced(a[0], count, type, indices, a[4]);
    }
  }
  d->dirty = 1;
}

static void webgl_pointer(WebGLDevice *d, int integer, const GLuint *a) {
  GLint buffer = 0;
  dom_gl.GetIntegerv(GL_ARRAY_BUFFER_BINDING, &buffer);
  GLenum type = a[2];
  GLuint stride = a[integer ? 3 : 4], offset = a[integer ? 4 : 5];
  int width = type == GL_BYTE || type == GL_UNSIGNED_BYTE                ? 1
              : type == GL_SHORT || type == GL_UNSIGNED_SHORT            ? 2
              : !integer && type == GL_FLOAT                             ? 4
              : d->second && (type == GL_INT || type == GL_UNSIGNED_INT) ? 4
              : d->second && !integer && type == GL_HALF_FLOAT           ? 2
                                                                         : 0;
  if (!width) {
    webgl_error(d, GL_INVALID_ENUM);
    return;
  }
  if (stride > 255 || offset > INT_MAX) {
    webgl_error(d, GL_INVALID_VALUE);
    return;
  }
  if (!buffer || offset % width || stride % width) {
    webgl_error(d, GL_INVALID_OPERATION);
    return;
  }
  const void *address = (const void *)(uintptr_t)offset;
  if (integer) {
    dom_gl.VertexAttribIPointer(a[0], a[1], type, stride, address);
  } else {
    dom_gl.VertexAttribPointer(a[0], a[1], type, a[3], stride, address);
  }
}

static ZxValue webgl_attribute_call(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                    size_t count) {
  (void)fn;
  (void)count;
  int slot = args[0].number, second = slot < 0, i = second ? -1 - slot : slot;
  int op = webgl_attributes_ops[i].op, width = webgl_attributes_ops[i].width,
      arity = webgl_attributes_ops[i].arity;
  ZxValue *call = args[1].heap->items;
  ZxValue state = webidl_state(r, call[0], second ? HOST_WEBGL2_KEY : HOST_WEBGL_KEY);
  Canvas *c = zx_userdata_data(state.heap->items[0], &canvas_class);
  WebGLDevice *d = c->gl;
  need_arguments(r, second ? "WebGL2RenderingContext" : "WebGLRenderingContext",
                 webgl_attributes_ops[i].name, args[1].heap->length - 1, arity);
  GLuint a[6] = {webidl_uint32(r, call[1])};
  GLuint index = a[0];
  int kind = op == WA_INT ? ZX_TA_I32 : op == WA_UINT ? ZX_TA_U32 : ZX_TA_F32;
  WebGLValues v = {.f = {0, 0, 0, 1}};
  if (width) {
    if (webgl_attributes_ops[i].vector) {
      size_t n = 0;
      const void *data = webgl_sequence(r, call[2], kind, &n);
      if (n < (size_t)width) {
        webgl_error(d, GL_INVALID_VALUE);
        return zx_void();
      }
      memcpy(&v, data, width * 4);
    } else {
      webgl_components(r, &v, kind, call + 2, width);
    }
  } else {
    for (int k = 1; k < arity; k++) {
      a[k] = op == WA_POINTER && k == 3 ? !!zx_truth(call[k + 1])
                                        : webidl_uint32(r, call[k + 1]);
    }
  }
  WebGLBinding old;
  if (!webgl_bind(d, &old)) {
    return zx_null();
  }
  ZxValue result = zx_void();
  GLint value = 0;
  void *pointer = NULL;
  int array = 0;
  if (op == WA_ARRAYS || op == WA_ELEMENTS || op >= WA_INSTANCED) {
    webgl_draw(d, op, a);
  } else if (index >= (GLuint)d->attribute_count) {
    webgl_error(d, GL_INVALID_VALUE);
    result = op == WA_GET ? zx_null() : zx_void();
  } else {
    switch (op) {
    case WA_FLOAT:
    case WA_INT:
    case WA_UINT:
      if (op == WA_FLOAT) {
        dom_gl.VertexAttrib4fv(index, v.f);
      } else if (op == WA_INT) {
        dom_gl.VertexAttribI4iv(index, v.i);
      } else {
        dom_gl.VertexAttribI4uiv(index, v.u);
      }
      d->attribute_kinds[index] = kind;
      break;
    case WA_ENABLE:
      dom_gl.EnableVertexAttribArray(index);
      break;
    case WA_DISABLE:
      dom_gl.DisableVertexAttribArray(index);
      break;
    case WA_POINTER:
    case WA_IPOINTER:
      webgl_pointer(d, op == WA_IPOINTER, a);
      break;
    case WA_DIVISOR:
      dom_gl.VertexAttribDivisor(index, a[1]);
      break;
    case WA_OFFSET:
      dom_gl.GetVertexAttribPointerv(index, a[1], &pointer);
      result = zx_number((uintptr_t)pointer);
      break;
    case WA_GET:
      switch (a[1]) {
      case GL_CURRENT_VERTEX_ATTRIB:
        array = 1;
        kind = d->attribute_kinds[index];
        if (kind == ZX_TA_I32) {
          dom_gl.GetVertexAttribIiv(index, a[1], v.i);
        } else if (kind == ZX_TA_U32) {
          dom_gl.GetVertexAttribIuiv(index, a[1], v.u);
        } else {
          kind = ZX_TA_F32;
          dom_gl.GetVertexAttribfv(index, a[1], v.f);
        }
        break;
      case GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING:
        dom_gl.GetVertexAttribiv(index, a[1], &value);
        result = webgl_lookup(state, WG_BUFFER, value);
        break;
      case GL_VERTEX_ATTRIB_ARRAY_ENABLED:
      case GL_VERTEX_ATTRIB_ARRAY_NORMALIZED:
      case GL_VERTEX_ATTRIB_ARRAY_INTEGER:
      case GL_VERTEX_ATTRIB_ARRAY_SIZE:
      case GL_VERTEX_ATTRIB_ARRAY_TYPE:
      case GL_VERTEX_ATTRIB_ARRAY_STRIDE:
      case GL_VERTEX_ATTRIB_ARRAY_DIVISOR:
        if (!second && (a[1] == GL_VERTEX_ATTRIB_ARRAY_INTEGER ||
                        a[1] == GL_VERTEX_ATTRIB_ARRAY_DIVISOR)) {
          webgl_error(d, GL_INVALID_ENUM);
          result = zx_null();
          break;
        }
        dom_gl.GetVertexAttribiv(index, a[1], &value);
        result = a[1] == GL_VERTEX_ATTRIB_ARRAY_ENABLED ||
                         a[1] == GL_VERTEX_ATTRIB_ARRAY_NORMALIZED ||
                         a[1] == GL_VERTEX_ATTRIB_ARRAY_INTEGER
                     ? zx_boolean(value)
                     : zx_number(value);
        break;
      default:
        webgl_error(d, GL_INVALID_ENUM);
        result = zx_null();
      }
    }
  }
  webgl_unbind(d, old);
  return array ? zx_numeric_array(r, kind, &v, 4) : result;
}

static void webgl_attribute_methods(ZxRuntime *r, ZxValue proto, int second) {
  for (size_t i = 0; i < sizeof webgl_attributes_ops / sizeof *webgl_attributes_ops;
       i++) {
    if (!second && webgl_attributes_ops[i].op >= WA_INT) {
      continue;
    }
    int slot = second ? -1 - (int)i : (int)i;
    const char *name = webgl_attributes_ops[i].name;
    put(r, proto, name,
        receiver_function(r, webgl_attribute_call, zx_number(slot), name,
                          webgl_attributes_ops[i].arity));
  }
}
