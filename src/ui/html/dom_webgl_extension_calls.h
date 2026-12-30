/* The objects getExtension returns, and the calls on them. */
static void webgl_extension_receiver(ZxRuntime *r, ZxValue state, int extension,
                                     ZxValue receiver) {
  ZxValue made = state.heap->items[2].heap->items[extension];
  if (made.type == ZX_VOID || !zx_same_value(receiver, made)) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
}

/* Explicit context loss keeps the DOM context object but retires all of
 * its resources. Restoration initializes a fresh drawing buffer and state. */
static ZxValue webgl_lose(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  ZxValue state = args[0];
  webgl_extension_receiver(r, state, WX_LOSE, args[1].heap->items[0]);
  Canvas *c = zx_userdata_data(state.heap->items[0], &canvas_class);
  WebGLDevice *d = c->gl;
  if (d->lost) {
    webgl_error(d, GL_INVALID_OPERATION);
  } else {
    d->lost = 1;
    d->error = 0x9242;
    /* Losing keeps its own object, which has to restore the context. */
    for (int i = 0; i < WX_COUNT; i++) {
      if (i != WX_LOSE) {
        state.heap->items[2].heap->items[i] = zx_void();
      }
    }
    while (state.heap->length > 4) {
      remove_index(state, state.heap->length - 1);
    }
  }
  return zx_void();
}

static ZxValue webgl_restore(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  (void)count;
  ZxValue state = args[0];
  webgl_extension_receiver(r, state, WX_LOSE, args[1].heap->items[0]);
  Canvas *c = zx_userdata_data(state.heap->items[0], &canvas_class);
  WebGLDevice *d = c->gl;
  if (!d->lost) {
    webgl_error(d, GL_INVALID_OPERATION);
  } else {
    WebGLDevice *fresh =
        webgl_create(d->second ? 3 : 2, d->options, c->width, c->height);
    if (fresh) {
      WebGLDevice old = *d;
      *d = *fresh;
      *fresh = old;
      webgl_destroy(fresh);
    }
  }
  return zx_void();
}

enum { WM_CONTEXT, WM_INDEXED, WM_MULTI, WM_VIEWS, WM_SHADER, WM_PROFILES };

enum {
  WD_ENABLE,
  WD_DISABLE,
  WD_EQUATION,
  WD_EQUATIONS,
  WD_FUNCTION,
  WD_FUNCTIONS,
  WD_MASK
};

/* A WM_CONTEXT call is the named method of a context in one of its tables. For
 * the others, signature i is an integer, b a boolean and l a list, which has an
 * offset after it. */
