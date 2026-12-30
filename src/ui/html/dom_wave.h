/* PCM resources use the same decoder as OfflineAudioContext. Keep the decoded
 * planes private: an HTML AudioTrack is one selectable stream, not one per channel. */
static const ZxClass audio_track_class = {"AudioTrack", NULL, NULL};

static ZxValue audio_track_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  char name[64] = "";
  if (args[1].type == ZX_STRING) {
    member_name(args[1], name);
  }
  ZxValue *state = fn.heap->items;
  if (!strcmp(name, "enabled")) {
    if (count == 3 && zx_truth(state[1]) != zx_truth(args[2])) {
      state[1] = zx_boolean(zx_truth(args[2]));
      if (state[0].type == ZX_USERDATA) {
        queue_event(r, state[0], new_event(r, "Event", "change"));
      }
    }
    return state[1];
  }
  if (count == 2 && token_in("id kind label language", name)) {
    /* RIFF PCM contains one primary audio stream without a language tag. */
    return zx_utf8(r, !strcmp(name, "id") ? "1" : !strcmp(name, "kind") ? "main" : "");
  }
  return zx_void();
}

static void wave_track(ZxRuntime *r, Node *node, int add) {
  ZxValue items = field(r, node->media, "audioTracks");
  if (!add && !items.heap->length) {
    return;
  }
  ZxValue list = playback_list(r, node, 0), track;
  if (add) {
    ZxValue state[] = {list, zx_boolean(1)};
    track = zx_userdata(r, &audio_track_class, NULL,
                        zx_native_closure(r, audio_track_access, state, 2));
    push(r, items, track);
    link_parent(r, track, class_prototype(r, class_fields(r), "AudioTrack"));
  } else {
    track = items.heap->items[0];
    track.heap->items[0].heap->items[0] = zx_void();
    items.heap->length = 0;
  }
  ZxValue event = new_event(r, "TrackEvent", add ? "addtrack" : "removetrack");
  set_part(r, event, "track", track);
  queue_event(r, list, event);
}

static int decode_media(ZxRuntime *r, Node *node, ZxValue url, const void *data,
                        size_t size) {
  if (size < 12) {
    return 0;
  }
  if (!memcmp(data, "\x1a\x45\xdf\xa3", 4)) {
    return open_player(r, node, url, zx_numeric_array(r, ZX_TA_U8, data, size));
  }
  OfflineContext ctx = {.rate = 48000,
                        .buffer_proto =
                            class_prototype(r, class_fields(r), "AudioBuffer")};
  ZxValue bytes = zx_numeric_array(r, ZX_TA_U8, data, size);
  ZxValue buffer = audio_decode_wave(r, &ctx, bytes);
  if (buffer.type == ZX_VOID) {
    return 0;
  }
  ZxValue media = node->media;
  put(r, media, "wave", buffer);
  put(r, media, "currentSrc", url);
  put(r, media, "duration", audio_buffer_data(r, buffer).heap->items[BUFFER_DURATION]);
  put(r, media, "networkState", zx_number(1));
  put(r, media, "readyState", zx_number(4));
  node->media_time = fmin(node->media_time, field(r, media, "duration").number);
  wave_track(r, node, 1);
  const char *names[] = {"progress",   "suspend", "durationchange", "loadedmetadata",
                         "loadeddata", "canplay", "canplaythrough"};
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    queue_event(r, node->self, new_event(r, "Event", names[i]));
  }
  if (!zx_truth(field(r, media, "paused"))) {
    start_wave(r, node);
  }
  return 1;
}

/* Playback resources arrive while the page runs. The element hears of progress at
 * most every 350 ms and of a connection that brought nothing for three seconds. */
enum { MEDIA_POLL_MS = 10, MEDIA_PROGRESS_MS = 350, MEDIA_STALL_MS = 3000 };

typedef struct {
  HttpTransfer transfer;
  ZxValue node, source, url;
  double generation, heard, reported;
  size_t size;
  int stalled;
} MediaFetch;

static void media_fetch_free(void *data) {
  http_stop(&((MediaFetch *)data)->transfer);
  free(data);
}

static void media_fetch_trace(void *data, void (*mark)(ZxValue)) {
  MediaFetch *m = data;
  mark(m->node);
  mark(m->source);
  mark(m->url);
}

