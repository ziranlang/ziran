/* DOM lifetime, Web IDL argument conversion and the WebGL restrictions on
 * GLES. Only validated enums and bounded destinations reach the driver. */
static void webgl_error(WebGLDevice *d, GLenum error) {
  if (!d->error) {
    d->error = error;
  }
}

static int webgl_flag(ZxRuntime *r, ZxValue dict, const char *key, int initial) {
  ZxValue value = webidl_object(dict) ? field(r, dict, key) : zx_void();
  return value.type == ZX_VOID ? initial : !!zx_truth(value);
}

enum {
  WG_BUFFER,
  WG_FRAMEBUFFER,
  WG_RENDERBUFFER,
  WG_TEXTURE,
  WG_SHADER,
  WG_PROGRAM,
  WG_VERTEX_ARRAY,
  WG_FEEDBACK,
  WG_SAMPLER,
  WG_QUERY,
  WG_SYNC,
  WG_ACTIVE_INFO,
  WG_LOCATION,
  WG_KINDS
};

static const char *const webgl_names[] = {"WebGLBuffer",
                                          "WebGLFramebuffer",
                                          "WebGLRenderbuffer",
                                          "WebGLTexture",
                                          "WebGLShader",
                                          "WebGLProgram",
                                          "WebGLVertexArrayObject",
                                          "WebGLTransformFeedback",
                                          "WebGLSampler",
                                          "WebGLQuery",
                                          "WebGLSync",
                                          "WebGLActiveInfo",
                                          "WebGLUniformLocation"};

enum {
  WINDOW_WEBGL = 5,
  WINDOW_WEBGL2,
  WINDOW_GL_PRECISION,
  WINDOW_GL_OBJECTS,
  WINDOW_CAPTURE_COUNT = WINDOW_GL_OBJECTS + WG_KINDS
};

static ZxValue webgl_object_type(ZxRuntime *r, ZxValue realm, int kind) {
  ZxValue *slot = realm.heap->items + WINDOW_GL_OBJECTS + kind;
  if (slot->type == ZX_VOID) {
    *slot = zx_native_closure(r, illegal_constructor, NULL, 0);
    give_prototype(r, *slot, zx_utf8(r, webgl_names[kind]));
  }
  return *slot;
}

static ZxValue webgl_interface(ZxRuntime *, ZxValue, int);

/* The realm's intrinsic prototype survives a script overwriting or deleting
 * the public constructor. Window proxies acquire a fresh cache on navigation. */
static ZxValue webgl_intrinsic(ZxRuntime *r, ZxValue accessor, int second) {
  ZxValue *slot = accessor.heap->items + WINDOW_WEBGL + second;
  if (slot->type == ZX_VOID) {
    *slot = webgl_interface(
        r, zx_utf8(r, second ? "WebGL2RenderingContext" : "WebGLRenderingContext"),
        second);
  }
  return *slot;
}

static ZxValue webgl_context(ZxRuntime *r, Canvas *c, ZxValue surface, int mode,
                             ZxValue dict) {
  if (c->mode) {
    return c->mode == mode ? c->context : zx_null();
  }
  if (dict.type != ZX_VOID && dict.type != ZX_NULL && !webidl_object(dict)) {
    dom_exception(r, "TypeError", "Expected WebGL context options");
  }
  WebGLOptions o;
  o.alpha = webgl_flag(r, dict, "alpha", 1);
  o.antialias = webgl_flag(r, dict, "antialias", 1);
  o.depth = webgl_flag(r, dict, "depth", 1);
  o.desynchronized = webgl_flag(r, dict, "desynchronized", 0);
  o.fail_caveat = webgl_flag(r, dict, "failIfMajorPerformanceCaveat", 0);
  o.power = "default";
  ZxValue power = webidl_object(dict) ? field(r, dict, "powerPreference") : zx_void();
  if (power.type != ZX_VOID) {
    char preference[64];
    member_name(zx_text(r, power), preference);
    if (!strcmp(preference, "low-power")) {
      o.power = "low-power";
    } else if (!strcmp(preference, "high-performance")) {
      o.power = "high-performance";
    } else if (strcmp(preference, "default")) {
      dom_exception(r, "TypeError", "Invalid WebGL power preference");
    }
  }
  o.premultiplied = webgl_flag(r, dict, "premultipliedAlpha", 1);
  o.preserve = webgl_flag(r, dict, "preserveDrawingBuffer", 0);
  o.stencil = webgl_flag(r, dict, "stencil", 0);
  o.xr = webgl_flag(r, dict, "xrCompatible", 0);
  int second = mode == CANVAS_WEBGL2;
  const char *name = second ? "WebGL2RenderingContext" : "WebGLRenderingContext";
  Node *doc = zx_userdata_data(c->document, &node_class);
  ZxValue type;
  if (doc && doc->window.type == ZX_USERDATA) {
    type = webgl_intrinsic(r, doc->window.heap->items[0], second);
  } else {
    ZxValue *slot =
        host_state(r).heap->items + (second ? HOST_WORKER_GL2 : HOST_WORKER_GL);
    if (slot->type == ZX_VOID) {
      *slot = webgl_interface(r, zx_utf8(r, name), second);
    }
    type = *slot;
  }
  ZxValue proto = field(r, type, "prototype");
  /* Options accessors can recursively initialize this canvas. */
  if (c->mode) {
    return c->mode == mode ? c->context : zx_null();
  }
  /* Retain the creating realm and the live object registry with the context. */
  ZxValue empty[WINDOW_CAPTURE_COUNT] = {0};
  ZxValue realm = doc && doc->window.type == ZX_USERDATA
                      ? doc->window.heap->items[0]
                      : zx_array(r, empty, WINDOW_CAPTURE_COUNT);
  ZxValue entries[] = {surface, realm, zx_void(), zx_void()};
  ZxValue state = zx_array(r, entries, 4);
  ZxRoots roots = {r->roots, &state, 1};
  r->roots = &roots;
  ZxValue value =
      webidl_instance(r, second ? HOST_WEBGL2_KEY : HOST_WEBGL_KEY, name, state, proto);
  r->roots = roots.parent;
  WebGLDevice *d = webgl_create(second ? 3 : 2, o, c->width, c->height);
  if (!d) {
    return zx_null();
  }
  c->gl = d;
  c->mode = mode;
  c->context = value;
  return value;
}