static const struct {
  int extension;
  const char *name;
  int call, op;
  const char *method, *signature;
} webgl_extension_ops[] = {
    {WX_INSTANCED, "vertexAttribDivisorANGLE", WM_CONTEXT, 0, "vertexAttribDivisor",
     "ii"},
    {WX_INSTANCED, "drawArraysInstancedANGLE", WM_CONTEXT, 0, "drawArraysInstanced",
     "iiii"},
    {WX_INSTANCED, "drawElementsInstancedANGLE", WM_CONTEXT, 0, "drawElementsInstanced",
     "iiiii"},
    {WX_VERTEX_ARRAY, "createVertexArrayOES", WM_CONTEXT, 0, "createVertexArray", ""},
    {WX_VERTEX_ARRAY, "deleteVertexArrayOES", WM_CONTEXT, 0, "deleteVertexArray", "o"},
    {WX_VERTEX_ARRAY, "isVertexArrayOES", WM_CONTEXT, 0, "isVertexArray", "o"},
    {WX_VERTEX_ARRAY, "bindVertexArrayOES", WM_CONTEXT, 0, "bindVertexArray", "o"},
    {WX_DRAW, "drawBuffersWEBGL", WM_CONTEXT, 0, "drawBuffers", "v"},
    {WX_INDEXED, "enableiOES", WM_INDEXED, WD_ENABLE, NULL, "ii"},
    {WX_INDEXED, "disableiOES", WM_INDEXED, WD_DISABLE, NULL, "ii"},
    {WX_INDEXED, "blendEquationiOES", WM_INDEXED, WD_EQUATION, NULL, "ii"},
    {WX_INDEXED, "blendEquationSeparateiOES", WM_INDEXED, WD_EQUATIONS, NULL, "iii"},
    {WX_INDEXED, "blendFunciOES", WM_INDEXED, WD_FUNCTION, NULL, "iii"},
    {WX_INDEXED, "blendFuncSeparateiOES", WM_INDEXED, WD_FUNCTIONS, NULL, "iiiii"},
    {WX_INDEXED, "colorMaskiOES", WM_INDEXED, WD_MASK, NULL, "ibbbb"},
    {WX_MULTI, "multiDrawArraysWEBGL", WM_MULTI, WA_ARRAYS, NULL, "ililii"},
    {WX_MULTI, "multiDrawElementsWEBGL", WM_MULTI, WA_ELEMENTS, NULL, "iliilii"},
    {WX_MULTI, "multiDrawArraysInstancedWEBGL", WM_MULTI, WA_INSTANCED, NULL,
     "ilililii"},
    {WX_MULTI, "multiDrawElementsInstancedWEBGL", WM_MULTI, WA_INDEXED, NULL,
     "iliililii"},
    {WX_MULTIVIEW, "framebufferTextureMultiviewOVR", WM_VIEWS, 0, NULL, "iioiii"},
    {WX_SHADERS, "getTranslatedShaderSource", WM_SHADER, 0, NULL, "o"},
    {WX_ASTC, "getSupportedProfiles", WM_PROFILES, 0, NULL, ""}};

static ZxValue webgl_context_method(ZxRuntime *r, ZxValue fn, const char *name,
                                    ZxValue call) {
  ZxValue bound[] = {zx_void(), call};
  for (size_t i = 0; i < sizeof webgl_attributes_ops / sizeof *webgl_attributes_ops;
       i++) {
    if (!strcmp(webgl_attributes_ops[i].name, name)) {
      bound[0] = zx_number(i);
      return webgl_attribute_call(r, fn, bound, 2);
    }
  }
  for (size_t i = 0; i < sizeof webgl_operations / sizeof *webgl_operations; i++) {
    if (!strcmp(webgl_operations[i].name, name)) {
      bound[0] = zx_number(i);
      return webgl_object_call(r, fn, bound, 2);
    }
  }
  bound[0] = zx_number(WI_DRAW);
  return webgl_image_call(r, fn, bound, 2);
}

static void webgl_indexed(int op, const GLuint *a) {
  switch (op) {
  case WD_ENABLE:
    dom_gl.Enablei(a[0], a[1]);
    break;
  case WD_DISABLE:
    dom_gl.Disablei(a[0], a[1]);
    break;
  case WD_EQUATION:
    dom_gl.BlendEquationi(a[0], a[1]);
    break;
  case WD_EQUATIONS:
    dom_gl.BlendEquationSeparatei(a[0], a[1], a[2]);
    break;
  case WD_FUNCTION:
    dom_gl.BlendFunci(a[0], a[1], a[2]);
    break;
  case WD_FUNCTIONS:
    dom_gl.BlendFuncSeparatei(a[0], a[1], a[2], a[3], a[4]);
    break;
  case WD_MASK:
    dom_gl.ColorMaski(a[0], a[1], a[2], a[3], a[4]);
    break;
  }
}

/* Every list has to hold the draws after its offset before the first one runs. */
static void webgl_multi_draw(WebGLDevice *d, int op, GLenum mode, GLenum type,
                             GLint draws, const GLint *lists[3], const size_t *room,
                             int count) {
  if (draws < 0) {
    webgl_error(d, GL_INVALID_VALUE);
    return;
  }
  for (int i = 0; i < count; i++) {
    if ((size_t)draws > room[i]) {
      webgl_error(d, GL_INVALID_OPERATION);
      return;
    }
  }
  GLint program = 0;
  dom_gl.GetIntegerv(GL_CURRENT_PROGRAM, &program);
  if (draws && !program) {
    webgl_error(d, GL_INVALID_OPERATION);
    return;
  }
  for (GLint i = 0; i < draws; i++) {
    GLuint first = lists[0][i], second = lists[1][i],
           third = count > 2 ? lists[2][i] : 0;
    if (op == WA_ARRAYS || op == WA_INSTANCED) {
      webgl_draw(d, op, (GLuint[]){mode, first, second, third});
    } else {
      webgl_draw(d, op, (GLuint[]){mode, first, type, second, third});
    }
  }
}

