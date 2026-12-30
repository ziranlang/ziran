/* Offline rendering has no audio-device dependency. Processor constructors,
 * globals and render callbacks live in a separate ZX realm for each context. */
typedef struct {
  ZxValue modules, nodes, realm, graph, prototypes, listener, inputs;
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
  mark(ctx->nodes);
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

enum { AUDIO_PROCESSORS, AUDIO_INSTANCES };

enum { AUDIO_NODE, AUDIO_CONNECTED, AUDIO_ACTIVE, AUDIO_CHANNELS, AUDIO_INDEX };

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

static ZxValue processor_extend(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  if (!count || args[0].type != ZX_FUNCTION) {
    dom_exception(r, "TypeError", "processor initializer required");
  }
  /* Derived classes compile to initializers receiving a host-created instance.
   * Keep the initializer until construction, when its port is available. */
  return args[0];
}

static ZxValue register_processor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  (void)fn;
  if (count < 2 || args[0].type != ZX_STRING || args[1].type != ZX_FUNCTION) {
    dom_exception(r, "TypeError", "processor name and constructor required");
  }
  ZxValue registry = r->root.heap->items[AUDIO_PROCESSORS];
  if (!args[0].heap->length || zx_has(r, registry, args[0])) {
    dom_exception(r, "NotSupportedError", "invalid or duplicate processor name");
  }
  zx_set(r, registry, args[0], args[1]);
  return zx_void();
}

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
    ZxValue tables[] = {zx_object(child, NULL, NULL, 0), zx_array(child, NULL, 0)};
    child->root = zx_array(child, tables, 2);
    ZxValue base = zx_object(child, NULL, NULL, 0);
    put(child, base, "extend", zx_native_closure(child, processor_extend, NULL, 0));
    put(child, w->scope, "AudioWorkletProcessor", base);
    put(child, w->scope, "registerProcessor",
        zx_native_closure(child, register_processor, NULL, 0));
    put(child, w->scope, "sampleRate", zx_number(ctx->rate));
    put(child, w->scope, "currentFrame", zx_number(0));
    put(child, w->scope, "currentTime", zx_number(0));
    /* addModule runs the entry here. The first worker turn must only pump
     * tasks, preserving the port endpoints installed by audio_node. */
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

static ZxValue audio_connect(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  ZxValue record = fn.heap->items[0];
  int connect = zx_truth(fn.heap->items[2]);
  if ((connect && !count) || (count && args[0].heap != fn.heap->items[1].heap)) {
    dom_exception(r, "InvalidAccessError", "expected this context's destination");
  }
  if (connect &&
      (field(r, record.heap->items[AUDIO_NODE], "numberOfOutputs").number == 0 ||
       (count > 1 && args[1].number != 0))) {
    dom_exception(r, "IndexSizeError", "invalid output");
  }
  record.heap->items[AUDIO_CONNECTED] = zx_boolean(connect);
  return connect ? args[0] : zx_void();
}