static ZxValue webgl_attributes(ZxRuntime *r, WebGLOptions o) {
  ZxValue a = zx_object(r, NULL, NULL, 0);
  ZxRoots roots = {r->roots, &a, 1};
  r->roots = &roots;
  put(r, a, "alpha", zx_boolean(o.alpha));
  put(r, a, "antialias", zx_boolean(o.antialias));
  put(r, a, "depth", zx_boolean(o.depth));
  put(r, a, "desynchronized", zx_boolean(o.desynchronized));
  put(r, a, "failIfMajorPerformanceCaveat", zx_boolean(o.fail_caveat));
  put(r, a, "powerPreference", zx_utf8(r, o.power));
  put(r, a, "premultipliedAlpha", zx_boolean(o.premultiplied));
  put(r, a, "preserveDrawingBuffer", zx_boolean(o.preserve));
  put(r, a, "stencil", zx_boolean(o.stencil));
  put(r, a, "xrCompatible", zx_boolean(o.xr));
  r->roots = roots.parent;
  return a;
}

/* GL has its origin at bottom left. Read only the intersection, leaving
 * skipped destination bytes intact. Account for padding between packed rows. */
static void webgl_pixels(WebGLDevice *d, const GLint *a, unsigned char *out,
                         size_t size) {
  if (d->second) {
    GLint pack = 0;
    dom_gl.GetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack);
    if (pack) {
      webgl_error(d, GL_INVALID_OPERATION);
      return;
    }
  }
  int64_t x = a[0], y = a[1], w = a[2], h = a[3];
  if (w < 0 || h < 0) {
    webgl_error(d, GL_INVALID_VALUE);
    return;
  }
  int integer = d->second && a[4] == GL_RGBA_INTEGER &&
                (a[5] == GL_INT || a[5] == GL_UNSIGNED_INT);
  if (!integer && (a[4] != GL_RGBA || a[5] != GL_UNSIGNED_BYTE)) {
    webgl_error(d, GL_INVALID_ENUM);
    return;
  }
  if (!w || !h) {
    return;
  }
  GLint align = 4, fb = 0;
  dom_gl.GetIntegerv(GL_PACK_ALIGNMENT, &align);
  dom_gl.GetIntegerv(d->second ? GL_READ_FRAMEBUFFER_BINDING : GL_FRAMEBUFFER_BINDING,
                     &fb);
  size_t bpp = integer ? 16 : 4, row = w * bpp,
         stride = (row + align - 1) & ~(size_t)(align - 1);
  if (row > size || (size_t)(h - 1) > (size - row) / stride) {
    webgl_error(d, GL_INVALID_OPERATION);
    return;
  }
  /* User framebuffers have their own dimensions. GLES clips their reads. */
  if (fb) {
    dom_gl.ReadPixels(x, y, w, h, a[4], a[5], out);
    return;
  }
  int64_t left = x < 0 ? 0 : x, bottom = y < 0 ? 0 : y, right = x + w, top = y + h;
  if (right > d->width) {
    right = d->width;
  }
  if (top > d->height) {
    top = d->height;
  }
  if (left >= right || bottom >= top) {
    return;
  }
  if (left == x && right == x + w) {
    dom_gl.ReadPixels(left, bottom, w, top - bottom, a[4], a[5],
                      out + stride * (bottom - y));
  } else {
    for (int64_t i = bottom; i < top; i++) {
      dom_gl.ReadPixels(left, i, right - left, 1, a[4], a[5],
                        out + stride * (i - y) + bpp * (left - x));
    }
  }
}

static int webgl_capability(GLenum key) {
  switch (key) {
  case GL_BLEND:
  case GL_CULL_FACE:
  case GL_DEPTH_TEST:
  case GL_DITHER:
  case GL_POLYGON_OFFSET_FILL:
  case GL_SAMPLE_ALPHA_TO_COVERAGE:
  case GL_SAMPLE_COVERAGE:
  case GL_SCISSOR_TEST:
  case GL_STENCIL_TEST:
    return 1;
  default:
    return 0;
  }
}

/* Query only fixed-size, explicitly typed properties. Variable length lists
 * require their own size query and cannot use these local arrays. */
#include "dom_webgl_objects.h"
#include "dom_webgl_programs.h"