static ZxValue webgl_extension_call(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                    size_t count) {
  (void)count;
  ZxValue state = args[0].heap->items[0];
  int i = args[0].heap->items[1].number, op = webgl_extension_ops[i].op;
  int extension = webgl_extension_ops[i].extension, call = webgl_extension_ops[i].call;
  const char *sig = webgl_extension_ops[i].signature;
  Canvas *c = zx_userdata_data(state.heap->items[0], &canvas_class);
  WebGLDevice *d = c->gl;
  ZxValue *given = args[1].heap->items;
  if (d->lost) {
    return zx_void();
  }
  webgl_extension_receiver(r, state, extension, given[0]);
  need_arguments(r, webgl_extensions[extension].name, webgl_extension_ops[i].name,
                 args[1].heap->length - 1, strlen(sig));
  if (call == WM_CONTEXT) {
    ZxValue forward = zx_array(r, given, args[1].heap->length);
    ZxRoots roots = {r->roots, &forward, 1};
    r->roots = &roots;
    forward.heap->items[0] = c->context;
    ZxValue result =
        webgl_context_method(r, fn, webgl_extension_ops[i].method, forward);
    r->roots = roots.parent;
    return result;
  }
  if (call == WM_PROFILES) {
    ZxValue names[] = {zx_utf8(r, "ldr"), zx_void()};
    ZxRoots roots = {r->roots, names, 2};
    r->roots = &roots;
    int hdr = strstr(d->extensions, "GL_KHR_texture_compression_astc_hdr") != NULL;
    if (hdr) {
      names[1] = zx_utf8(r, "hdr");
    }
    ZxValue result = zx_array(r, names, 1 + hdr);
    r->roots = roots.parent;
    return result;
  }
  GLuint a[9] = {0};
  const GLint *lists[3] = {0};
  size_t room[3] = {0};
  int listed = 0;
  WebGLObject *object = NULL;
  for (int k = 0; sig[k]; k++) {
    ZxValue v = given[k + 1];
    if (sig[k] == 'b') {
      a[k] = !!zx_truth(v);
    } else if (sig[k] == 'o') {
      object = webgl_find(state, call == WM_SHADER ? WG_SHADER : WG_TEXTURE, 0, v);
      if (!object && (v.type != ZX_NULL || call == WM_SHADER)) {
        webgl_error(d, GL_INVALID_OPERATION);
        return call == WM_SHADER ? zx_null() : zx_void();
      }
    } else if (sig[k] == 'i') {
      a[k] = webidl_uint32(r, v);
    }
  }
  /* Reading a list can move no earlier one: conversions of numbers are done. */
  for (int k = 0; sig[k]; k++) {
    if (sig[k] == 'l') {
      ZxValue list = given[k + 1];
      if (list.type == ZX_ARRAY) {
        ZxValue init[] = {zx_number(ZX_TA_I32), zx_number(ZX_TA_NEW), list};
        given[k + 1] = zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMERIC_ARRAY), init, 3);
      }
    }
  }
  for (int k = 0; sig[k]; k++) {
    if (sig[k] == 'l') {
      size_t length = 0;
      const GLint *data = webgl_sequence(r, given[k + 1], ZX_TA_I32, &length);
      room[listed] = a[k + 1] < length ? length - a[k + 1] : 0;
      lists[listed++] = data ? data + (a[k + 1] < length ? a[k + 1] : 0) : NULL;
    }
  }
  WebGLBinding old;
  if (!webgl_bind(d, &old)) {
    return zx_void();
  }
  char *source = NULL;
  switch (call) {
  case WM_INDEXED:
    if ((op == WD_ENABLE || op == WD_DISABLE) && a[0] != GL_BLEND) {
      webgl_error(d, GL_INVALID_ENUM);
    } else {
      webgl_indexed(op, a);
    }
    break;
  case WM_MULTI:
    /* The element calls have the type after their first list. */
    webgl_multi_draw(d, op, a[0], a[3], a[strlen(sig) - 1], lists, room, listed);
    if (d->dirty) {
      canvas_changed(r, c, zx_void());
    }
    break;
  case WM_VIEWS:
    dom_gl.FramebufferTextureMultiviewOVR(a[0], a[1], object ? object->id : 0, a[3],
                                          a[4], a[5]);
    break;
  case WM_SHADER: {
    GLint compiled = 0, length = 0;
    dom_gl.GetShaderiv(object->id, GL_COMPILE_STATUS, &compiled);
    dom_gl.GetShaderiv(object->id, GL_SHADER_SOURCE_LENGTH, &length);
    if (compiled && length > 0 && (source = calloc(length, 1))) {
      dom_gl.GetShaderSource(object->id, length, NULL, source);
    }
    break;
  }
  }
  webgl_unbind(d, old);
  if (call == WM_SHADER) {
    ZxValue text = zx_utf8(r, source ? source : "");
    free(source);
    return text;
  }
  return zx_void();
}