static ZxValue audio_node(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  OfflineContext *ctx = count ? audio_context_data(r, args[0]) : NULL;
  if (!ctx || count < 2) {
    dom_exception(r, "TypeError", "expected context and processor name");
  }
  WorkerRealm *w = zx_userdata_data(ctx->realm, &worker_class);
  if (!w) {
    dom_exception(r, "InvalidStateError", "no processor module");
  }
  ZxRuntime *child = &w->runtime;
  ZxValue name = worker_copy(child, zx_text(r, args[1]));
  ZxValue init = zx_get(child, child->root.heap->items[AUDIO_PROCESSORS], name);
  if (init.type != ZX_FUNCTION) {
    dom_exception(r, "InvalidStateError", "unknown audio processor");
  }
  ZxValue options = count > 2 ? args[2] : zx_void();
  unsigned inputs =
      audio_count(r, init_field(r, options, "numberOfInputs", zx_number(1)), 0, 32);
  unsigned outputs =
      audio_count(r, init_field(r, options, "numberOfOutputs", zx_number(1)), 0, 32);
  if (!inputs && !outputs) {
    dom_exception(r, "NotSupportedError", "node needs an input or output");
  }
  ZxValue widths = init_field(r, options, "outputChannelCount", zx_void());
  if (widths.type != ZX_VOID &&
      (widths.type != ZX_ARRAY || widths.heap->length != outputs)) {
    dom_exception(r, "IndexSizeError", "output channel count mismatch");
  }
  ZxValue channels = zx_array(r, NULL, 0);
  for (unsigned i = 0; i < outputs; i++) {
    push(r, channels,
         zx_number(widths.type == ZX_ARRAY
                       ? audio_count(r, widths.heap->items[i], 1, 32)
                       : 1));
  }
  ZxValue node = target_object(r, "AudioWorkletNode");
  ZxValue channel = message_channel(r, zx_void(), NULL, 0),
          peer = field(r, channel, "port2");
  size_t index = w->endpoints.heap->length;
  push(r, w->endpoints, peer);
  ZxValue instance = zx_object(child, NULL, NULL, 0);
  push(child, child->root.heap->items[AUDIO_INSTANCES], instance);
  put(child, instance, "port", connect_worker(w, index, peer));
  ZxValue result;
  int ok = zx_protected_call(child, init, &instance, 1, &result);
  zx_raise_runtime(r);
  if (!ok || field(child, instance, "process").type != ZX_FUNCTION) {
    dom_exception(r, "InvalidStateError", "invalid audio processor");
  }
  ZxValue data[] = {node, zx_boolean(0), zx_boolean(1), channels, zx_number(index)};
  ZxValue record = zx_array(r, data, 5);
  push(r, ctx->nodes, record);
  put(r, node, "context", args[0]);
  put(r, node, "port", field(r, channel, "port1"));
  put(r, node, "numberOfInputs", zx_number(inputs));
  put(r, node, "numberOfOutputs", zx_number(outputs));
  ZxValue captures[] = {record, field(r, args[0], "destination"), zx_boolean(1)};
  put(r, node, "connect", zx_native_closure(r, audio_connect, captures, 3));
  captures[2] = zx_boolean(0);
  put(r, node, "disconnect", zx_native_closure(r, audio_connect, captures, 3));
  schedule_worker(w, 0);
  return node;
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

/* A disconnected input is an empty channel array. Each output plane is a
 * fresh Float32Array. Mix connected output zero into the offline destination,
 * duplicating mono and averaging channels when downmixing to mono. */
static void render_processor(WorkerRealm *w, ZxValue record, ZxValue destination,
                             size_t start, size_t frames) {
  ZxValue *data = record.heap->items;
  if (!zx_truth(data[AUDIO_CONNECTED]) || !zx_truth(data[AUDIO_ACTIVE])) {
    return;
  }
  ZxRuntime *r = &w->runtime;
  size_t index = (size_t)data[AUDIO_INDEX].number;
  ZxValue instance = r->root.heap->items[AUDIO_INSTANCES].heap->items[index];
  ZxValue args[] = {zx_array(r, NULL, 0), zx_array(r, NULL, 0),
                    zx_object(r, NULL, NULL, 0)};
  ZxRoots roots = {r->roots, args, 3};
  r->roots = &roots;
  unsigned inputs =
      (unsigned)field(w->owner, data[AUDIO_NODE], "numberOfInputs").number;
  for (unsigned i = 0; i < inputs; i++) {
    push(r, args[0], zx_array(r, NULL, 0));
  }
  ZxValue widths = data[AUDIO_CHANNELS];
  for (size_t i = 0; i < widths.heap->length; i++) {
    push(r, args[1],
         audio_channels(r, (unsigned)widths.heap->items[i].number, RENDER_QUANTUM));
  }
  ZxValue result;
  int ok = zx_protected_call(r, field(r, instance, "process"), args, 3, &result);
  zx_raise_runtime(w->owner);
  data[AUDIO_ACTIVE] = zx_boolean(ok && zx_truth(result));
  if (ok && args[1].heap->length) {
    ZxValue output = args[1].heap->items[0];
    if (output.type == ZX_ARRAY && output.heap->length) {
      for (size_t c = 0; c < destination.heap->length; c++) {
        ZxValue target = destination.heap->items[c];
        size_t first = output.heap->length == 1 ? 0 : c;
        size_t n = destination.heap->length == 1 ? output.heap->length : 1;
        if (first >= output.heap->length) {
          continue;
        }
        for (size_t f = 0; f < frames; f++) {
          double sample = 0;
          for (size_t k = 0; k < n; k++) {
            ZxValue plane = output.heap->items[first + k];
            if (plane.type == ZX_USERDATA) {
              sample += zx_get(r, plane, zx_number(f)).number;
            }
          }
          ZxValue key = zx_number(start + f);
          double current = zx_get(w->owner, target, key).number;
          zx_set(w->owner, target, key, zx_number(current + sample / n));
        }
      }
    }
  } else if (!ok) {
    send_worker_event(w, data[AUDIO_NODE],
                      new_event(w->owner, "Event", "processorerror"));
  }
  r->roots = roots.parent;
}

#include "dom_offline_audio.h"