static ZxValue webgl_parameter(ZxRuntime *r, WebGLDevice *d, GLenum key, int second,
                               ZxValue state) {
  int kind_id = webgl_binding_kind(key, second || (key == GL_VERTEX_ARRAY_BINDING &&
                                                   webgl_enabled(d, WX_VERTEX_ARRAY)));
  if (kind_id >= 0) {
    return webgl_binding(d, state, key, kind_id);
  }
  WebGLBinding old;
  if (!webgl_bind(d, &old)) {
    return zx_null();
  }
  if (key == GL_STENCIL_VALUE_MASK || key == GL_STENCIL_BACK_VALUE_MASK ||
      key == GL_STENCIL_WRITEMASK || key == GL_STENCIL_BACK_WRITEMASK) {
    webgl_unbind(d, old);
    int back = key == GL_STENCIL_BACK_VALUE_MASK || key == GL_STENCIL_BACK_WRITEMASK;
    return zx_number(key == GL_STENCIL_VALUE_MASK || key == GL_STENCIL_BACK_VALUE_MASK
                         ? d->stencil_value[back]
                         : d->stencil_write[back]);
  }
  if (key == GL_VENDOR || key == GL_RENDERER || key == GL_VERSION ||
      key == GL_SHADING_LANGUAGE_VERSION ||
      ((key == 0x9245 || key == 0x9246) && webgl_enabled(d, WX_RENDERER))) {
    const char *text = "WebKit";
    if (key == 0x9245 || key == 0x9246) {
      text = (const char *)dom_gl.GetString(key == 0x9245 ? GL_VENDOR : GL_RENDERER);
    } else if (key == GL_RENDERER) {
      text = "WebKit WebGL";
    } else if (key == GL_VERSION) {
      text = second ? "WebGL 2.0 (OpenGL ES 3.0 Chromium)"
                    : "WebGL 1.0 (OpenGL ES 2.0 Chromium)";
    } else if (key == GL_SHADING_LANGUAGE_VERSION) {
      text = second ? "WebGL GLSL ES 3.00 (OpenGL ES GLSL ES 3.0 Chromium)"
                    : "WebGL GLSL ES 1.0 (OpenGL ES GLSL ES 1.0 Chromium)";
    }
    webgl_unbind(d, old);
    return zx_utf8(r, text ? text : "");
  }
  if (key == GL_COMPRESSED_TEXTURE_FORMATS) {
    GLint formats[64];
    webgl_unbind(d, old);
    return zx_numeric_array(r, ZX_TA_U32, formats,
                            webgl_compressed_formats(d, formats, 64));
  }
  GLint integers[4] = {0};
  GLfloat floats[4] = {0};
  GLboolean flags[4] = {0};
  int n = 1, kind = 0;
  if (webgl_capability(key)) {
    flags[0] = dom_gl.IsEnabled(key);
  } else {
    switch (key) {
    case GL_COLOR_WRITEMASK:
      n = 4;
      break;
    case GL_TRANSFORM_FEEDBACK_ACTIVE:
    case GL_TRANSFORM_FEEDBACK_PAUSED:
      if (!second) {
        webgl_error(d, GL_INVALID_ENUM);
        webgl_unbind(d, old);
        return zx_null();
      }
      break;
    case GL_DEPTH_WRITEMASK:
    case GL_SAMPLE_COVERAGE_INVERT:
      break;
    case GL_VIEWPORT:
    case GL_SCISSOR_BOX:
      kind = ZX_TA_I32;
      n = 4;
      break;
    case GL_MAX_VIEWPORT_DIMS:
      kind = ZX_TA_I32;
      n = 2;
      break;
    case GL_COLOR_CLEAR_VALUE:
    case GL_BLEND_COLOR:
      kind = ZX_TA_F32;
      n = 4;
      break;
    case GL_DEPTH_RANGE:
    case GL_ALIASED_POINT_SIZE_RANGE:
    case GL_ALIASED_LINE_WIDTH_RANGE:
      kind = ZX_TA_F32;
      n = 2;
      break;
    case GL_DEPTH_CLEAR_VALUE:
    case GL_LINE_WIDTH:
    case GL_POLYGON_OFFSET_FACTOR:
    case GL_POLYGON_OFFSET_UNITS:
    case GL_SAMPLE_COVERAGE_VALUE:
      kind = ZX_TA_F32;
      break;
    case GL_FRAGMENT_SHADER_DERIVATIVE_HINT_OES:
    case GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT:
    case GL_MAX_VIEWS_OVR:
      if (key == GL_MAX_VIEWS_OVR ? !webgl_enabled(d, WX_MULTIVIEW)
          : key == GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
              ? !webgl_enabled(d, WX_ANISOTROPY)
              : !second && !webgl_enabled(d, WX_DERIVATIVES)) {
        webgl_error(d, GL_INVALID_ENUM);
        webgl_unbind(d, old);
        return zx_null();
      }
      kind = key == GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT ? ZX_TA_F32 : ZX_TA_I32;
      break;
    case GL_ACTIVE_TEXTURE:
    case GL_GENERATE_MIPMAP_HINT:
    case GL_STENCIL_FUNC:
    case GL_STENCIL_REF:
    case GL_STENCIL_BACK_FUNC:
    case GL_STENCIL_BACK_REF:
    case GL_STENCIL_FAIL:
    case GL_STENCIL_PASS_DEPTH_FAIL:
    case GL_STENCIL_PASS_DEPTH_PASS:
    case GL_STENCIL_BACK_FAIL:
    case GL_STENCIL_BACK_PASS_DEPTH_FAIL:
    case GL_STENCIL_BACK_PASS_DEPTH_PASS:
    case GL_STENCIL_CLEAR_VALUE:
    case GL_DEPTH_FUNC:
    case GL_CULL_FACE_MODE:
    case GL_FRONT_FACE:
    case GL_BLEND_EQUATION_RGB:
    case GL_BLEND_EQUATION_ALPHA:
    case GL_BLEND_DST_RGB:
    case GL_BLEND_SRC_RGB:
    case GL_BLEND_DST_ALPHA:
    case GL_BLEND_SRC_ALPHA:
    case GL_DEPTH_BITS:
    case GL_RED_BITS:
    case GL_GREEN_BITS:
    case GL_BLUE_BITS:
    case GL_ALPHA_BITS:
    case GL_STENCIL_BITS:
    case GL_SAMPLES:
    case GL_SAMPLE_BUFFERS:
    case GL_MAX_RENDERBUFFER_SIZE:
    case GL_MAX_TEXTURE_SIZE:
    case GL_MAX_TEXTURE_IMAGE_UNITS:
    case GL_MAX_VERTEX_ATTRIBS:
    case GL_MAX_CUBE_MAP_TEXTURE_SIZE:
    case GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS:
    case GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS:
    case GL_MAX_VERTEX_UNIFORM_VECTORS:
    case GL_MAX_FRAGMENT_UNIFORM_VECTORS:
    case GL_MAX_VARYING_VECTORS:
      kind = ZX_TA_I32;
      break;
    case GL_MAX_3D_TEXTURE_SIZE:
    case GL_MAX_ARRAY_TEXTURE_LAYERS:
    case GL_MAX_COMBINED_UNIFORM_BLOCKS:
    case GL_MAX_ELEMENTS_INDICES:
    case GL_MAX_ELEMENTS_VERTICES:
    case GL_MAX_FRAGMENT_INPUT_COMPONENTS:
    case GL_MAX_FRAGMENT_UNIFORM_BLOCKS:
    case GL_MAX_FRAGMENT_UNIFORM_COMPONENTS:
    case GL_MAX_PROGRAM_TEXEL_OFFSET:
    case GL_MAX_SAMPLES:
    case GL_MAX_TRANSFORM_FEEDBACK_INTERLEAVED_COMPONENTS:
    case GL_MAX_TRANSFORM_FEEDBACK_SEPARATE_ATTRIBS:
    case GL_MAX_TRANSFORM_FEEDBACK_SEPARATE_COMPONENTS:
    case GL_MAX_UNIFORM_BUFFER_BINDINGS:
    case GL_MAX_VARYING_COMPONENTS:
    case GL_MAX_VERTEX_OUTPUT_COMPONENTS:
    case GL_MAX_VERTEX_UNIFORM_BLOCKS:
    case GL_MAX_VERTEX_UNIFORM_COMPONENTS:
    case GL_MIN_PROGRAM_TEXEL_OFFSET:
    case GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT:
    case GL_READ_BUFFER:
    case GL_MAX_COLOR_ATTACHMENTS:
    case GL_MAX_DRAW_BUFFERS:
    case GL_DRAW_BUFFER0:
    case GL_DRAW_BUFFER0 + 1:
    case GL_DRAW_BUFFER0 + 2:
    case GL_DRAW_BUFFER0 + 3:
    case GL_DRAW_BUFFER0 + 4:
    case GL_DRAW_BUFFER0 + 5:
    case GL_DRAW_BUFFER0 + 6:
    case GL_DRAW_BUFFER0 + 7:
    case GL_DRAW_BUFFER0 + 8:
    case GL_DRAW_BUFFER0 + 9:
    case GL_DRAW_BUFFER0 + 10:
    case GL_DRAW_BUFFER0 + 11:
    case GL_DRAW_BUFFER0 + 12:
    case GL_DRAW_BUFFER0 + 13:
    case GL_DRAW_BUFFER0 + 14:
    case GL_DRAW_BUFFER0 + 15:
      if (!second && !(webgl_enabled(d, WX_DRAW) &&
                       (key == GL_MAX_COLOR_ATTACHMENTS || key == GL_MAX_DRAW_BUFFERS ||
                        (key >= GL_DRAW_BUFFER0 && key <= GL_DRAW_BUFFER0 + 15)))) {
        webgl_unbind(d, old);
        webgl_error(d, GL_INVALID_ENUM);
        return zx_null();
      }
      kind = ZX_TA_I32;
      /* The canvas has one buffer, which every draw buffer names. */
      if (key > GL_DRAW_BUFFER0 && key <= GL_DRAW_BUFFER0 + 15) {
        GLint buffers = 0, bound = 0;
        dom_gl.GetIntegerv(GL_MAX_DRAW_BUFFERS, &buffers);
        dom_gl.GetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &bound);
        if (key >= (GLenum)(GL_DRAW_BUFFER0 + buffers)) {
          webgl_unbind(d, old);
          webgl_error(d, GL_INVALID_ENUM);
          return zx_null();
        }
        if (!bound) {
          key = GL_DRAW_BUFFER0;
        }
      }
      break;
    case GL_PACK_ALIGNMENT:
    case GL_UNPACK_ALIGNMENT:
      kind = ZX_TA_I32;
      break;
    default:
      webgl_error(d, GL_INVALID_ENUM);
      webgl_unbind(d, old);
      return zx_null();
    }
    if (kind == ZX_TA_I32) {
      dom_gl.GetIntegerv(key, integers);
    } else if (kind == ZX_TA_F32) {
      dom_gl.GetFloatv(key, floats);
    } else {
      dom_gl.GetBooleanv(key, flags);
    }
  }
  webgl_unbind(d, old);
  if (key == GL_DEPTH_BITS && !d->options.depth) {
    return zx_number(0);
  }
  if (kind == ZX_TA_I32) {
    return n > 1 ? zx_numeric_array(r, kind, integers, n) : zx_number(integers[0]);
  }
  if (kind == ZX_TA_F32) {
    return n > 1 ? zx_numeric_array(r, kind, floats, n) : zx_number(floats[0]);
  }
  if (n == 1) {
    return zx_boolean(flags[0]);
  }
  ZxValue result[4];
  for (int i = 0; i < n; i++) {
    result[i] = zx_boolean(flags[i]);
  }
  return zx_array(r, result, n);
}