/* Each extension has one object per context. Its constants and methods are on
 * a prototype of its own. */
static ZxValue webgl_extension(ZxRuntime *r, WebGLDevice *d, ZxValue state,
                               ZxValue key) {
  char name[64];
  member_name(zx_text(r, key), name);
  int extension = 0;
  while (extension < WX_COUNT && strcasecmp(webgl_extensions[extension].name, name)) {
    extension++;
  }
  if (extension == WX_COUNT || !webgl_supports(d, extension)) {
    return zx_null();
  }
  d->enabled |= (uint64_t)1 << extension;
  if (state.heap->items[2].type == ZX_VOID) {
    ZxValue none[WX_COUNT];
    for (int i = 0; i < WX_COUNT; i++) {
      none[i] = zx_void();
    }
    state.heap->items[2] = zx_array(r, none, WX_COUNT);
  }
  ZxValue made = state.heap->items[2];
  if (made.heap->items[extension].type != ZX_VOID) {
    return made.heap->items[extension];
  }
  ZxValue roots[3] = {zx_object(r, NULL, NULL, 0), zx_void(), zx_void()};
  ZxRoots scope = {r->roots, roots, 3};
  r->roots = &scope;
  ZxValue proto = roots[0];
  const char *at = webgl_extensions[extension].constants;
  char constant[64];
  GLenum value;
  roots[1] = property_of(r, zx_void(), 0, 1);
  put(r, roots[1], "configurable", zx_boolean(0));
  while (webgl_constant(&at, constant, &value)) {
    put(r, roots[1], "value", zx_number(value));
    define_with(r, proto, zx_utf8(r, constant), roots[1]);
  }
  for (size_t i = 0; i < sizeof webgl_extension_ops / sizeof *webgl_extension_ops;
       i++) {
    if (webgl_extension_ops[i].extension == extension) {
      const char *method = webgl_extension_ops[i].name;
      ZxValue bound[] = {state, zx_number(i)};
      roots[2] = zx_array(r, bound, 2);
      put(r, proto, method,
          receiver_function(r, webgl_extension_call, roots[2], method,
                            strlen(webgl_extension_ops[i].signature)));
    }
  }
  if (extension == WX_LOSE) {
    put(r, proto, "loseContext",
        receiver_function(r, webgl_lose, state, "loseContext", 0));
    put(r, proto, "restoreContext",
        receiver_function(r, webgl_restore, state, "restoreContext", 0));
  }
  ZxValue ext = zx_object(r, NULL, NULL, 0);
  made.heap->items[extension] = ext;
  link_parent(r, ext, proto);
  r->roots = scope.parent;
  return ext;
}