static const ZxClass media_fetch_class = {"MediaFetch", media_fetch_free,
                                          media_fetch_trace};

static ZxValue media_fetch_turn(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)args;
  (void)count;
  MediaFetch *m = zx_userdata_data(fn.heap->items[0], &media_fetch_class);
  Node *node = unwrap(m->node);
  if (field(r, node->media, "loadId").number != m->generation) {
    http_stop(&m->transfer);
    return zx_void();
  }
  int state = http_step(&m->transfer);
  HttpResponse *reply = &m->transfer.response;
  if (state > 0) {
    double now = monotonic_ms();
    if (reply->body.size > m->size) {
      m->size = reply->body.size;
      m->heard = now;
      m->stalled = 0;
      if (now - m->reported >= MEDIA_PROGRESS_MS) {
        m->reported = now;
        queue_event(r, node->self, new_event(r, "Event", "progress"));
      }
    } else if (!m->stalled && now - m->heard >= MEDIA_STALL_MS) {
      m->stalled = 1;
      queue_event(r, node->self, new_event(r, "Event", "stalled"));
    }
    queue_task(r, fn, zx_array(r, NULL, 0), MEDIA_POLL_MS, 0, 0);
    return zx_void();
  }
  int ok = !state && reply->status < 300 &&
           decode_media(r, node, m->url, reply->body.data, reply->body.size);
  http_stop(&m->transfer);
  if (ok) {
    return zx_void();
  }
  Node *source = zx_userdata_data(m->source, &node_class);
  if (!source) {
    media_failed(r, node);
    return zx_void();
  }
  queue_event(r, source->self, new_event(r, "Event", "error"));
  if (parent(source) == node && next(source)) {
    media_sources(r, node, next(source));
  } else {
    put(r, node->media, "networkState", zx_number(3));
  }
  return zx_void();
}

/* Loads SRC for NODE, or starts to: SOURCE is the element that names it unless that
 * is NODE itself. 0 means that it cannot be played. */
static int load_media(ZxRuntime *r, Node *node, Node *source, const char *src) {
  if (!src || !*src) {
    return 0;
  }
  Node *doc = unwrap(field(r, node->self, "ownerDocument"));
  ZxValue url = resolve_url(r, zx_utf8(r, src), document_base(r, doc));
  char *address = zx_to_utf8(r, url);
  if (!strncasecmp(address, "http://", 7) || !strncasecmp(address, "https://", 8)) {
    MediaFetch *m = calloc(1, sizeof *m);
    if (!m) {
      zx_error("out of memory");
    }
    m->node = node->self;
    m->source = source ? source->self : zx_void();
    m->url = url;
    m->generation = field(r, node->media, "loadId").number;
    m->heard = monotonic_ms();
    ZxValue fetch = zx_userdata(r, &media_fetch_class, m, zx_void());
    int started = http_start(&m->transfer, address);
    free(address);
    if (started) {
      put(r, node->media, "networkState", zx_number(2));
      put(r, node->media, "currentSrc", url);
      queue_task(r, zx_native_closure(r, media_fetch_turn, &fetch, 1),
                 zx_array(r, NULL, 0), 0, 0, 0);
    }
    return started;
  }
  free(address);
  ZxValue method = zx_utf8(r, "GET"), blob = acquire_blob_url(r, doc, url, method);
  int attached = attach_source(r, node, url, blob);
  if (attached >= 0) {
    return attached;
  }
  FetchResult result = fetch_resource(r, doc, url, method, new_headers(r, zx_void(), 1),
                                      NULL, 0, 0, blob);
  BlobData *data = result.status >= 200 && result.status < 300
                       ? zx_userdata_data(result.body, &blob_class)
                       : NULL;
  return data && decode_media(r, node, url, data->bytes, data->size);
}

static ZxValue finish_seek(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)args;
  (void)count;
  Node *node = unwrap(fn.heap->items[0]);
  if (zx_same_value(field(r, node->media, "seekTask"), fn)) {
    if (has_player(r, node)) {
      if (player_until(r, node) < 0) {
        put(r, node->media, "readyState", zx_number(1));
        return zx_void(); /* until that part comes in */
      }
      if (!player_picture(r, node)) {
        player_broken(r, node);
        return zx_void();
      }
    }
    put(r, node->media, "seekTask", zx_void());
    put(r, node->media, "seeking", zx_boolean(0));
    fire_event(r, node, "ontimeupdate", 0, 0);
    fire_event(r, node, "onseeked", 0, 0);
  }
  return zx_void();
}

