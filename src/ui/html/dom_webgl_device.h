/* The POSIX HTML provider uses per-canvas GLES contexts. No native window,
 * display server, or GL library is needed to inspect the WebGL interfaces. */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>
#include <GLES2/gl2ext.h>

// clang-format off
#define DOM_EGL(X) \
  X(GetPlatformDisplay) X(Initialize) X(ChooseConfig) X(GetConfigAttrib) \
  X(QueryAPI) X(BindAPI) X(CreateContext) X(DestroyContext) \
  X(CreatePbufferSurface) X(DestroySurface) X(MakeCurrent) \
  X(GetCurrentContext) X(GetCurrentSurface) X(GetCurrentDisplay) \
  X(GetProcAddress)
#define DOM_GLES(X) \
  X(GetString) X(GetError) X(GetBooleanv) X(GetFloatv) X(GetIntegerv) X(IsEnabled) \
  X(ClearColor) X(ClearDepthf) X(ClearStencil) X(Clear) X(Enable) X(Disable) \
  X(ColorMask) X(DepthMask) X(StencilMaskSeparate) X(Scissor) X(Viewport) \
  X(ReadPixels) X(Flush) X(Finish) X(DepthFunc) X(DepthRangef) X(FrontFace) \
  X(CullFace) X(LineWidth) X(PolygonOffset) X(SampleCoverage) X(BlendColor) \
  X(BlendEquation) X(BlendEquationSeparate) X(BlendFunc) X(BlendFuncSeparate) \
  X(GetShaderPrecisionFormat) X(ActiveTexture) X(Hint) \
  X(StencilFuncSeparate) X(StencilOpSeparate) \
  X(GenBuffers) X(DeleteBuffers) X(IsBuffer) X(BindBuffer) X(GenFramebuffers) \
  X(DeleteFramebuffers) X(IsFramebuffer) X(BindFramebuffer) \
  X(GenRenderbuffers) X(DeleteRenderbuffers) X(IsRenderbuffer) \
  X(BindRenderbuffer) X(GenTextures) X(DeleteTextures) X(IsTexture) \
  X(BindTexture) X(GenVertexArrays) X(DeleteVertexArrays) X(IsVertexArray) \
  X(BindVertexArray) X(GenTransformFeedbacks) X(DeleteTransformFeedbacks) \
  X(IsTransformFeedback) X(BindTransformFeedback) X(GenSamplers) \
  X(DeleteSamplers) X(IsSampler) X(BindSampler) X(GenQueries) X(DeleteQueries) \
  X(IsQuery) X(BeginQuery) X(EndQuery) X(GetQueryiv) X(GetQueryObjectuiv) \
  X(CreateShader) X(DeleteShader) X(IsShader) X(CreateProgram) \
  X(DeleteProgram) X(IsProgram) X(FenceSync) X(IsSync) X(DeleteSync) \
  X(GetSynciv) X(ClientWaitSync) X(WaitSync) X(BufferData) X(BufferSubData) \
  X(GetBufferParameteriv) X(MapBufferRange) X(UnmapBuffer) \
  X(CopyBufferSubData) X(BindBufferBase) X(BindBufferRange) X(GetInteger64i_v) \
  X(AttachShader) X(BeginTransformFeedback) X(BindAttribLocation) \
  X(CompileShader) X(DetachShader) X(EndTransformFeedback) X(GetActiveAttrib) \
  X(GetActiveUniform) X(GetActiveUniformBlockName) X(GetActiveUniformBlockiv) \
  X(GetActiveUniformsiv) X(GetAttachedShaders) X(GetAttribLocation) \
  X(GetFragDataLocation) X(GetProgramInfoLog) X(GetProgramiv) \
  X(GetShaderInfoLog) X(GetShaderSource) X(GetShaderiv) \
  X(GetTransformFeedbackVarying) X(GetUniformBlockIndex) X(GetUniformIndices) \
  X(GetUniformLocation) X(LinkProgram) X(PauseTransformFeedback) \
  X(ResumeTransformFeedback) X(ShaderSource) X(TransformFeedbackVaryings) \
  X(UniformBlockBinding) X(UseProgram) X(ValidateProgram) \
  X(GetUniformfv) X(GetUniformiv) X(GetUniformuiv) \
  X(Uniform1fv) X(Uniform1iv) X(Uniform1uiv) X(Uniform2fv) X(Uniform2iv) \
  X(Uniform2uiv) X(Uniform3fv) X(Uniform3iv) X(Uniform3uiv) X(Uniform4fv) \
  X(Uniform4iv) X(Uniform4uiv) X(UniformMatrix2fv) X(UniformMatrix3fv) \
  X(UniformMatrix4fv) X(UniformMatrix2x3fv) X(UniformMatrix2x4fv) \
  X(UniformMatrix3x2fv) X(UniformMatrix3x4fv) X(UniformMatrix4x2fv) \
  X(UniformMatrix4x3fv) \
  X(DisableVertexAttribArray) X(DrawArrays) X(DrawArraysInstanced) \
  X(DrawElements) X(DrawElementsInstanced) X(DrawRangeElements) \
  X(EnableVertexAttribArray) X(GetVertexAttribIiv) X(GetVertexAttribIuiv) \
  X(GetVertexAttribPointerv) X(GetVertexAttribfv) X(GetVertexAttribiv) \
  X(VertexAttrib4fv) X(VertexAttribDivisor) X(VertexAttribI4iv) \
  X(VertexAttribI4uiv) X(VertexAttribIPointer) X(VertexAttribPointer) \
  X(BlitFramebuffer) X(CheckFramebufferStatus) X(ClearBufferfi) \
  X(ClearBufferfv) X(ClearBufferiv) X(ClearBufferuiv) X(CopyTexImage2D) \
  X(CopyTexSubImage2D) X(CopyTexSubImage3D) X(DrawBuffers) \
  X(FramebufferRenderbuffer) X(FramebufferTexture2D) \
  X(FramebufferTextureLayer) X(GenerateMipmap) \
  X(GetFramebufferAttachmentParameteriv) X(GetInternalformativ) \
  X(GetRenderbufferParameteriv) X(GetSamplerParameterfv) X(GetTexParameterfv) \
  X(InvalidateFramebuffer) X(InvalidateSubFramebuffer) X(PixelStorei) \
  X(ReadBuffer) X(RenderbufferStorage) X(RenderbufferStorageMultisample) \
  X(SamplerParameterf) X(SamplerParameteri) X(TexImage2D) X(TexImage3D) \
  X(TexParameterf) X(TexParameteri) X(TexStorage2D) X(TexStorage3D) \
  X(TexSubImage2D) X(TexSubImage3D) X(CompressedTexImage2D) \
  X(CompressedTexImage3D) X(CompressedTexSubImage2D) X(CompressedTexSubImage3D)
