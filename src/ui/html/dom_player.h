static unsigned char *codec_bytes(ZxRuntime *, ZxValue, size_t *);

/* Media that library/media.js reads: WebM files and media sources. It says which
 * picture and which sound belong to a moment. The element's clock runs in dom_wave.h.
 */
static Node *media_page(ZxRuntime *r, Node *node) {
  Node *doc = zx_userdata_data(field(r, node->self, "ownerDocument"), &node_class);
  return doc && doc->window.type == ZX_USERDATA ? doc : active_page(r);
}

static ZxValue media_library(ZxRuntime *r, Node *node, const char *name) {
  return field(r, library_value(r, media_page(r, node), "_media"), name);
}

/* Asks the player of NODE for NAME. Void if its media cannot be decoded. */
static ZxValue ask_player(ZxRuntime *r, Node *node, const char *name, ZxValue one,
                          ZxValue two, ZxValue three) {
  ZxValue args[] = {field(r, node->media, "player"), zx_utf8(r, name), one, two, three};
  return zx_call(r, media_library(r, node, "ask"), args, 5);
}

static int has_player(ZxRuntime *r, Node *node) {
  return field(r, node->media, "player").type != ZX_VOID;
}

/* Up to when NODE can play from where it is, or a negative number. */
static double player_until(ZxRuntime *r, Node *node) {
  return ask_player(r, node, "until", zx_number(node->media_time), zx_void(), zx_void())
      .number;
}

/* Shows the picture of the moment, if it is another one. 0 if it cannot be decoded. */
static int player_picture(ZxRuntime *r, Node *node) {
  ZxValue media = node->media;
  ZxValue picture =
      ask_player(r, node, "picture", zx_number(node->media_time), zx_void(), zx_void());
  if (picture.type != ZX_ARRAY) {
    return picture.type != ZX_VOID;
  }
  int w = (int)picture.heap->items[0].number, h = (int)picture.heap->items[1].number;
  size_t size;
  const unsigned char *from = codec_bytes(r, picture.heap->items[2], &size);
  ZxValue frame = canvas_new(r, CANVAS_BITMAP, NULL, w, h);
  Canvas *canvas = zx_userdata_data(frame, &canvas_class);
  raster.surface_flush(canvas->surface);
  unsigned char *to = raster.image_surface_get_data(canvas->surface);
  int stride = raster.image_surface_get_stride(canvas->surface);
  for (int y = 0; y < h; y++) {
    uint32_t *line = (uint32_t *)(to + (size_t)y * stride);
    const unsigned char *p = from + (size_t)y * w * 4;
    for (int x = 0; x < w; x++, p += 4) {
      line[x] = 255u << 24 | (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
    }
  }
  raster.surface_mark_dirty(canvas->surface);
  put(r, media, "frame", frame);
  double ordinal = field(r, media, "presented").number + 1;
  put(r, media, "presented", zx_number(ordinal));
  video_callbacks(r, node, frame, video_now(r), ordinal);
  return 1;
}

static void media_error(ZxRuntime *r, Node *node, int code, const char *message) {
  settle_play(r, node, code == 4 ? "NotSupportedError" : "AbortError");
  put(r, node->media, "paused", zx_boolean(1));
  ZxValue error = zx_object(r, NULL, NULL, 0);
  link_parent(r, error, class_prototype(r, class_fields(r), "MediaError"));
  define_hidden(r, error, "code", zx_number(code), 0);
  define_hidden(r, error, "message", zx_utf8(r, message), 0);
  put(r, node->media, "error", error);
  put(r, node->media, "networkState", zx_number(code == 4 ? 3 : 1));
}

static void player_broken(ZxRuntime *r, Node *node) {
  disconnect_capture(r, node);
  media_error(r, node, 3, "The media could not be decoded.");
  queue_event(r, node->self, new_event(r, "Event", "error"));
}

/* Plays the WebM file in BYTES. 0 if it has nothing that can be decoded. */
static int open_player(ZxRuntime *r, Node *node, ZxValue url, ZxValue bytes) {
  ZxValue pair[] = {bytes, node->self};
  ZxValue player = zx_call(r, media_library(r, node, "open"), pair, 2);
  if (player.type != ZX_OBJECT) {
    return 0;
  }
  ZxValue media = node->media;
  put(r, media, "player", player);
  put(r, media, "currentSrc", url);
  put(r, media, "duration", field(r, player, "duration"));
  node->media_time = fmin(node->media_time, field(r, player, "duration").number);
  int video = element_in(node, "video");
  if (video && !player_picture(r, node)) {
    put(r, media, "player", zx_void());
    return 0;
  }
  int locked = zx_truth(ask_player(r, node, "locked", zx_void(), zx_void(), zx_void()));
  video = field(r, media, "frame").type != ZX_VOID;
  put(r, media, "networkState", zx_number(1));
  put(r, media, "readyState", zx_number(locked ? 1 : 4));
  if (field(r, player, "sound").type == ZX_FUNCTION) {
    wave_track(r, node, 1);
  }
  const char *names[] = {"durationchange", "resize",        "loadedmetadata",
                         "progress",       "suspend",       "loadeddata",
                         "canplay",        "canplaythrough"};
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    if ((i != 1 || video) && (i < 5 || !locked)) {
      queue_event(r, node->self, new_event(r, "Event", names[i]));
    }
  }
  if (!zx_truth(field(r, media, "paused"))) {
    start_wave(r, node);
  }
  return 1;
}

static int is_media_source(ZxRuntime *r, ZxValue value) {
  if (value.type != ZX_OBJECT || !library_runs(r, active_page(r))) {
    return 0;
  }
  ZxValue test = field(r, library_value(r, active_page(r), "_media"), "isSource");
  return zx_truth(zx_call(r, test, &value, 1));
}

/* Plays the MediaSource that URL stands for. -1 if that is not one. */
static int attach_source(ZxRuntime *r, Node *node, ZxValue url, ZxValue source) {
  if (!is_media_source(r, source)) {
    return -1;
  }
  ZxValue pair[] = {source, node->self};
  ZxValue player = zx_call(r, media_library(r, node, "attach"), pair, 2);
  if (player.type != ZX_OBJECT) {
    return 0;
  }
  put(r, node->media, "player", player);
  put(r, node->media, "currentSrc", url);
  put(r, node->media, "networkState", zx_number(2));
  return 1;
}

/* What library/media.js reads and changes: media(element, name[, value]). */
static ZxValue media_field(ZxRuntime *r, const ZxValue *args, size_t count) {
  Node *node = unwrap(args[0]);
  char name[64];
  member_name(args[1], name);
  if (count > 2) {
    put(r, node->media, name, args[2]);
    return zx_void();
  }
  return read_media(r, node, name);
}

/* media go(element): more media is there, so that the element can go on. */
static void media_resume(ZxRuntime *r, Node *node) {
  ZxValue media = node->media, seek = field(r, media, "seekTask");
  if (!has_player(r, node)) {
    return;
  }
  if (seek.type == ZX_FUNCTION) {
    queue_task(r, seek, zx_array(r, NULL, 0), 0, 0, 0);
  } else if (!player_picture(r, node)) {
    player_broken(r, node);
    return;
  }
  if (!zx_truth(field(r, media, "paused")) &&
      field(r, media, "scheduled").type == ZX_VOID) {
    start_wave(r, node);
  }
}

static ZxValue time_ranges(ZxRuntime *r, ZxValue list) {
  return webidl_instance(r, HOST_TIME_RANGES_KEY, "TimeRanges", list,
                         class_prototype(r, class_fields(r), "TimeRanges"));
}