static void media_seek(ZxRuntime *r, Node *node, double position) {
  (void)read_media(r, node, "paused");
  ZxValue media = node->media;
  node->media_time = fmax(0, position);
  if (media_playable(r, node)) {
    node->media_time = fmin(node->media_time, field(r, media, "duration").number);
    put(r, media, "ended", zx_boolean(0));
    put(r, media, "seeking", zx_boolean(1));
    queue_event(r, node->self, new_event(r, "Event", "seeking"));
    ZxValue task = zx_native_closure(r, finish_seek, &node->self, 1);
    put(r, media, "seekTask", task);
    queue_task(r, task, zx_array(r, NULL, 0), 0, 0, 0);
  }
  ZxValue tracks = media_tracks(r, node);
  for (size_t i = 0; i < tracks.heap->length; i++) {
    update_active_cues(r, tracks.heap->items[i], node->media_time);
  }
}

/* Linux host I/O. Open a playback stream only for audible samples. The simple
 * PulseAudio API owns its buffers until the stream is drained or closed. */
#include <pulse/simple.h>

typedef struct {
  pa_simple *stream;
  void *library;
  void (*close)(pa_simple *);
  int (*write)(pa_simple *, const void *, size_t, int *);
  int (*drain)(pa_simple *, int *);
} WaveOutput;

static void close_wave_output(void *pointer) {
  WaveOutput *output = pointer;
  if (output->stream) {
    output->close(output->stream);
  }
  if (output->library) {
    dlclose(output->library);
  }
  free(output);
}

static const ZxClass wave_output_class = {"PCM output", close_wave_output, NULL};

/* The open output of MEDIA, an element's state or what a context keeps. */
static WaveOutput *wave_output(ZxRuntime *r, ZxValue media, double rate) {
  WaveOutput *out = zx_userdata_data(field(r, media, "output"), &wave_output_class);
  if (out) {
    return out;
  }
  out = calloc(1, sizeof *out);
  if (!out) {
    zx_error("out of memory");
  }
  out->library = dlopen("libpulse-simple.so.0", RTLD_NOW | RTLD_LOCAL);
  if (out->library) {
    pa_simple *(*open_stream)(const char *, const char *, pa_stream_direction_t,
                              const char *, const char *, const pa_sample_spec *,
                              const pa_channel_map *, const pa_buffer_attr *, int *) =
        dlsym(out->library, "pa_simple_new");
    out->close = dlsym(out->library, "pa_simple_free");
    out->write = dlsym(out->library, "pa_simple_write");
    out->drain = dlsym(out->library, "pa_simple_drain");
    if (open_stream && out->close && out->write && out->drain) {
      pa_sample_spec spec = {PA_SAMPLE_FLOAT32NE, (uint32_t)rate, 2};
      pa_buffer_attr attrs = {UINT32_MAX, 38400, 0, UINT32_MAX, UINT32_MAX};
      out->stream = open_stream(NULL, "Ziran", PA_STREAM_PLAYBACK, NULL, "HTML media",
                                &spec, NULL, &attrs, NULL);
    }
  }
  if (!out->stream) {
    close_wave_output(out);
    return NULL;
  }
  put(r, media, "output", zx_userdata(r, &wave_output_class, out, zx_void()));
  return out;
}