static ZxValue webgl_precision_type(ZxRuntime *, ZxValue *);

/* Precision is a property of the GLES implementation. Snapshot each query
 * before leaving the context and creating its immutable Web IDL object. */
static ZxValue webgl_precision(ZxRuntime *r, Canvas *c, GLenum shader, GLenum kind) {
  WebGLDevice *d = c->gl;
  if (d->lost) {
    return zx_null();
  }
  if ((shader != GL_VERTEX_SHADER && shader != GL_FRAGMENT_SHADER) ||
      kind < GL_LOW_FLOAT || kind > GL_HIGH_INT) {
    webgl_error(d, GL_INVALID_ENUM);
    return zx_null();
  }
  WebGLBinding old;
  if (!webgl_bind(d, &old)) {
    return zx_null();
  }
  GLint range[2] = {0}, precision = 0;
  dom_gl.GetShaderPrecisionFormat(shader, kind, range, &precision);
  webgl_unbind(d, old);
  if (d->lost) {
    return zx_null();
  }
  Node *doc = zx_userdata_data(c->document, &node_class);
  ZxValue *slot = doc && doc->window.type == ZX_USERDATA
                      ? doc->window.heap->items[0].heap->items + WINDOW_GL_PRECISION
                      : host_state(r).heap->items + HOST_WORKER_GL_PRECISION;
  ZxValue proto = field(r, webgl_precision_type(r, slot), "prototype");
  ZxValue values[] = {zx_number(range[0]), zx_number(range[1]), zx_number(precision)};
  ZxValue data = zx_array(r, values, 3);
  ZxRoots roots = {r->roots, &data, 1};
  r->roots = &roots;
  ZxValue result = webidl_instance(r, HOST_WEBGL_PRECISION_KEY,
                                   "WebGLShaderPrecisionFormat", data, proto);
  r->roots = roots.parent;
  return result;
}

