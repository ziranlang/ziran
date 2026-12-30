#include "dom_webgl_extensions.h"

/* A GLES name is only unique within one context and one object namespace.
 * The private context array traces each live wrapper. Deletion removes that
 * exact wrapper before a recycled driver name can be observed. */
typedef struct {
  ZxValue object;
  ZxValue owner;
  GLint location;
  int stale_log;
  int kind;
  GLuint id;
  GLenum target;
  GLsync sync;
} WebGLObject;

static void webgl_mark_object(void *data, void (*mark)(ZxValue)) {
  mark(((WebGLObject *)data)->object);
  mark(((WebGLObject *)data)->owner);
}

static const ZxClass webgl_handle = {"WebGL resource", free, webgl_mark_object};

static WebGLObject *webgl_find(ZxValue state, int kind, GLuint id, ZxValue object) {
  for (size_t i = 2; i < state.heap->length; i++) {
    WebGLObject *o = zx_userdata_data(state.heap->items[i], &webgl_handle);
    if (o && o->kind == kind && (id ? o->id == id : zx_same_value(o->object, object))) {
      return o;
    }
  }
  return NULL;
}

static void webgl_invalidate_locations(ZxValue state, WebGLObject *program) {
  for (size_t i = state.heap->length; i > 2; i--) {
    WebGLObject *loc = zx_userdata_data(state.heap->items[i - 1], &webgl_handle);
    if (loc && loc->kind == WG_LOCATION && zx_same_value(loc->owner, program->object)) {
      remove_index(state, i - 1);
    }
  }
}

static ZxValue webgl_lookup(ZxValue state, int kind, GLuint id) {
  WebGLObject *o = id ? webgl_find(state, kind, id, zx_void()) : NULL;
  return o ? o->object : zx_null();
}

static int webgl_binding_kind(GLenum key, int second) {
  switch (key) {
  case GL_ARRAY_BUFFER_BINDING:
  case GL_ELEMENT_ARRAY_BUFFER_BINDING:
    return WG_BUFFER;
  case GL_FRAMEBUFFER_BINDING:
    return WG_FRAMEBUFFER;
  case GL_RENDERBUFFER_BINDING:
    return WG_RENDERBUFFER;
  case GL_TEXTURE_BINDING_2D:
  case GL_TEXTURE_BINDING_CUBE_MAP:
    return WG_TEXTURE;
  case GL_CURRENT_PROGRAM:
    return WG_PROGRAM;
  }
  if (second) {
    switch (key) {
    case GL_COPY_READ_BUFFER_BINDING:
    case GL_COPY_WRITE_BUFFER_BINDING:
    case GL_PIXEL_PACK_BUFFER_BINDING:
    case GL_PIXEL_UNPACK_BUFFER_BINDING:
    case GL_TRANSFORM_FEEDBACK_BUFFER_BINDING:
    case GL_UNIFORM_BUFFER_BINDING:
      return WG_BUFFER;
    case GL_READ_FRAMEBUFFER_BINDING:
      return WG_FRAMEBUFFER;
    case GL_TEXTURE_BINDING_3D:
    case GL_TEXTURE_BINDING_2D_ARRAY:
      return WG_TEXTURE;
    case GL_VERTEX_ARRAY_BINDING:
      return WG_VERTEX_ARRAY;
    case GL_TRANSFORM_FEEDBACK_BINDING:
      return WG_FEEDBACK;
    case GL_SAMPLER_BINDING:
      return WG_SAMPLER;
    }
  }
  return -1;
}

static ZxValue webgl_binding(WebGLDevice *d, ZxValue state, GLenum key, int kind) {
  WebGLBinding old;
  GLint id = 0;
  if (webgl_bind(d, &old)) {
    dom_gl.GetIntegerv(key, &id);
    webgl_unbind(d, old);
  }
  return webgl_lookup(state, kind, id);
}

static GLenum webgl_buffer_binding(GLenum target, int second) {
  if (target == GL_ARRAY_BUFFER) {
    return GL_ARRAY_BUFFER_BINDING;
  }
  if (target == GL_ELEMENT_ARRAY_BUFFER) {
    return GL_ELEMENT_ARRAY_BUFFER_BINDING;
  }
  if (second) {
    switch (target) {
    case GL_COPY_READ_BUFFER:
    case GL_COPY_WRITE_BUFFER:
      return target;
    case GL_PIXEL_PACK_BUFFER:
      return GL_PIXEL_PACK_BUFFER_BINDING;
    case GL_PIXEL_UNPACK_BUFFER:
      return GL_PIXEL_UNPACK_BUFFER_BINDING;
    case GL_UNIFORM_BUFFER:
      return GL_UNIFORM_BUFFER_BINDING;
    case GL_TRANSFORM_FEEDBACK_BUFFER:
      return GL_TRANSFORM_FEEDBACK_BUFFER_BINDING;
    }
  }
  return 0;
}

