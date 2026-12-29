#include "gpu.h"
#include "present.h"
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/shm.h>

/* A window normally shares its buffers with the X server (DRI3). A nested server
 * such as Xephyr can't share any, and EGL would draw on the processor. With
 * ZIRAN_X11_GPU=device the GPU draws without the server instead. Only the changed
 * pixels then go to the window, through shared memory. Without a suitable GPU the
 * window is drawn the normal way. */
struct X11Gpu {
  Display *connection;
  EGLDisplay display;
  EGLConfig config;
  EGLContext context;
  EGLSurface surface;
  int age;
  PFNEGLSWAPBUFFERSWITHDAMAGEKHRPROC damage;
  int device; /* The fields below belong to this way of drawing. */
  X11Present present;
  int width, height;           /* of the picture */
  int room_width, room_height; /* of the surface and the segment */
  int drawn;                   /* the surface holds the visible picture */
  GLuint pixels;
  unsigned char *memory;
};

static int extension(const char *list, const char *name) {
  size_t length = strlen(name);
  for (const char *at = list; at && (at = strstr(at, name)); at += length) {
    if ((at == list || at[-1] == ' ') && (at[length] == ' ' || at[length] == 0)) {
      return 1;
    }
  }
  return 0;
}

static int failed(char *error, unsigned size, const char *operation) {
  EGLint code = eglGetError();
  if (error && size) {
    snprintf(error, size, "%s (EGL 0x%04x)", operation, code);
  }
  return 0;
}

/* Turned down for a reason that EGL has no code for. */
static int refused(char *error, unsigned size, const char *reason) {
  if (error && size) {
    snprintf(error, size, "%s", reason);
  }
  return 0;
}

/* EGL returns one display per device, however many windows use it. */
static struct {
  pthread_mutex_t lock;
  EGLDisplay display;
  int windows;
} shared = {.lock = PTHREAD_MUTEX_INITIALIZER, .display = EGL_NO_DISPLAY};