/* Only extensions use these, which stay hidden without them. */
#define DOM_GLES_MORE(X) \
  X(Enablei, "OES") X(Disablei, "OES") X(BlendEquationi, "OES") \
  X(BlendEquationSeparatei, "OES") X(BlendFunci, "OES") \
  X(BlendFuncSeparatei, "OES")X(ColorMaski, "OES")
// clang-format on

static struct {
  EGLDisplay display;
#define EGL_SLOT(name) __typeof__(egl##name) *name;
  DOM_EGL(EGL_SLOT)
#undef EGL_SLOT
#define GL_SLOT(name) __typeof__(gl##name) *name;
  DOM_GLES(GL_SLOT)
#undef GL_SLOT
#define GL_SLOT(name, suffix) __typeof__(gl##name) *name;
  DOM_GLES_MORE(GL_SLOT)
#undef GL_SLOT
  PFNGLFRAMEBUFFERTEXTUREMULTIVIEWOVRPROC FramebufferTextureMultiviewOVR;
} dom_gl;

static int webgl_load(void) {
  if (dom_gl.display) {
    return 1;
  }
  void *egl = dlopen("libEGL.so.1", RTLD_NOW | RTLD_LOCAL);
  void *gles = dlopen("libGLESv2.so.2", RTLD_NOW | RTLD_LOCAL);
  if (!egl || !gles) {
    goto fail;
  }
#define EGL_LOAD(name)                                                                 \
  if (!(dom_gl.name = dlsym(egl, "egl" #name))) {                                      \
    goto fail;                                                                         \
  }
  DOM_EGL(EGL_LOAD)
#undef EGL_LOAD
#define GL_LOAD(name)                                                                  \
  if (!(dom_gl.name = dlsym(gles, "gl" #name))) {                                      \
    goto fail;                                                                         \
  }
  DOM_GLES(GL_LOAD)
#undef GL_LOAD
#define GL_LOAD(name, suffix)                                                          \
  dom_gl.name = (__typeof__(dom_gl.name))dom_gl.GetProcAddress("gl" #name suffix);
  DOM_GLES_MORE(GL_LOAD)
#undef GL_LOAD
  dom_gl.FramebufferTextureMultiviewOVR =
      (PFNGLFRAMEBUFFERTEXTUREMULTIVIEWOVRPROC)dom_gl.GetProcAddress(
          "glFramebufferTextureMultiviewOVR");
  EGLDisplay display =
      dom_gl.GetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, NULL, NULL);
  if (display && dom_gl.Initialize(display, NULL, NULL)) {
    /* EGL displays are shared with other clients of the same platform. */
    dom_gl.display = display;
    return 1;
  }
fail:
  if (egl) {
    dlclose(egl);
  }
  if (gles) {
    dlclose(gles);
  }
  return 0;
}

#undef DOM_EGL
#undef DOM_GLES
#undef DOM_GLES_MORE

typedef struct {
  int alpha, antialias, depth, stencil, preserve, premultiplied;
  int desynchronized, fail_caveat, xr;
  const char *power;
} WebGLOptions;

typedef struct {
  EGLConfig config;
  EGLContext context;
  EGLSurface surface;
  WebGLOptions options;
  int second;
  /* The driver's extensions, and those the page enabled as WX_ bits. */
  char *extensions;
  uint64_t enabled;
  int width, height, lost, dirty, p3, unpack_p3;
  GLint attribute_count;
  int *attribute_kinds;
  /* GLES integer queries can clamp unsigned masks at INT_MAX. Keep the
   * original bits for WebGL queries and for restoring state after resize. */
  GLuint stencil_value[2], stencil_write[2];
  GLenum error;
} WebGLDevice;

typedef struct {
  EGLDisplay display;
  EGLContext context;
  EGLSurface read, draw;
  EGLenum api;
} WebGLBinding;

/* Do not leave a DOM context bound across a JS callback, allocation or throw. */
static int webgl_bind(WebGLDevice *d, WebGLBinding *old) {
  if (d->lost) {
    return 0;
  }
  old->api = dom_gl.QueryAPI();
  if (!dom_gl.BindAPI(EGL_OPENGL_ES_API)) {
    return 0;
  }
  old->display = dom_gl.GetCurrentDisplay();
  old->context = dom_gl.GetCurrentContext();
  old->read = dom_gl.GetCurrentSurface(EGL_READ);
  old->draw = dom_gl.GetCurrentSurface(EGL_DRAW);
  if (!dom_gl.MakeCurrent(dom_gl.display, d->surface, d->surface, d->context)) {
    dom_gl.BindAPI(old->api);
    d->lost = 1;
    return 0;
  }
  return 1;
}

static void webgl_unbind(WebGLDevice *d, WebGLBinding old) {
  GLenum error = dom_gl.GetError();
  if (error && !d->error) {
    d->error = error;
  }
  if (!dom_gl.MakeCurrent(old.display ? old.display : dom_gl.display, old.draw,
                          old.read, old.context)) {
    d->lost = 1;
  }
  dom_gl.BindAPI(old.api);
}

static void webgl_destroy(WebGLDevice *d) {
  if (d) {
    if (d->surface) {
      dom_gl.DestroySurface(dom_gl.display, d->surface);
    }
    if (d->context) {
      dom_gl.DestroyContext(dom_gl.display, d->context);
    }
    free(d->attribute_kinds);
    free(d->extensions);
    free(d);
  }
}

/* A new pbuffer has undefined contents. Clear the complete attachment before
 * exposing it, preserving the caller's masks, clear values and scissor. */
static int webgl_resize(WebGLDevice *d, int width, int height) {
  d->width = width ? width : 1;
  d->height = height ? height : 1;
  EGLint size[] = {EGL_WIDTH, d->width, EGL_HEIGHT, d->height, EGL_NONE};
  if (d->surface) {
    dom_gl.DestroySurface(dom_gl.display, d->surface);
  }
  d->surface = dom_gl.CreatePbufferSurface(dom_gl.display, d->config, size);
  WebGLBinding old;
  if (!d->surface || !webgl_bind(d, &old)) {
    d->lost = 1;
    return 0;
  }
  if (!d->attribute_kinds) {
    const char *names = (const char *)dom_gl.GetString(GL_EXTENSIONS);
    d->extensions = strdup(names ? names : "");
    if (!d->extensions) {
      webgl_unbind(d, old);
      return 0;
    }
    dom_gl.GetIntegerv(GL_MAX_VERTEX_ATTRIBS, &d->attribute_count);
    if (d->attribute_count <= 0 ||
        !(d->attribute_kinds =
              calloc(d->attribute_count, sizeof *d->attribute_kinds))) {
      webgl_unbind(d, old);
      return 0;
    }
  }
  GLint framebuffer = 0;
  GLenum target = d->second ? GL_DRAW_FRAMEBUFFER : GL_FRAMEBUFFER;
  dom_gl.GetIntegerv(GL_FRAMEBUFFER_BINDING, &framebuffer);
  dom_gl.BindFramebuffer(target, 0);
  GLboolean color[4], depth, scissor = dom_gl.IsEnabled(GL_SCISSOR_TEST);
  GLint stencil;
  GLfloat rgba[4], z;
  dom_gl.GetBooleanv(GL_COLOR_WRITEMASK, color);
  dom_gl.GetBooleanv(GL_DEPTH_WRITEMASK, &depth);
  dom_gl.GetIntegerv(GL_STENCIL_CLEAR_VALUE, &stencil);
  dom_gl.GetFloatv(GL_COLOR_CLEAR_VALUE, rgba);
  dom_gl.GetFloatv(GL_DEPTH_CLEAR_VALUE, &z);
  dom_gl.Disable(GL_SCISSOR_TEST);
  dom_gl.ColorMask(1, 1, 1, 1);
  dom_gl.DepthMask(1);
  dom_gl.StencilMaskSeparate(GL_FRONT_AND_BACK, ~0u);
  dom_gl.ClearColor(0, 0, 0, 0);
  dom_gl.ClearDepthf(1);
  dom_gl.ClearStencil(0);
  dom_gl.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
  if (dom_gl.GetError()) {
    d->lost = 1;
  }
  dom_gl.ClearColor(rgba[0], rgba[1], rgba[2], rgba[3]);
  dom_gl.ClearDepthf(z);
  dom_gl.ClearStencil(stencil);
  dom_gl.ColorMask(color[0], color[1], color[2], color[3]);
  dom_gl.DepthMask(depth);
  dom_gl.StencilMaskSeparate(GL_FRONT, d->stencil_write[0]);
  dom_gl.StencilMaskSeparate(GL_BACK, d->stencil_write[1]);
  if (scissor) {
    dom_gl.Enable(GL_SCISSOR_TEST);
  }
  dom_gl.BindFramebuffer(target, framebuffer);
  webgl_unbind(d, old);
  d->dirty = 1;
  return !d->lost;
}

static WebGLDevice *webgl_create(int version, WebGLOptions options, int width,
                                 int height) {
  if (!webgl_load()) {
    return NULL;
  }
  EGLint attributes[] = {EGL_SURFACE_TYPE,
                         EGL_PBUFFER_BIT,
                         EGL_RENDERABLE_TYPE,
                         version == 3 ? EGL_OPENGL_ES3_BIT : EGL_OPENGL_ES2_BIT,
                         EGL_RED_SIZE,
                         8,
                         EGL_GREEN_SIZE,
                         8,
                         EGL_BLUE_SIZE,
                         8,
                         EGL_ALPHA_SIZE,
                         options.alpha ? 8 : 0,
                         EGL_DEPTH_SIZE,
                         options.depth ? 16 : 0,
                         EGL_STENCIL_SIZE,
                         options.stencil ? 8 : 0,
                         EGL_SAMPLES,
                         options.antialias ? 4 : 0,
                         EGL_NONE};
  EGLConfig configs[128];
  EGLint count;
  if (!dom_gl.ChooseConfig(dom_gl.display, attributes, configs, 128, &count)) {
    return NULL;
  }
  EGLConfig match = NULL;
  for (int i = 0; i < count; i++) {
    EGLint alpha, depth, stencil, samples;
    if (dom_gl.GetConfigAttrib(dom_gl.display, configs[i], EGL_ALPHA_SIZE, &alpha) &&
        dom_gl.GetConfigAttrib(dom_gl.display, configs[i], EGL_DEPTH_SIZE, &depth) &&
        dom_gl.GetConfigAttrib(dom_gl.display, configs[i], EGL_STENCIL_SIZE,
                               &stencil) &&
        dom_gl.GetConfigAttrib(dom_gl.display, configs[i], EGL_SAMPLES, &samples) &&
        alpha == (options.alpha ? 8 : 0) &&
        !!depth == (options.depth || options.stencil) && !!stencil == options.stencil &&
        !!samples == options.antialias) {
      match = configs[i];
      break;
    }
  }
  if (!match) {
    return NULL;
  }
  WebGLDevice *d = calloc(1, sizeof *d);
  if (!d) {
    return NULL;
  }
  d->stencil_value[0] = d->stencil_value[1] = ~0u;
  d->stencil_write[0] = d->stencil_write[1] = ~0u;
  d->options = options;
  d->second = version == 3;
  d->config = match;
  EGLint attrs[] = {EGL_CONTEXT_CLIENT_VERSION, version, EGL_NONE};
  EGLenum api = dom_gl.QueryAPI();
  if (dom_gl.BindAPI(EGL_OPENGL_ES_API)) {
    d->context = dom_gl.CreateContext(dom_gl.display, match, EGL_NO_CONTEXT, attrs);
    dom_gl.BindAPI(api);
  }
  if (!d->context || !webgl_resize(d, width, height)) {
    webgl_destroy(d);
    return NULL;
  }
  return d;
}
