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
  WebGLObject *program = NULL;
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
  case WP_COMPILE:
    dom_gl.CompileShader(id);
    break;
  case WP_SHADER_SOURCE:
  case WP_SHADER_LOG:
  case WP_PROGRAM_LOG:
  case WP_BLOCK_NAME:
  case WP_ATTRIBUTE:
  case WP_UNIFORM:
  case WP_VARYING:
    output = webgl_program_text(id, op, a[1], &type, &size);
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
    program->generation++;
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
                                                     .generation = program->generation,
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