enum {
  WG_CREATE,
  WG_DELETE,
  WG_IS,
  WG_BIND,
  WG_BEGIN,
  WG_END,
  WG_CURRENT,
  WG_QUERY_INFO,
  WG_SYNC_INFO,
  WG_WAIT,
  WG_CLIENT_WAIT,
  WG_BASE,
  WG_RANGE,
  WG_INDEXED,
  WG_DATA,
  WG_SUB_DATA,
  WG_BUFFER_INFO,
  WG_COPY,
  WG_READ
};

static const struct {
  const char *name;
  int op, kind;
  const char *signature;
} webgl_operations[] = {

#define WEBGL_LIFETIME(name, kind)                                                     \
  {"create" #name, WG_CREATE, kind, ""}, {"delete" #name, WG_DELETE, kind, "o"},       \
      {"is" #name, WG_IS, kind, "o"}
#define WEBGL_BOUND(name, kind)                                                        \
  WEBGL_LIFETIME(name, kind), {"bind" #name, WG_BIND, kind, "io"}
    WEBGL_BOUND(Buffer, WG_BUFFER),
    WEBGL_BOUND(Texture, WG_TEXTURE),
    WEBGL_BOUND(Framebuffer, WG_FRAMEBUFFER),
    WEBGL_BOUND(Renderbuffer, WG_RENDERBUFFER),
    WEBGL_LIFETIME(Program, WG_PROGRAM),
    {"createShader", WG_CREATE, WG_SHADER, "i"},
    {"deleteShader", WG_DELETE, WG_SHADER, "o"},
    {"isShader", WG_IS, WG_SHADER, "o"},
    WEBGL_LIFETIME(VertexArray, WG_VERTEX_ARRAY),
    {"bindVertexArray", WG_BIND, WG_VERTEX_ARRAY, "o"},
    WEBGL_BOUND(TransformFeedback, WG_FEEDBACK),
    WEBGL_BOUND(Sampler, WG_SAMPLER),
    WEBGL_LIFETIME(Query, WG_QUERY),
    {"beginQuery", WG_BEGIN, WG_QUERY, "io"},
    {"endQuery", WG_END, WG_QUERY, "i"},
    {"getQuery", WG_CURRENT, WG_QUERY, "ii"},
    {"getQueryParameter", WG_QUERY_INFO, WG_QUERY, "oi"},
    {"fenceSync", WG_CREATE, WG_SYNC, "ii"},
    {"deleteSync", WG_DELETE, WG_SYNC, "o"},
    {"isSync", WG_IS, WG_SYNC, "o"},
    {"getSyncParameter", WG_SYNC_INFO, WG_SYNC, "oi"},
    {"waitSync", WG_WAIT, WG_SYNC, "oin"},
    {"clientWaitSync", WG_CLIENT_WAIT, WG_SYNC, "oin"},
    {"bindBufferBase", WG_BASE, WG_BUFFER, "iio"},
    {"bindBufferRange", WG_RANGE, WG_BUFFER, "iionn"},
    {"getIndexedParameter", WG_INDEXED, WG_BUFFER, "ii"},
    {"bufferData", WG_DATA, WG_BUFFER, "ivi"},
    {"bufferSubData", WG_SUB_DATA, WG_BUFFER, "inv"},
    {"getBufferParameter", WG_BUFFER_INFO, WG_BUFFER, "ii"},
    {"copyBufferSubData", WG_COPY, WG_BUFFER, "iinnn"},
    {"getBufferSubData", WG_READ, WG_BUFFER, "inv"}
#undef WEBGL_BOUND
#undef WEBGL_LIFETIME
};

/* Run with the GLES context current. No JS calls or allocations here. */
static int webgl_lifetime(WebGLObject *o, int op, GLenum target, GLuint flags) {
  GLuint *id = &o->id;
  switch (o->kind) {
#define WEBGL_NAMES(kind, name, plural)                                                \
  case kind:                                                                           \
    if (op == WG_CREATE) {                                                             \
      dom_gl.Gen##plural(1, id);                                                       \
    } else if (op == WG_DELETE) {                                                      \
      dom_gl.Delete##plural(1, id);                                                    \
    } else {                                                                           \
      return dom_gl.Is##name(*id);                                                     \
    }                                                                                  \
    break
    WEBGL_NAMES(WG_BUFFER, Buffer, Buffers);
    WEBGL_NAMES(WG_TEXTURE, Texture, Textures);
    WEBGL_NAMES(WG_FRAMEBUFFER, Framebuffer, Framebuffers);
    WEBGL_NAMES(WG_RENDERBUFFER, Renderbuffer, Renderbuffers);
    WEBGL_NAMES(WG_VERTEX_ARRAY, VertexArray, VertexArrays);
    WEBGL_NAMES(WG_FEEDBACK, TransformFeedback, TransformFeedbacks);
    WEBGL_NAMES(WG_SAMPLER, Sampler, Samplers);
    WEBGL_NAMES(WG_QUERY, Query, Queries);
#undef WEBGL_NAMES
  case WG_SHADER:
    if (op == WG_CREATE) {
      *id = dom_gl.CreateShader(target);
    } else if (op == WG_DELETE) {
      dom_gl.DeleteShader(*id);
    } else {
      return dom_gl.IsShader(*id);
    }
    break;
  case WG_PROGRAM:
    if (op == WG_CREATE) {
      *id = dom_gl.CreateProgram();
    } else if (op == WG_DELETE) {
      dom_gl.DeleteProgram(*id);
    } else {
      return dom_gl.IsProgram(*id);
    }
    break;
  case WG_SYNC:
    if (op == WG_CREATE) {
      o->sync = dom_gl.FenceSync(target, flags);
    } else if (op == WG_DELETE) {
      dom_gl.DeleteSync(o->sync);
    } else {
      return dom_gl.IsSync(o->sync);
    }
    break;
  }
  return 0;
}

static ZxValue webgl_wrap(ZxRuntime *r, ZxValue state, WebGLObject made) {
  ZxValue realm = state.heap->items[1];
  ZxValue type = webgl_object_type(r, realm, made.kind);
  ZxValue proto = field(r, type, "prototype");
  WebGLObject *o = malloc(sizeof *o);
  if (!o) {
    zx_error("out of memory");
  }
  *o = made;
  ZxValue handle = zx_userdata(r, &webgl_handle, o, zx_void());
  ZxRoots roots = {r->roots, &handle, 1};
  r->roots = &roots;
  push(r, state, handle);
  o->object = zx_object(r, NULL, NULL, 0);
  link_parent(r, o->object, proto);
  r->roots = roots.parent;
  return o->object;
}

static int webgl_target(WebGLDevice *d, int kind, GLenum target) {
  switch (kind) {
  case WG_BUFFER:
    return webgl_buffer_binding(target, d->second) != 0;
  case WG_FRAMEBUFFER:
    return target == GL_FRAMEBUFFER || (d->second && (target == GL_READ_FRAMEBUFFER ||
                                                      target == GL_DRAW_FRAMEBUFFER));
  case WG_TEXTURE:
    return target == GL_TEXTURE_2D || target == GL_TEXTURE_CUBE_MAP ||
           (d->second && (target == GL_TEXTURE_3D || target == GL_TEXTURE_2D_ARRAY));
  case WG_RENDERBUFFER:
    return target == GL_RENDERBUFFER;
  case WG_FEEDBACK:
    return target == GL_TRANSFORM_FEEDBACK;
  case WG_QUERY:
    return target == GL_ANY_SAMPLES_PASSED ||
           target == GL_ANY_SAMPLES_PASSED_CONSERVATIVE ||
           target == GL_TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN;
  default:
    return 1;
  }
}

static void webgl_bind_object(WebGLDevice *d, WebGLObject *o, int kind, int op,
                              const int64_t *a) {
  GLenum target = a[0];
  GLuint id = o ? o->id : 0;
  if (!webgl_target(d, kind, target) ||
      ((op == WG_BASE || op == WG_RANGE) && target != GL_UNIFORM_BUFFER &&
       target != GL_TRANSFORM_FEEDBACK_BUFFER)) {
    webgl_error(d, GL_INVALID_ENUM);
    return;
  }
  if (o && o->target &&
      ((kind == WG_TEXTURE && target != o->target) ||
       (kind == WG_BUFFER && target != GL_COPY_READ_BUFFER &&
        target != GL_COPY_WRITE_BUFFER &&
        (target == GL_ELEMENT_ARRAY_BUFFER) !=
            (o->target == GL_ELEMENT_ARRAY_BUFFER)))) {
    webgl_error(d, GL_INVALID_OPERATION);
    return;
  }
  switch (kind) {
  case WG_BUFFER:
    if (op == WG_BASE) {
      dom_gl.BindBufferBase(target, a[1], id);
    } else if (op == WG_RANGE) {
      dom_gl.BindBufferRange(target, a[1], id, a[3], a[4]);
    } else {
      dom_gl.BindBuffer(target, id);
    }
    break;
  case WG_TEXTURE:
    dom_gl.BindTexture(target, id);
    break;
  case WG_FRAMEBUFFER:
    dom_gl.BindFramebuffer(target, id);
    break;
  case WG_RENDERBUFFER:
    dom_gl.BindRenderbuffer(target, id);
    break;
  case WG_VERTEX_ARRAY:
    dom_gl.BindVertexArray(id);
    break;
  case WG_FEEDBACK:
    dom_gl.BindTransformFeedback(target, id);
    break;
  case WG_SAMPLER:
    dom_gl.BindSampler(target, id);
    break;
  case WG_QUERY:
    dom_gl.BeginQuery(target, id);
    break;
  }
  GLenum error = dom_gl.GetError();
  if (error) {
    webgl_error(d, error);
  } else if (o && !o->target) {
    o->target = target;
  }
}

#include "dom_webgl_buffers.h"

static ZxValue webgl_object_call(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  (void)fn;
  (void)count;
  int slot = args[0].number, second = slot < 0, i = second ? -1 - slot : slot;
  const char *sig = webgl_operations[i].signature;
  int op = webgl_operations[i].op, kind = webgl_operations[i].kind;
  ZxValue *call = args[1].heap->items;
  ZxValue state = webidl_state(r, call[0], second ? HOST_WEBGL2_KEY : HOST_WEBGL_KEY);
  Canvas *c = zx_userdata_data(state.heap->items[0], &canvas_class);
  WebGLDevice *d = c->gl;
  size_t n = args[1].heap->length - 1;
  need_arguments(r, second ? "WebGL2RenderingContext" : "WebGLRenderingContext",
                 webgl_operations[i].name, n, strlen(sig));
  int64_t a[5] = {0};
  ZxValue object = zx_null();
  for (size_t k = 0; sig[k]; k++) {
    ZxValue v = call[k + 1];
    if (sig[k] == 'o') {
      object = v;
    }
    if (sig[k] == 'i') {
      a[k] = webidl_uint32(r, v);
    }
    if (sig[k] == 'n') {
      double x = webidl_number(r, v).number;
      if (!isfinite(x)) {
        x = 0;
      }
      if (x < INT32_MIN || x > INT32_MAX) {
        webgl_error(d, GL_INVALID_VALUE);
        return zx_void();
      }
      a[k] = (int64_t)x;
    }
  }
  if (op >= WG_DATA) {
    return webgl_buffer_call(r, d, op, a, call + 1, n);
  }
  WebGLObject *o = object.type == ZX_NULL || object.type == ZX_VOID
                       ? NULL
                       : webgl_find(state, kind, 0, object);
  if (!o && (op == WG_IS || op == WG_DELETE)) {
    return op == WG_IS ? zx_boolean(0) : zx_void();
  }
  if (!o && ((object.type != ZX_NULL && object.type != ZX_VOID) || op == WG_BEGIN ||
             op == WG_QUERY_INFO || op == WG_SYNC_INFO || op == WG_WAIT ||
             op == WG_CLIENT_WAIT)) {
    webgl_error(d, GL_INVALID_OPERATION);
    return zx_void();
  }
  WebGLBinding old;
  if (!webgl_bind(d, &old)) {
    return op == WG_IS ? zx_boolean(0) : zx_null();
  }
  WebGLObject made = {.kind = kind};
  ZxValue result = zx_void();
  GLint value = 0;
  switch (op) {
  case WG_CREATE:
    if (kind == WG_SHADER && a[0] != GL_VERTEX_SHADER && a[0] != GL_FRAGMENT_SHADER) {
      webgl_error(d, GL_INVALID_ENUM);
    } else {
      webgl_lifetime(&made, op, a[0], a[1]);
    }
    break;
  case WG_DELETE:
  case WG_IS:
    result = zx_boolean(webgl_lifetime(o, op, 0, 0));
    break;
  case WG_BIND:
  case WG_BEGIN:
  case WG_BASE:
  case WG_RANGE:
    webgl_bind_object(d, o, kind, op, a);
    break;
  case WG_INDEXED: {
    GLint64 indexed = 0;
    switch (a[0]) {
    case GL_UNIFORM_BUFFER_BINDING:
    case GL_TRANSFORM_FEEDBACK_BUFFER_BINDING:
    case GL_UNIFORM_BUFFER_START:
    case GL_UNIFORM_BUFFER_SIZE:
    case GL_TRANSFORM_FEEDBACK_BUFFER_START:
    case GL_TRANSFORM_FEEDBACK_BUFFER_SIZE:
      dom_gl.GetInteger64i_v(a[0], a[1], &indexed);
      result = a[0] == GL_UNIFORM_BUFFER_BINDING ||
                       a[0] == GL_TRANSFORM_FEEDBACK_BUFFER_BINDING
                   ? webgl_lookup(state, WG_BUFFER, indexed)
                   : zx_number(indexed);
      break;
    default:
      webgl_error(d, GL_INVALID_ENUM);
      result = zx_null();
    }
    break;
  }
  case WG_END:
  case WG_CURRENT:
    if (!webgl_target(d, WG_QUERY, a[0]) ||
        (op == WG_CURRENT && a[1] != GL_CURRENT_QUERY)) {
      webgl_error(d, GL_INVALID_ENUM);
    } else if (op == WG_END) {
      dom_gl.EndQuery(a[0]);
    } else {
      dom_gl.GetQueryiv(a[0], a[1], &value);
    }
    if (op == WG_CURRENT) {
      result = webgl_lookup(state, WG_QUERY, value);
    }
    break;
  case WG_QUERY_INFO: {
    GLuint query = 0;
    if (a[1] != GL_QUERY_RESULT_AVAILABLE && a[1] != GL_QUERY_RESULT) {
      webgl_error(d, GL_INVALID_ENUM);
      result = zx_null();
    } else {
      dom_gl.GetQueryObjectuiv(o->id, a[1], &query);
      result = a[1] == GL_QUERY_RESULT_AVAILABLE ||
                       o->target != GL_TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN
                   ? zx_boolean(query)
                   : zx_number(query);
    }
    break;
  }
  case WG_SYNC_INFO:
    if (a[1] != GL_OBJECT_TYPE && a[1] != GL_SYNC_CONDITION && a[1] != GL_SYNC_STATUS &&
        a[1] != GL_SYNC_FLAGS) {
      webgl_error(d, GL_INVALID_ENUM);
      result = zx_null();
    } else {
      dom_gl.GetSynciv(o->sync, a[1], 1, NULL, &value);
      result = zx_number(value);
    }
    break;
  case WG_WAIT:
    if (a[1] || a[2] != -1) {
      webgl_error(d, GL_INVALID_VALUE);
    } else {
      dom_gl.WaitSync(o->sync, 0, GL_TIMEOUT_IGNORED);
    }
    break;
  case WG_CLIENT_WAIT:
    if ((a[1] & ~GL_SYNC_FLUSH_COMMANDS_BIT) || a[2]) {
      webgl_error(d, GL_INVALID_VALUE);
      result = zx_number(GL_WAIT_FAILED);
    } else {
      result = zx_number(dom_gl.ClientWaitSync(o->sync, a[1], 0));
    }
    break;
  }
  GLenum error = dom_gl.GetError();
  if (error) {
    webgl_error(d, error);
  }
  webgl_unbind(d, old);
  if (op == WG_CREATE) {
    return made.id || made.sync ? webgl_wrap(r, state, made) : zx_null();
  }
  if (op == WG_DELETE) {
    if (!error) {
      if (kind == WG_PROGRAM) {
        webgl_invalidate_locations(state, o);
      }
      for (size_t k = 2; k < state.heap->length; k++) {
        if (zx_userdata_data(state.heap->items[k], &webgl_handle) == o) {
          remove_index(state, k);
          break;
        }
      }
    }
    return zx_void();
  }
  return result;
}

static void webgl_object_methods(ZxRuntime *r, ZxValue proto, int second) {
  for (size_t i = 0; i < sizeof webgl_operations / sizeof *webgl_operations; i++) {
    int op = webgl_operations[i].op;
    if (!second &&
        (webgl_operations[i].kind >= WG_VERTEX_ARRAY ||
         (op >= WG_BASE && op <= WG_INDEXED) || op == WG_COPY || op == WG_READ)) {
      continue;
    }
    const char *name = webgl_operations[i].name;
    int slot = second ? -1 - (int)i : (int)i;
    put(r, proto, name,
        receiver_function(r, webgl_object_call, zx_number(slot), name,
                          strlen(webgl_operations[i].signature)));
  }
}