static EGLDisplay hardware_display(void) {
  const char *client = eglQueryString(EGL_NO_DISPLAY, EGL_EXTENSIONS);
  PFNEGLQUERYDEVICESEXTPROC list =
      (PFNEGLQUERYDEVICESEXTPROC)eglGetProcAddress("eglQueryDevicesEXT");
  PFNEGLQUERYDEVICESTRINGEXTPROC describe =
      (PFNEGLQUERYDEVICESTRINGEXTPROC)eglGetProcAddress("eglQueryDeviceStringEXT");
  PFNEGLGETPLATFORMDISPLAYEXTPROC open =
      (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
  EGLDeviceEXT devices[16];
  EGLint count = 0;
  if (!extension(client, "EGL_EXT_platform_device") || !list || !describe || !open ||
      !list(16, devices, &count)) {
    return EGL_NO_DISPLAY;
  }
  for (EGLint i = 0; i < count; i++) {
    if (extension(describe(devices[i], EGL_EXTENSIONS), "EGL_MESA_device_software")) {
      continue;
    }
    /* Each driver lists the devices it sees, also those of another driver. */
    EGLDisplay display = open(EGL_PLATFORM_DEVICE_EXT, devices[i], NULL);
    if (display != EGL_NO_DISPLAY && eglInitialize(display, NULL, NULL)) {
      return display;
    }
  }
  return EGL_NO_DISPLAY;
}

static EGLDisplay share_display(void) {
  pthread_mutex_lock(&shared.lock);
  if (!shared.windows) {
    shared.display = hardware_display();
  }
  EGLDisplay display = shared.display;
  shared.windows += display != EGL_NO_DISPLAY;
  pthread_mutex_unlock(&shared.lock);
  return display;
}

static void leave_display(void) {
  pthread_mutex_lock(&shared.lock);
  if (!--shared.windows) {
    eglTerminate(shared.display);
    shared.display = EGL_NO_DISPLAY;
  }
  pthread_mutex_unlock(&shared.lock);
}

static int software(void) {
  const char *name = (const char *)glGetString(GL_RENDERER);
  return !name || strstr(name, "llvmpipe") || strstr(name, "softpipe") ||
         strstr(name, "swrast");
}

static void release_memory(X11Gpu *gpu) {
  x11_present_detach(&gpu->present);
  if (gpu->memory) {
    shmdt(gpu->memory);
    gpu->memory = NULL;
  }
}

/* A surface and a segment for pictures of up to WIDTH x HEIGHT pixels. */
static int make_room(X11Gpu *gpu, int width, int height, char *error, unsigned size) {
  release_memory(gpu);
  gpu->room_width = gpu->room_height = 0;
  size_t bytes = (size_t)width * height * 4;
  int id = shmget(IPC_PRIVATE, bytes, IPC_CREAT | 0600);
  void *memory = id < 0 ? (void *)-1 : shmat(id, NULL, 0);
  int attached = memory != (void *)-1 && x11_present_attach(&gpu->present, id);
  if (id >= 0) {
    shmctl(id, IPC_RMID, NULL);
  }
  if (memory != (void *)-1) {
    gpu->memory = memory;
  }
  if (!attached) {
    return refused(error, size, "cannot share memory with the X server");
  }
  const EGLint attributes[] = {EGL_WIDTH, width, EGL_HEIGHT, height, EGL_NONE};
  EGLSurface surface = eglCreatePbufferSurface(gpu->display, gpu->config, attributes);
  if (surface == EGL_NO_SURFACE ||
      !eglMakeCurrent(gpu->display, surface, surface, gpu->context)) {
    failed(error, size, "cannot create a GLES3 device surface");
    if (surface != EGL_NO_SURFACE) {
      eglDestroySurface(gpu->display, surface);
    }
    return 0;
  }
  if (gpu->surface != EGL_NO_SURFACE) {
    eglDestroySurface(gpu->display, gpu->surface);
  }
  gpu->surface = surface;
  if (!gpu->pixels) {
    glGenBuffers(1, &gpu->pixels);
  }
  glBindBuffer(GL_PIXEL_PACK_BUFFER, gpu->pixels);
  glBufferData(GL_PIXEL_PACK_BUFFER, (GLsizeiptr)bytes, NULL, GL_STREAM_READ);
  glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
  if (glGetError() != GL_NO_ERROR) {
    return failed(error, size, "cannot allocate GLES3 pixel memory");
  }
  gpu->room_width = width;
  gpu->room_height = height;
  return 1;
}

int x11_gpu_size(X11Gpu *gpu, int width, int height, char *error, unsigned size) {
  if (!gpu->device || (gpu->width == width && gpu->height == height)) {
    return 1;
  }
  if (width < 1 || height < 1) {
    return refused(error, size, "invalid GLES3 picture size");
  }
  gpu->drawn = 0;
  if (width > gpu->room_width || height > gpu->room_height) {
    /* Steps keep a window that is being resized from allocating every frame. */
    enum { STEP = 256 };

    int wide =
        width > gpu->room_width ? (width + STEP - 1) / STEP * STEP : gpu->room_width;
    int high = height > gpu->room_height ? (height + STEP - 1) / STEP * STEP
                                         : gpu->room_height;
    if (!make_room(gpu, wide, high, error, size)) {
      gpu->width = gpu->height = 0;
      return 0;
    }
  }
  gpu->width = width;
  gpu->height = height;
  return 1;
}

/* Send BOX, which counts rows from the bottom as OpenGL does, or the whole picture. */
static int show(X11Gpu *gpu, const int *box, char *error, unsigned size) {
  int whole[4] = {0, 0, gpu->width, gpu->height};
  if (!box || !gpu->drawn) {
    box = whole;
  }
  int x = box[0], y = box[1], width = box[2], height = box[3];
  if (x < 0 || y < 0 || width < 1 || height < 1 || width > gpu->width - x ||
      height > gpu->height - y) {
    return refused(error, size, "invalid GLES3 damage");
  }
  size_t row = (size_t)width * 4, stride = (size_t)gpu->width * 4;
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glBindBuffer(GL_PIXEL_PACK_BUFFER, gpu->pixels);
  glReadPixels(x, y, width, height, GL_BGRA_EXT, GL_UNSIGNED_BYTE, NULL);
  const unsigned char *from = glMapBufferRange(
      GL_PIXEL_PACK_BUFFER, 0, (GLsizeiptr)(row * height), GL_MAP_READ_BIT);
  if (from) {
    int top = gpu->height - y - height;
    unsigned char *to = gpu->memory + top * stride + (size_t)x * 4;
    for (int i = 0; i < height; i++) {
      memcpy(to + i * stride, from + (size_t)(height - 1 - i) * row, row);
    }
    from = glUnmapBuffer(GL_PIXEL_PACK_BUFFER) ? from : NULL;
  }
  glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
  if (!from) {
    return failed(error, size, "cannot read the GLES3 picture");
  }
  x11_present_box(&gpu->present, gpu->width, gpu->height, x, gpu->height - y - height,
                  width, height);
  x11_present_wait(&gpu->present);
  gpu->drawn = 1;
  return 1;
}

static int open_device(X11Gpu *gpu, Window window, const XWindowAttributes *attributes,
                       char *error, unsigned size) {
  if (software() ||
      !extension((const char *)glGetString(GL_EXTENSIONS), "GL_EXT_read_format_bgra")) {
    return refused(error, size, "ZIRAN_X11_GPU=device needs a hardware GPU");
  }
  const Visual *visual = attributes->visual;
  if (attributes->depth < 24 || visual->red_mask != 0xff0000 ||
      visual->green_mask != 0xff00 || visual->blue_mask != 0xff ||
      ImageByteOrder(gpu->connection) != LSBFirst) {
    return refused(error, size, "ZIRAN_X11_GPU=device needs 8-bit color channels");
  }
  if (!x11_present_open(&gpu->present, gpu->connection, window, attributes->depth)) {
    return refused(error, size, "the X server lacks MIT-SHM or Present");
  }
  return x11_gpu_size(gpu, attributes->width, attributes->height, error, size);
}

/* The window's own configuration, or one that a device surface can be read from. */
static int fits(const X11Gpu *gpu, EGLConfig config, VisualID visual) {
  EGLint id = 0;
  if (!gpu->device) {
    return eglGetConfigAttrib(gpu->display, config, EGL_NATIVE_VISUAL_ID, &id) &&
           (VisualID)id == visual;
  }
  static const EGLint channels[] = {EGL_RED_SIZE, EGL_GREEN_SIZE, EGL_BLUE_SIZE,
                                    EGL_ALPHA_SIZE};
  for (int i = 0; i < 4; i++) {
    EGLint bits = 0;
    if (!eglGetConfigAttrib(gpu->display, config, channels[i], &bits) || bits != 8) {
      return 0;
    }
  }
  return 1;
}

static X11Gpu *open_window(const char *name, Window window, int device, char *error,
                           unsigned size) {
  X11Gpu *gpu = calloc(1, sizeof *gpu);
  if (!gpu) {
    failed(error, size, "cannot allocate X11 GPU provider");
    return NULL;
  }
  gpu->display = EGL_NO_DISPLAY;
  gpu->context = EGL_NO_CONTEXT;
  gpu->surface = EGL_NO_SURFACE;
  gpu->device = device;
  gpu->connection = XOpenDisplay(name);
  if (!gpu->connection) {
    failed(error, size, "cannot open render thread X11 connection");
    goto fail;
  }
  XWindowAttributes window_attributes;
  if (!XGetWindowAttributes(gpu->connection, window, &window_attributes)) {
    failed(error, size, "cannot query render window");
    goto fail;
  }
  if (gpu->device) {
    gpu->display = share_display();
    if (gpu->display == EGL_NO_DISPLAY) {
      refused(error, size, "ZIRAN_X11_GPU=device found no hardware GPU");
      goto fail;
    }
  } else {
    gpu->display = eglGetDisplay((EGLNativeDisplayType)gpu->connection);
  }
  if (gpu->display == EGL_NO_DISPLAY ||
      (!gpu->device && !eglInitialize(gpu->display, NULL, NULL)) ||
      !eglBindAPI(EGL_OPENGL_ES_API)) {
    failed(error, size, "cannot initialize EGL OpenGL ES display");
    goto fail;
  }
  const EGLint attributes[] = {EGL_SURFACE_TYPE,
                               gpu->device ? EGL_PBUFFER_BIT : EGL_WINDOW_BIT,
                               EGL_RENDERABLE_TYPE,
                               EGL_OPENGL_ES3_BIT,
                               EGL_RED_SIZE,
                               8,
                               EGL_GREEN_SIZE,
                               8,
                               EGL_BLUE_SIZE,
                               8,
                               EGL_STENCIL_SIZE,
                               8,
                               EGL_NONE};
  EGLint count = 0;
  if (!eglChooseConfig(gpu->display, attributes, NULL, 0, &count) || count < 1) {
    failed(error, size, "no GLES3 window configuration");
    goto fail;
  }
  EGLConfig *configs = calloc((size_t)count, sizeof *configs);
  if (!configs) {
    failed(error, size, "cannot allocate EGL configurations");
    goto fail;
  }
  EGLint actual = 0;
  if (eglChooseConfig(gpu->display, attributes, configs, count, &actual)) {
    VisualID visual = XVisualIDFromVisual(window_attributes.visual);
    for (EGLint i = 0; i < actual; ++i) {
      if (fits(gpu, configs[i], visual)) {
        gpu->config = configs[i];
        break;
      }
    }
  }
  free(configs);
  if (!gpu->config) {
    failed(error, size, "no GLES3 configuration matches window visual");
    goto fail;
  }
  const EGLint context_attributes[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
  gpu->context =
      eglCreateContext(gpu->display, gpu->config, EGL_NO_CONTEXT, context_attributes);
  if (gpu->context == EGL_NO_CONTEXT) {
    failed(error, size, "cannot create GLES3 context");
    goto fail;
  }
  if (gpu->device) {
    const EGLint tiny[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
    gpu->surface = eglCreatePbufferSurface(gpu->display, gpu->config, tiny);
  } else {
    gpu->surface = eglCreateWindowSurface(gpu->display, gpu->config,
                                          (EGLNativeWindowType)window, NULL);
  }
  if (gpu->surface == EGL_NO_SURFACE ||
      !eglMakeCurrent(gpu->display, gpu->surface, gpu->surface, gpu->context)) {
    failed(error, size, "cannot bind GLES3 window surface");
    goto fail;
  }
  GLint major = 0;
  glGetIntegerv(GL_MAJOR_VERSION, &major);
  if (major < 3 || (!gpu->device && !eglSwapInterval(gpu->display, 1))) {
    failed(error, size, "GLES3 or synchronized presentation unavailable");
    goto fail;
  }
  if (gpu->device) {
    if (!open_device(gpu, window, &window_attributes, error, size)) {
      goto fail;
    }
    if (error && size) {
      error[0] = 0;
    }
    return gpu;
  }
  const char *extensions = eglQueryString(gpu->display, EGL_EXTENSIONS);
  gpu->age = extension(extensions, "EGL_EXT_buffer_age");
  if (extension(extensions, "EGL_KHR_swap_buffers_with_damage")) {
    gpu->damage = (PFNEGLSWAPBUFFERSWITHDAMAGEKHRPROC)eglGetProcAddress(
        "eglSwapBuffersWithDamageKHR");
  } else if (extension(extensions, "EGL_EXT_swap_buffers_with_damage")) {
    gpu->damage = (PFNEGLSWAPBUFFERSWITHDAMAGEKHRPROC)eglGetProcAddress(
        "eglSwapBuffersWithDamageEXT");
  }
  if (error && size) {
    error[0] = 0;
  }
  return gpu;
fail:
  x11_gpu_close(gpu);
  return NULL;
}

X11Gpu *x11_gpu_open(const char *name, Window window, char *error, unsigned size) {
  const char *mode = getenv("ZIRAN_X11_GPU");
  int device = mode && *mode;
  if (device && strcmp(mode, "device")) {
    refused(error, size, "ZIRAN_X11_GPU must be \"device\" or unset");
    return NULL;
  }
  if (device) {
    char reason[256] = "";
    X11Gpu *gpu = open_window(name, window, 1, reason, sizeof reason);
    if (gpu) {
      if (error && size) {
        error[0] = 0;
      }
      return gpu;
    }
    fprintf(stderr, "x11: %s, drawing without it\n", reason);
  }
  return open_window(name, window, 0, error, size);
}

int x11_gpu_buffer_age(X11Gpu *gpu) {
  EGLint age = 0;
  if (gpu && gpu->device) {
    return gpu->drawn;
  }
  if (!gpu || !gpu->age ||
      !eglQuerySurface(gpu->display, gpu->surface, EGL_BUFFER_AGE_EXT, &age)) {
    return 0;
  }
  return age;
}

int x11_gpu_present_region(X11Gpu *gpu, const int *rect, char *error, unsigned size) {
  int presented;
  if (gpu && gpu->device) {
    return show(gpu, rect, error, size);
  }
  if (gpu && rect && gpu->damage) {
    EGLint region[4] = {rect[0], rect[1], rect[2], rect[3]};
    presented = gpu->damage(gpu->display, gpu->surface, region, 1);
  } else {
    presented = gpu && eglSwapBuffers(gpu->display, gpu->surface);
  }
  return presented ? 1 : failed(error, size, "cannot present GLES3 window");
}

int x11_gpu_present(X11Gpu *gpu, char *error, unsigned size) {
  return x11_gpu_present_region(gpu, NULL, error, size);
}

void x11_gpu_close(X11Gpu *gpu) {
  if (!gpu) {
    return;
  }
  if (gpu->display != EGL_NO_DISPLAY) {
    if (gpu->pixels) {
      glDeleteBuffers(1, &gpu->pixels);
    }
    if (eglGetCurrentContext() == gpu->context) {
      eglMakeCurrent(gpu->display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    }
    if (gpu->surface != EGL_NO_SURFACE) {
      eglDestroySurface(gpu->display, gpu->surface);
    }
    if (gpu->context != EGL_NO_CONTEXT) {
      eglDestroyContext(gpu->display, gpu->context);
    }
    if (gpu->device) {
      leave_display();
    } else {
      eglTerminate(gpu->display);
    }
  }
  if (gpu->connection) {
    release_memory(gpu);
    XCloseDisplay(gpu->connection);
  }
  free(gpu);
}

EGLContext x11_gpu_context(const X11Gpu *gpu) {
  return gpu ? gpu->context : EGL_NO_CONTEXT;
}

EGLDisplay x11_gpu_display(const X11Gpu *gpu) {
  return gpu ? gpu->display : EGL_NO_DISPLAY;
}