enum {
  W_CANVAS,
  W_WIDTH,
  W_HEIGHT,
  W_COLOR_SPACE,
  W_UNPACK_SPACE,
  W_EXTENSIONS,
  W_EXTENSION,
  W_ATTRIBUTES,
  W_LOST,
  W_ERROR,
  W_PARAMETER,
  W_CLEAR_COLOR,
  W_CLEAR_DEPTH,
  W_CLEAR_STENCIL,
  W_CLEAR,
  W_SCISSOR,
  W_COLOR_MASK,
  W_VIEWPORT,
  W_ENABLE,
  W_DISABLE,
  W_ENABLED,
  W_READ,
  W_FLUSH,
  W_FINISH,
  W_DEPTH_MASK,
  W_DEPTH_FUNC,
  W_DEPTH_RANGE,
  W_FRONT_FACE,
  W_CULL_FACE,
  W_LINE_WIDTH,
  W_POLYGON_OFFSET,
  W_SAMPLE_COVERAGE,
  W_BLEND_COLOR,
  W_BLEND_EQUATION,
  W_BLEND_EQUATION_SEPARATE,
  W_BLEND_FUNC,
  W_BLEND_FUNC_SEPARATE,
  W_ACTIVE_TEXTURE,
  W_HINT,
  W_STENCIL_FUNC,
  W_STENCIL_FUNC_SEPARATE,
  W_STENCIL_MASK,
  W_STENCIL_MASK_SEPARATE,
  W_STENCIL_OP,
  W_STENCIL_OP_SEPARATE,
  W_PRECISION,
  W_SET_COLOR_SPACE,
  W_SET_UNPACK_SPACE
};

/* i is an IDL integer, f a float, b a boolean, v an ArrayBufferView. */
static const struct {
  const char *name, *signature;
} webgl_members[] = {[W_CANVAS] = {"canvas", NULL},
                     [W_WIDTH] = {"drawingBufferWidth", NULL},
                     [W_HEIGHT] = {"drawingBufferHeight", NULL},
                     [W_UNPACK_SPACE] = {"unpackColorSpace", NULL},
                     [W_EXTENSIONS] = {"getSupportedExtensions", ""},
                     [W_EXTENSION] = {"getExtension", "v"},
                     [W_COLOR_SPACE] = {"drawingBufferColorSpace", NULL},
                     [W_ATTRIBUTES] = {"getContextAttributes", ""},
                     [W_LOST] = {"isContextLost", ""},
                     [W_ERROR] = {"getError", ""},
                     [W_PARAMETER] = {"getParameter", "i"},
                     [W_CLEAR_COLOR] = {"clearColor", "ffff"},
                     [W_CLEAR_DEPTH] = {"clearDepth", "f"},
                     [W_CLEAR_STENCIL] = {"clearStencil", "i"},
                     [W_CLEAR] = {"clear", "i"},
                     [W_SCISSOR] = {"scissor", "iiii"},
                     [W_COLOR_MASK] = {"colorMask", "bbbb"},
                     [W_VIEWPORT] = {"viewport", "iiii"},
                     [W_ENABLE] = {"enable", "i"},
                     [W_DISABLE] = {"disable", "i"},
                     [W_ENABLED] = {"isEnabled", "i"},
                     [W_READ] = {"readPixels", "iiiiiiv"},
                     [W_FLUSH] = {"flush", ""},
                     [W_FINISH] = {"finish", ""},
                     [W_DEPTH_MASK] = {"depthMask", "b"},
                     [W_DEPTH_FUNC] = {"depthFunc", "i"},
                     [W_DEPTH_RANGE] = {"depthRange", "ff"},
                     [W_FRONT_FACE] = {"frontFace", "i"},
                     [W_CULL_FACE] = {"cullFace", "i"},
                     [W_LINE_WIDTH] = {"lineWidth", "f"},
                     [W_POLYGON_OFFSET] = {"polygonOffset", "ff"},
                     [W_SAMPLE_COVERAGE] = {"sampleCoverage", "fb"},
                     [W_BLEND_COLOR] = {"blendColor", "ffff"},
                     [W_BLEND_EQUATION] = {"blendEquation", "i"},
                     [W_BLEND_EQUATION_SEPARATE] = {"blendEquationSeparate", "ii"},
                     [W_BLEND_FUNC] = {"blendFunc", "ii"},
                     [W_BLEND_FUNC_SEPARATE] = {"blendFuncSeparate", "iiii"},
                     [W_PRECISION] = {"getShaderPrecisionFormat", "ii"},
                     [W_ACTIVE_TEXTURE] = {"activeTexture", "i"},
                     [W_HINT] = {"hint", "ii"},
                     [W_STENCIL_FUNC] = {"stencilFunc", "iii"},
                     [W_STENCIL_FUNC_SEPARATE] = {"stencilFuncSeparate", "iiii"},
                     [W_STENCIL_MASK] = {"stencilMask", "i"},
                     [W_STENCIL_MASK_SEPARATE] = {"stencilMaskSeparate", "ii"},
                     [W_STENCIL_OP] = {"stencilOp", "iii"},
                     [W_STENCIL_OP_SEPARATE] = {"stencilOpSeparate", "iiii"}};

