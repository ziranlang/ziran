/* Offline rendering has no audio-device dependency. Processor constructors,
 * globals and render callbacks live in a separate ZX realm for each context. */
typedef struct {
  ZxValue modules, realm, graph, prototypes, listener, inputs;
  size_t length;
  unsigned channels;
  double rate;
  int state;
  uint64_t frame;
  unsigned output_width;
  ZxValue planes, rendering, pauses, worklet, destination, buffer_proto;
  /* A context that plays: the first frame in its planes, how many frames it renders
   * ahead, when its clock started, and the object that holds its open output. */
  uint64_t base;
  double epoch, ahead;
  int live;
  ZxValue speaker, tick;
} OfflineContext;

/* Sound on its way from one part of a page to another: stereo frames of the last
 * second. The reader keeps its own place, so that the two sides need no shared clock.
 */
typedef struct {
  float *data;
  size_t size;
  uint64_t written;
  double rate;
} AudioRing;

static void free_audio_ring(void *pointer) {
  free(((AudioRing *)pointer)->data);
  free(pointer);
}

static const ZxClass audio_ring_class = {"AudioRing", free_audio_ring, NULL};

static ZxValue audio_ring(ZxRuntime *r, double rate) {
  AudioRing *ring = calloc(1, sizeof *ring);
  if (ring) {
    ring->rate = rate;
    ring->size = (size_t)rate;
    ring->data = calloc(ring->size, 2 * sizeof(float));
  }
  if (!ring || !ring->data) {
    zx_error("out of memory");
  }
  return zx_userdata(r, &audio_ring_class, ring, zx_void());
}

static void audio_ring_write(AudioRing *ring, const float *frame) {
  memcpy(ring->data + ring->written++ % ring->size * 2, frame, 2 * sizeof *frame);
}

/* Reads the frame at *PLACE and moves it on by what one frame at RATE takes. A reader
 * that has caught up waits in silence, and one that fell far behind skips. */
static int audio_ring_read(const AudioRing *ring, double *place, double rate,
                           float *frame) {
  if (*place < 0 || ring->written - *place > ring->size / 2.0) {
    *place = ring->written;
  }
  if (*place >= ring->written) {
    return 0;
  }
  memcpy(frame, ring->data + (uint64_t)*place % ring->size * 2, 2 * sizeof *frame);
  *place += ring->rate / rate;
  return 1;
}

static void trace_audio_context(void *data, void (*mark)(ZxValue)) {
  OfflineContext *ctx = data;
  mark(ctx->inputs);
  mark(ctx->graph);
  mark(ctx->prototypes);
  mark(ctx->listener);
  mark(ctx->modules);
  mark(ctx->realm);
  mark(ctx->planes);
  mark(ctx->rendering);
  mark(ctx->pauses);
  mark(ctx->worklet);
  mark(ctx->destination);
  mark(ctx->buffer_proto);
  mark(ctx->speaker);
  mark(ctx->tick);
}

static const ZxClass audio_class = {"OfflineAudioContext", free, trace_audio_context};

enum { RENDER_QUANTUM = 128 };

enum { AUDIO_SUSPENDED, AUDIO_RUNNING, AUDIO_CLOSED };

/* The public context is an EventTarget. Keep the native lifetime on its
 * private registry so listener names cannot overwrite the renderer. */
static OfflineContext *audio_context_data(ZxRuntime *r, ZxValue value) {
  ZxValue args[] = {hidden_state(r, value),
                    host_state(r).heap->items[HOST_AUDIO_CONTEXT_KEY]};
  ZxValue handle = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), args, 2);
  return zx_userdata_data(handle, &audio_class);
}

/* The base class of processors and what the engine needs from the language of the
 * worklet. A processor gets the port that waits while it is made. */
static const char worklet_script[] =
    "(() => {"
    "let waiting; const registry = Object.create(null);"
    "class AudioWorkletProcessor {"
    "  #port;"
    "  constructor() {"
    "    if (!waiting) { throw new TypeError(\"Illegal constructor\"); }"
    "    this.#port = waiting; waiting = undefined;"
    "  }"
    "  get port() { return this.#port; }"
    "}"
    "const LIMIT = 3.4028234663852886e38;"
    "const registerProcessor = (name, Class) => {"
    "  name = `${name}`;"
    "  if (typeof Class !== \"function\") {"
    "    throw new TypeError(\"The processor is not a constructor.\");"
    "  }"
    "  if (!name || name in registry) {"
    "    throw Object.assign("
    "      new Error(\"The processor name is empty or already registered.\"),"
    "      { name: \"NotSupportedError\" });"
    "  }"
    "  const names = [];"
    "  const parameters = Array.from(Class.parameterDescriptors ?? [], (one) => {"
    "    const { automationRate = \"a-rate\", defaultValue = 0, maxValue = LIMIT,"
    "            minValue = -LIMIT, name: key } = one;"
    "    if (key === undefined || names.includes(`${key}`)) {"
    "      throw new TypeError(\"A parameter needs a name of its own.\");"
    "    }"
    "    names.push(`${key}`);"
    "    return [`${key}`, Number(defaultValue), Number(minValue), Number(maxValue),"
    "            automationRate === \"k-rate\"];"
    "  });"
    "  registry[name] = [Class, parameters];"
    "};"
    "return {"
    "  AudioWorkletProcessor, registerProcessor, registry, instances: [],"
    "  make(name, instance) {"
    "    waiting = instance.port;"
    "    try {"
    "      instance.processor = new registry[name][0](instance.options);"
    "    } finally { waiting = undefined; }"
    "    if (typeof instance.processor.process !== \"function\") {"
    "      throw new TypeError(\"The processor has no process method.\");"
    "    }"
    "  },"
    "  run: (processor, inputs, outputs, parameters) =>"
    "    processor.process(inputs, outputs, parameters)"
    "};"
    "})()";