static ZxValue wave_step(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)args;
  (void)count;
  Node *node = unwrap(fn.heap->items[0]);
  ZxValue media = node->media;
  if (!zx_same_value(field(r, media, "scheduled"), fn)) {
    return zx_void();
  }
  put(r, media, "scheduled", zx_void());
  double duration = field(r, media, "duration").number;
  if (node->media_time >= duration) {
    if (attribute(node, "loop")) {
      node->media_time = 0;
    } else {
      WaveOutput *out = zx_userdata_data(field(r, media, "output"), &wave_output_class);
      if (out) {
        out->drain(out->stream, NULL);
      }
      pause_capture(r, node);
      put(r, media, "ended", zx_boolean(1));
      queue_event(r, node->self, new_event(r, "Event", "timeupdate"));
      queue_event(r, node->self, new_event(r, "Event", "pause"));
      queue_event(r, node->self, new_event(r, "Event", "ended"));
      return zx_void();
    }
  }
  int player = has_player(r, node);
  double until = player ? player_until(r, node) : duration;
  if (until < duration && until - node->media_time < 0.001) {
    /* The media has not come in yet: media_resume goes on from here. */
    if (field(r, media, "readyState").number > 2) {
      put(r, media, "readyState", zx_number(2));
      queue_event(r, node->self, new_event(r, "Event", "waiting"));
    }
    return zx_void();
  }
  ZxValue tracks = field(r, media, "audioTracks");
  int heard = tracks.heap->length &&
              zx_truth(field(r, tracks.heap->items[0], "enabled")) &&
              !zx_truth(field(r, media, "muted"));
  double rate = field(r, media, "playbackRate").number;
  double volume = heard ? field(r, media, "volume").number : 0;
  double offset = node->media_time * 48000;
  double frames = fmin(until, duration) * 48000;
  size_t n =
      rate > 0 ? (size_t)fmax(1, fmin(960, ceil((frames - offset) / rate))) : 960;
  if (volume && rate) {
    float samples[1920];
    int kind;
    size_t length;
    ZxValue sound = player ? ask_player(r, node, "sound", zx_number(offset),
                                        zx_number(n), zx_number(rate))
                           : zx_void();
    if (player && sound.type == ZX_VOID) {
      player_broken(r, node);
      return zx_void();
    }
    const float *mixed = player ? zx_numeric_elements(sound, &kind, &length) : NULL;
    for (size_t i = 0; mixed && i < 2 * n; i++) {
      samples[i] = volume * mixed[i];
    }
    for (int ch = 0; !player && ch < 2; ch++) {
      ZxValue planes =
          audio_buffer_data(r, field(r, media, "wave")).heap->items[BUFFER_PLANES];
      const float *plane = zx_numeric_elements(
          planes.heap->items[ch && planes.heap->length > 1], &kind, &length);
      for (size_t i = 0; i < n; i++) {
        samples[2 * i + ch] =
            volume * plane[(size_t)fmin(length - 1, offset + i * rate)];
      }
    }
    AudioRing *ring = zx_userdata_data(field(r, media, "audioNode"), &audio_ring_class);
    for (size_t i = 0; ring && i < n; i++) {
      audio_ring_write(ring, samples + 2 * i);
    }
    WaveOutput *out = ring ? NULL : wave_output(r, media, 48000);
    if (ring) {
      /* An audio graph plays it. */
    } else if (!out ||
               out->write(out->stream, samples, n * 2 * sizeof(float), NULL) < 0) {
      settle_play(r, node, "NotSupportedError");
      pause_capture(r, node);
      fire_event(r, node, "onerror", 0, 0);
      return zx_void();
    }
  }
  if (field(r, media, "playPromises").type == ZX_ARRAY) {
    queue_event(r, node->self, new_event(r, "Event", "playing"));
    settle_play(r, node, NULL);
  }
  media_advance(r, node, fmin(duration, (offset + n * rate) / 48000));
  if (player && element_in(node, "video") && !player_picture(r, node)) {
    player_broken(r, node);
    return zx_void();
  }
  put(r, media, "scheduled", fn);
  /* The clock keeps its pace when a step took long, up to a point. */
  double now = monotonic_ms(), due = field(r, media, "due").number + n / 48.0;
  due = due < now - 200 ? now : due;
  put(r, media, "due", zx_number(due));
  queue_task(r, fn, zx_array(r, NULL, 0), fmax(0, due - now), 0, 0);
  return zx_void();
}

static void start_wave(ZxRuntime *r, Node *node) {
  if (zx_truth(field(r, node->media, "ended"))) {
    node->media_time = 0;
  }
  put(r, node->media, "ended", zx_boolean(0));
  ZxValue task = zx_native_closure(r, wave_step, &node->self, 1);
  put(r, node->media, "scheduled", task);
  put(r, node->media, "due", zx_number(monotonic_ms()));
  queue_task(r, task, zx_array(r, NULL, 0), 0, 0, 0);
}