/* Only a successful GLES operation changes the corresponding WebGL state. */
static void webgl_stencil_mask(WebGLDevice *d, GLenum face, GLuint masks[2],
                               GLuint mask) {
  GLenum error = dom_gl.GetError();
  if (error) {
    webgl_error(d, error);
    return;
  }
  if (face != GL_BACK) {
    masks[0] = mask;
  }
  if (face != GL_FRONT) {
    masks[1] = mask;
  }
}

#include "dom_webgl_extension_calls.h"

static ZxValue webgl_call(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  int slot = (int)args[0].number, second = slot < 0, op = second ? -1 - slot : slot;
  ZxValue *call = args[1].heap->items;
  ZxValue state = webidl_state(r, call[0], second ? HOST_WEBGL2_KEY : HOST_WEBGL_KEY);
  ZxValue surface = state.heap->items[0];
  Canvas *c = zx_userdata_data(surface, &canvas_class);
  WebGLDevice *d = c->gl;
  size_t n = args[1].heap->length - 1;
  switch (op) {
  case W_CANVAS:
    return c->owner;
  case W_WIDTH:
    return zx_number(d->lost ? 0 : d->width);
  case W_HEIGHT:
    return zx_number(d->lost ? 0 : d->height);
  case W_EXTENSIONS: {
    if (d->lost) {
      return zx_null();
    }
    ZxValue result = zx_array(r, NULL, 0);
    ZxRoots roots = {r->roots, &result, 1};
    r->roots = &roots;
    for (int i = 0; i < WX_COUNT; i++) {
      if (webgl_supports(d, i)) {
        push(r, result, zx_utf8(r, webgl_extensions[i].name));
      }
    }
    r->roots = roots.parent;
    return result;
  }
  case W_EXTENSION:
    need_arguments(r, second ? "WebGL2RenderingContext" : "WebGLRenderingContext",
                   "getExtension", n, 1);
    return d->lost ? zx_null() : webgl_extension(r, d, state, call[1]);
  case W_UNPACK_SPACE:
    return zx_utf8(r, d->unpack_p3 ? "display-p3" : "srgb");
  case W_COLOR_SPACE:
    return zx_utf8(r, d->p3 ? "display-p3" : "srgb");
  case W_SET_UNPACK_SPACE:
  case W_SET_COLOR_SPACE: {
    ZxValue value = zx_text(r, n ? call[1] : zx_void());
    if (zx_same_value(value, zx_utf8(r, "srgb")) ||
        zx_same_value(value, zx_utf8(r, "display-p3"))) {
      int p3 = zx_same_value(value, zx_utf8(r, "display-p3"));
      if (op == W_SET_UNPACK_SPACE) {
        d->unpack_p3 = p3;
      } else {
        d->p3 = p3;
        d->dirty = 1;
      }
    }
    return zx_void();
  }
  case W_ATTRIBUTES:
    return d->lost ? zx_null() : webgl_attributes(r, d->options);
  case W_LOST:
    return zx_boolean(d->lost);
  case W_ERROR: {
    GLenum e = d->error;
    d->error = GL_NO_ERROR;
    return zx_number(e);
  }
  }
  const char *sig = webgl_members[op].signature;
  need_arguments(r, second ? "WebGL2RenderingContext" : "WebGLRenderingContext",
                 webgl_members[op].name, n, strlen(sig));
  GLint a[6] = {0};
  GLfloat f[4] = {0};
  for (size_t i = 0; sig[i]; i++) {
    ZxValue v = call[i + 1];
    if (sig[i] == 'f') {
      f[i] = (float)webidl_number(r, v).number;
    }
    if (sig[i] == 'b') {
      a[i] = !!zx_truth(v);
    }
    if (sig[i] == 'i') {
      a[i] = (GLint)webidl_uint32(r, v);
    }
  }
  if (op == W_PRECISION) {
    return webgl_precision(r, c, a[0], a[1]);
  }
  if (op == W_PARAMETER) {
    return webgl_parameter(r, d, a[0], second, state);
  }
  unsigned char *out = NULL;
  size_t length = 0;
  if (op == W_READ) {
    size_t offset = second && n >= 8 ? webidl_uint32(r, call[8]) : 0;
    int kind = 0;
    out = (unsigned char *)zx_numeric_elements(call[7], &kind, &length);
    if (call[7].type == ZX_NULL) {
      webgl_error(d, GL_INVALID_VALUE);
      return zx_void();
    }
    if (!kind || !zx_buffer_fixed_private(zx_view_storage(call[7]))) {
      dom_exception(r, "TypeError", "Expected a fixed, unshared array view");
    }
    int expected = second && a[4] == GL_RGBA_INTEGER
                       ? (a[5] == GL_INT ? ZX_TA_I32 : ZX_TA_U32)
                       : ZX_TA_U8;
    if (kind != expected || offset > length || (!out && length) ||
        !zx_buffer_attached(zx_view_storage(call[7]))) {
      webgl_error(d, GL_INVALID_OPERATION);
      return zx_void();
    }
    if (offset) {
      out += offset * zx_typed_bytes(kind);
      length -= offset;
    }
    length *= zx_typed_bytes(kind);
  }
  WebGLBinding old;
  if (!webgl_bind(d, &old)) {
    return op == W_ENABLED ? zx_boolean(0) : zx_void();
  }
  int enabled = 0;
  switch (op) {
  case W_CLEAR_COLOR:
    dom_gl.ClearColor(f[0], f[1], f[2], f[3]);
    break;
  case W_CLEAR_DEPTH:
    dom_gl.ClearDepthf(f[0]);
    break;
  case W_CLEAR_STENCIL:
    dom_gl.ClearStencil(a[0]);
    break;
  case W_CLEAR:
    if (a[0] & ~(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT)) {
      webgl_error(d, GL_INVALID_VALUE);
    } else {
      dom_gl.Clear(a[0]);
      if (a[0] & GL_COLOR_BUFFER_BIT) {
        d->dirty = 1;
        canvas_changed(r, c, zx_void());
      }
    }
    break;
  case W_SCISSOR:
    dom_gl.Scissor(a[0], a[1], a[2], a[3]);
    break;
  case W_VIEWPORT:
    dom_gl.Viewport(a[0], a[1], a[2], a[3]);
    break;
  case W_COLOR_MASK:
    dom_gl.ColorMask(a[0], a[1], a[2], a[3]);
    break;
  case W_ENABLE:
  case W_DISABLE:
  case W_ENABLED:
    if (!webgl_capability(a[0])) {
      webgl_error(d, GL_INVALID_ENUM);
    } else if (op == W_ENABLED) {
      enabled = dom_gl.IsEnabled(a[0]);
    } else if (op == W_ENABLE) {
      dom_gl.Enable(a[0]);
    } else {
      dom_gl.Disable(a[0]);
    }
    break;
  case W_READ:
    webgl_pixels(d, a, out, length);
    break;
  case W_FLUSH:
    dom_gl.Flush();
    break;
  case W_FINISH:
    dom_gl.Finish();
    break;
  case W_DEPTH_MASK:
    dom_gl.DepthMask(a[0]);
    break;
  case W_DEPTH_FUNC:
    dom_gl.DepthFunc(a[0]);
    break;
  case W_DEPTH_RANGE:
    if (f[0] > f[1]) {
      webgl_error(d, GL_INVALID_OPERATION);
    } else {
      dom_gl.DepthRangef(f[0], f[1]);
    }
    break;
  case W_FRONT_FACE:
    dom_gl.FrontFace(a[0]);
    break;
  case W_CULL_FACE:
    dom_gl.CullFace(a[0]);
    break;
  case W_LINE_WIDTH:
    dom_gl.LineWidth(f[0]);
    break;
  case W_POLYGON_OFFSET:
    dom_gl.PolygonOffset(f[0], f[1]);
    break;
  case W_SAMPLE_COVERAGE:
    dom_gl.SampleCoverage(f[0], a[1]);
    break;
  case W_BLEND_COLOR:
    dom_gl.BlendColor(f[0], f[1], f[2], f[3]);
    break;
  case W_BLEND_EQUATION:
    dom_gl.BlendEquation(a[0]);
    break;
  case W_BLEND_EQUATION_SEPARATE:
    dom_gl.BlendEquationSeparate(a[0], a[1]);
    break;
  case W_BLEND_FUNC:
    dom_gl.BlendFunc(a[0], a[1]);
    break;
  case W_ACTIVE_TEXTURE:
    dom_gl.ActiveTexture(a[0]);
    break;
  case W_HINT:
    if (a[0] != GL_GENERATE_MIPMAP_HINT &&
        !((second || webgl_enabled(d, WX_DERIVATIVES)) &&
          a[0] == GL_FRAGMENT_SHADER_DERIVATIVE_HINT_OES)) {
      webgl_error(d, GL_INVALID_ENUM);
    } else {
      dom_gl.Hint(a[0], a[1]);
    }
    break;
  case W_STENCIL_FUNC:
  case W_STENCIL_FUNC_SEPARATE: {
    int separate = op == W_STENCIL_FUNC_SEPARATE;
    GLenum face = separate ? a[0] : GL_FRONT_AND_BACK;
    GLuint mask = a[separate + 2];
    dom_gl.StencilFuncSeparate(face, a[separate], a[separate + 1], mask);
    webgl_stencil_mask(d, face, d->stencil_value, mask);
    break;
  }
  case W_STENCIL_MASK:
  case W_STENCIL_MASK_SEPARATE: {
    int separate = op == W_STENCIL_MASK_SEPARATE;
    GLenum face = separate ? a[0] : GL_FRONT_AND_BACK;
    GLuint mask = a[separate];
    dom_gl.StencilMaskSeparate(face, mask);
    webgl_stencil_mask(d, face, d->stencil_write, mask);
    break;
  }
  case W_STENCIL_OP:
  case W_STENCIL_OP_SEPARATE: {
    int separate = op == W_STENCIL_OP_SEPARATE;
    GLenum face = separate ? a[0] : GL_FRONT_AND_BACK;
    dom_gl.StencilOpSeparate(face, a[separate], a[separate + 1], a[separate + 2]);
    break;
  }
  case W_BLEND_FUNC_SEPARATE:
    dom_gl.BlendFuncSeparate(a[0], a[1], a[2], a[3]);
    break;
  }
  webgl_unbind(d, old);
  return op == W_ENABLED ? zx_boolean(enabled) : zx_void();
}