static ZxValue audio_add_module(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  OfflineContext *ctx = zx_userdata_data(fn.heap->items[0], &audio_class);
  if (!count) {
    dom_exception(r, "TypeError", "module URL required");
  }
  ZxValue url = zx_text(r, args[0]), promise = zx_promise_new(r);
  if (count > 1 && args[1].type == ZX_OBJECT) {
    ZxValue credentials = field(r, args[1], "credentials");
    if (credentials.type != ZX_VOID) {
      ZxValue mode = zx_text(r, credentials);
      if (!zx_same_value(mode, zx_utf8(r, "omit")) &&
          !zx_same_value(mode, zx_utf8(r, "same-origin")) &&
          !zx_same_value(mode, zx_utf8(r, "include"))) {
        return zx_promise_reject(r, promise,
                                 dom_error(r, "TypeError", "invalid credentials mode"));
      }
    }
  }
  if (zx_has(r, ctx->modules, url)) {
    return zx_promise_resolve(r, promise, zx_void());
  }
  ZxValue source = script_source(r, url, 1);
  if (source.type != ZX_STRING) {
    return zx_promise_reject(r, promise, zx_utf8(r, "cannot fetch audio module"));
  }
  WorkerRealm *w = zx_userdata_data(ctx->realm, &worker_class);
  ZxValue entry;
  if (!w) {
    w = worker_realm(r, source, url, zx_utf8(r, ""), 1, 0);
    if (!load_worker(w, 1)) {
      return zx_promise_reject(r, promise, zx_utf8(r, "cannot compile audio module"));
    }
    ctx->realm = w->handle;
    ZxRuntime *child = &w->runtime;
    child->root = language_value(child, host_state(child).heap->items[0],
                                 zx_utf8(child, worklet_script));
    const char *names[] = {"AudioWorkletProcessor", "registerProcessor"};
    for (int i = 0; i < 2; i++) {
      put(child, w->scope, names[i], field(child, child->root, names[i]));
    }
    put(child, w->scope, "sampleRate", zx_number(ctx->rate));
    put(child, w->scope, "currentFrame", zx_number(0));
    put(child, w->scope, "currentTime", zx_number(0));
    /* addModule runs the entry here. The first worker turn must only pump
     * tasks, preserving the port endpoints installed by worklet_unit. */
    w->entered = 1;
    entry = *zx_global(child, child->program.root, (uint32_t)child->program.entry);
  } else {
    ZxRuntime image = {0};
    if (!script_image(r, source, 1, &image)) {
      zx_dispose(&image);
      return zx_promise_reject(r, promise, zx_utf8(r, "cannot compile audio module"));
    }
    entry = append_script(&w->runtime, &image);
    put(&w->runtime, field(&w->runtime, w->scope, "import.meta"), "url",
        worker_copy(&w->runtime, url));
  }
  ZxValue result;
  int ok = zx_protected_call(&w->runtime, entry, NULL, 0, &result);
  zx_raise_runtime(r);
  if (!ok) {
    return zx_promise_reject(r, promise, zx_utf8(r, "audio module evaluation failed"));
  }
  zx_set(r, ctx->modules, url, zx_boolean(1));
  return zx_promise_resolve(r, promise, zx_void());
}

static unsigned audio_count(ZxRuntime *r, ZxValue value, unsigned minimum,
                            unsigned maximum) {
  double n = value.number;
  if (value.type != ZX_NUMBER || !(n >= minimum && n <= maximum) || trunc(n) != n) {
    dom_exception(r, "NotSupportedError", "invalid audio dimensions");
  }
  return (unsigned)n;
}

static ZxValue audio_channels(ZxRuntime *r, unsigned count, size_t length) {
  ZxValue channels = zx_array(r, NULL, 0);
  ZxRoots roots = {r->roots, &channels, 1};
  r->roots = &roots;
  ZxValue params[] = {zx_number(ZX_TA_F32), zx_number(ZX_TA_NEW), zx_number(length)};
  ZxValue factory = zx_builtin(r, ZX_BUILTIN_NUMERIC_ARRAY);
  for (unsigned i = 0; i < count; i++) {
    push(r, channels, zx_call(r, factory, params, 3));
  }
  r->roots = roots.parent;
  return channels;
}

#include "dom_audio_buffer.h"

#include "dom_offline_audio.h"