static void webgl_prototype(ZxRuntime *r, ZxValue proto, int second) {
  webgl_object_methods(r, proto, second);
  webgl_program_methods(r, proto, second);
  webgl_uniform_methods(r, proto, second);
  webgl_attribute_methods(r, proto, second);
  webgl_image_methods(r, proto, second);
  for (int i = 0; i < W_SET_COLOR_SPACE; i++) {
    int slot = second ? -1 - i : i;
    const char *name = webgl_members[i].name, *sig = webgl_members[i].signature;
    if (sig) {
      put(r, proto, name,
          receiver_function(r, webgl_call, zx_number(slot), name, strlen(sig)));
    } else if (i == W_COLOR_SPACE || i == W_UNPACK_SPACE) {
      int setter = i == W_COLOR_SPACE ? W_SET_COLOR_SPACE : W_SET_UNPACK_SPACE;
      ZxValue desc = zx_object(r, NULL, NULL, 0);
      ZxRoots roots = {r->roots, &desc, 1};
      r->roots = &roots;
      put(r, desc, "get",
          receiver_function(r, webgl_call, zx_number(slot),
                            i == W_COLOR_SPACE ? "get drawingBufferColorSpace"
                                               : "get unpackColorSpace",
                            0));
      put(r, desc, "set",
          receiver_function(r, webgl_call, zx_number(second ? -1 - setter : setter),
                            i == W_COLOR_SPACE ? "set drawingBufferColorSpace"
                                               : "set unpackColorSpace",
                            1));
      put(r, desc, "enumerable", zx_boolean(1));
      put(r, desc, "configurable", zx_boolean(1));
      define_with(r, proto, zx_utf8(r, name), desc);
      r->roots = roots.parent;
    } else {
      webidl_getter(r, proto, name, webgl_call, slot);
    }
  }
}

/* Read back only when a CPU canvas consumer asks for pixels. Cairo's origin
 * is top-left, with premultiplied native-endian ARGB in the sRGB gamut. */
static void webgl_snapshot(ZxRuntime *r, Canvas *c) {
  WebGLDevice *d = c->gl;
  if (!d || !d->dirty || !c->width || !c->height) {
    return;
  }
  WebGLBinding old;
  if (!webgl_bind(d, &old)) {
    dom_exception(r, "InvalidStateError", "Lost WebGL context");
  }
  /* A canvas snapshot always reads the default framebuffer into host memory. */
  GLint framebuffer = 0, draw = 0, pack = 0;
  GLenum target = d->second ? GL_READ_FRAMEBUFFER : GL_FRAMEBUFFER;
  dom_gl.GetIntegerv(d->second ? GL_READ_FRAMEBUFFER_BINDING : GL_FRAMEBUFFER_BINDING,
                     &framebuffer);
  dom_gl.GetIntegerv(GL_FRAMEBUFFER_BINDING, &draw);
  dom_gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
  if (d->second) {
    dom_gl.GetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack);
    dom_gl.BindBuffer(GL_PIXEL_PACK_BUFFER, 0);
  }
  raster.surface_flush(c->surface);
  unsigned char *data = raster.image_surface_get_data(c->surface);
  int stride = raster.image_surface_get_stride(c->surface);
  for (int y = 0; y < c->height; y++) {
    unsigned char *row = data + (size_t)y * stride;
    dom_gl.ReadPixels(0, c->height - y - 1, c->width, 1, GL_RGBA, GL_UNSIGNED_BYTE,
                      row);
  }
  GLenum error = dom_gl.GetError();
  if (d->second) {
    dom_gl.BindBuffer(GL_PIXEL_PACK_BUFFER, pack);
    dom_gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
  }
  dom_gl.BindFramebuffer(target, framebuffer);
  webgl_unbind(d, old);
  if (error) {
    dom_exception(r, "InvalidStateError", "Could not read WebGL pixels");
  }
  for (int y = 0; y < c->height; y++) {
    unsigned char *row = data + (size_t)y * stride;
    for (int x = 0; x < c->width; x++) {
      unsigned char *p = row + 4 * x;
      unsigned a = p[3], rgb[3] = {p[0], p[1], p[2]};
      if (d->p3 && a) {
        double scale = d->options.premultiplied ? a : 255;
        double v[3] = {p[0] / scale, p[1] / scale, p[2] / scale};
        css_display_p3_to_srgb(v);
        for (int i = 0; i < 3; i++) {
          rgb[i] = (unsigned)round(fmin(1, fmax(0, v[i])) * a);
        }
      } else if (!d->options.premultiplied) {
        for (int i = 0; i < 3; i++) {
          rgb[i] = (rgb[i] * a + 127) / 255;
        }
      }
      uint32_t pixel = a << 24;
      for (int i = 0; i < 3; i++) {
        pixel |= (rgb[i] > a ? a : rgb[i]) << (16 - i * 8);
      }
      memcpy(p, &pixel, sizeof pixel);
    }
  }
  raster.surface_mark_dirty(c->surface);
  d->dirty = 0;
}
