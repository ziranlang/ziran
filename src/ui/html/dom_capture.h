/* Canvas tracks share a live source, but each clone owns its settings,
 * constraints, enabled state and last captured bitmap. */
static ZxValue media_private(ZxRuntime *r, ZxValue value, int key) {
  return webidl_state(r, hidden_state(r, value), key);
}

static ZxValue track_data(ZxRuntime *r, ZxValue track) {
  return media_private(r, track, HOST_MEDIA_TRACK_KEY);
}

static ZxValue media_id(ZxRuntime *r) {
  char id[37];
  random_id(id);
  return zx_utf8(r, id);
}

static ZxValue capture_ctor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  dom_exception(r, "TypeError", "media constructors require new");
}

static ZxValue constraint_error(ZxRuntime *r, ZxValue ctor, ZxValue name,
                                ZxValue message) {
  ZxValue data[] = {message, zx_utf8(r, "OverconstrainedError"), zx_number(0), name};
  return exception_instance(r, ctor, "OverconstrainedError", data, 4);
}

static ZxValue capture_range(ZxRuntime *r, double min, double max) {
  ZxValue out = zx_object(r, NULL, NULL, 0);
  put(r, out, "max", zx_number(max));
  put(r, out, "min", zx_number(min));
  return out;
}

static ZxValue canvas_dimensions_record(ZxRuntime *r, double width, double height,
                                        double rate, int caps) {
  ZxValue out = zx_object(r, NULL, NULL, 0);
  put(r, out, "aspectRatio",
      caps ? capture_range(r, 1 / height, width) : zx_number(width / height));
  put(r, out, "frameRate", caps ? capture_range(r, 0, rate) : zx_number(rate));
  put(r, out, "height", caps ? capture_range(r, 1, height) : zx_number(height));
  put(r, out, "width", caps ? capture_range(r, 1, width) : zx_number(width));
  return out;
}

/* Convert dictionaries once, in Web IDL order. A lone ideal is returned as
 * its short form by getConstraints(). Advanced bare values are mandatory. */
static const char *const capture_keys[] = {"aspectRatio", "facingMode", "frameRate",
                                           "height", "width"};

static ZxValue capture_options(ZxRuntime *r, ZxValue input, int advanced) {
  ZxValue out = zx_object(r, NULL, NULL, 0);
  if (input.type == ZX_VOID || input.type == ZX_NULL) {
    return out;
  }
  if (!webidl_object(input)) {
    dom_exception(r, "TypeError", "expected a constraint dictionary");
  }
  for (size_t i = 0; i < 5; i++) {
    const char *name = capture_keys[i];
    if (i == 1) {
      /* A canvas isn't a display surface. Convert this member during dictionary
       * access, but don't expose it as a constraint on a canvas track. */
      ZxValue surface = field(r, input, "displaySurface");
      if (surface.type != ZX_VOID) {
        (void)exception_text(r, surface);
      }
    }
    ZxValue v = field(r, input, name);
    if (v.type == ZX_VOID) {
      continue;
    }
    if (v.type == ZX_OBJECT) {
      ZxValue range = zx_object(r, NULL, NULL, 0);
      const char *parts[] = {"exact", "ideal", "max", "min"};
      for (int j = 0; j < (i == 1 ? 2 : 4); j++) {
        ZxValue bound = field(r, v, parts[j]);
        if (bound.type == ZX_VOID) {
          continue;
        }
        if (i == 1) {
          bound = bound.type == ZX_ARRAY ? clone_value(r, bound) : zx_text(r, bound);
        } else {
          bound = i >= 3 ? zx_number(webidl_uint32(r, bound)) : webidl_number(r, bound);
        }
        put(r, range, parts[j], bound);
      }
      if (!range.heap->length) {
        continue;
      }
      ZxValue ideal = field(r, range, "ideal");
      v = range.heap->length == 1 && ideal.type != ZX_VOID && !advanced ? ideal : range;
    } else if (i == 1) {
      v = v.type == ZX_ARRAY ? clone_value(r, v) : zx_text(r, v);
    } else {
      v = i >= 3 ? zx_number(webidl_uint32(r, v)) : webidl_number(r, v);
    }
    put(r, out, name, v);
  }
  if (!advanced) {
    ZxValue more = field(r, input, "advanced");
    if (more.type != ZX_VOID) {
      if (more.type != ZX_ARRAY) {
        dom_exception(r, "TypeError", "expected advanced constraint sets");
      }
      ZxValue list = zx_array(r, NULL, 0);
      for (size_t i = 0; i < more.heap->length; i++) {
        push(r, list, capture_options(r, more.heap->items[i], 1));
      }
      put(r, out, "advanced", list);
    }
  }
  return out;
}

typedef struct {
  double min, max, ideal;
} CaptureLimit;

static double capture_limit(CaptureLimit limit, double preferred) {
  return fmin(limit.max, fmax(limit.min, isnan(limit.ideal) ? preferred : limit.ideal));
}

static const char *constrain_capture(ZxRuntime *r, ZxValue options,
                                     CaptureLimit limits[5], int advanced) {
  for (int i = 0; i < 5; i++) {
    const char *name = capture_keys[i];
    ZxValue option = field(r, options, name);
    if (option.type == ZX_VOID) {
      continue;
    }
    CaptureLimit *limit = limits + i;
    int range = option.type == ZX_OBJECT;
    ZxValue exact = range ? field(r, option, "exact") : advanced ? option : zx_void();
    if (i == 1) {
      if (exact.type != ZX_VOID && (exact.type != ZX_ARRAY || exact.heap->length)) {
        return name;
      }
      continue;
    }
    if (range) {
      ZxValue min = field(r, option, "min"), max = field(r, option, "max");
      if (min.type == ZX_NUMBER) {
        limit->min = fmax(limit->min, min.number);
      }
      if (max.type == ZX_NUMBER) {
        limit->max = fmin(limit->max, max.number);
      }
    }
    if (exact.type == ZX_NUMBER) {
      limit->min = fmax(limit->min, exact.number);
      limit->max = fmin(limit->max, exact.number);
    }
    ZxValue ideal = range ? field(r, option, "ideal") : option;
    if (ideal.type == ZX_NUMBER) {
      limit->ideal = ideal.number;
    }
    if (limit->min > limit->max) {
      return name;
    }
  }
  if (limits[4].min / limits[3].max > limits[0].max ||
      limits[4].max / limits[3].min < limits[0].min) {
    return "aspectRatio";
  }
  return NULL;
}

static ZxValue apply_capture_options(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                     size_t count) {
  (void)count;
  ZxValue data = fn.heap->items[0], input = args[0];
  ZxValue options = capture_options(r, input, 0), promise = zx_promise_new(r);
  double w = field(r, data, "width").number, h = field(r, data, "height").number,
         rate = field(r, data, "rate").number;
  CaptureLimit limits[] = {
      {1 / h, w, NAN}, {0, 0, NAN}, {0, rate, NAN}, {1, h, NAN}, {1, w, NAN}};
  const char *error = constrain_capture(r, options, limits, 0);
  if (error) {
    ZxValue ctor = field(r, class_fields(r), "OverconstrainedError");
    zx_promise_reject(r, promise,
                      constraint_error(r, ctor, zx_utf8(r, error),
                                       zx_utf8(r, "No matching capture settings")));
    return promise;
  }
  ZxValue more = field(r, options, "advanced");
  for (size_t i = 0; more.type == ZX_ARRAY && i < more.heap->length; i++) {
    CaptureLimit trial[5];
    memcpy(trial, limits, sizeof limits);
    if (!constrain_capture(r, more.heap->items[i], trial, 1)) {
      memcpy(limits, trial, sizeof limits);
    }
  }
  if (options.heap->length) {
    double ratio = capture_limit(limits[0], w / h);
    double width = capture_limit(limits[4], w), height = capture_limit(limits[3], h);
    if (isnan(limits[3].ideal) && (width / height < ratio || !isnan(limits[4].ideal))) {
      height = capture_limit(limits[3], round(width / ratio));
    }
    if (isnan(limits[4].ideal) && (width / height > ratio || !isnan(limits[3].ideal))) {
      width = capture_limit(limits[4], round(height * ratio));
    }
    put(r, data, "settings",
        canvas_dimensions_record(r, width, height, capture_limit(limits[2], rate), 0));
  }
  put(r, data, "constraints", options);
  zx_promise_resolve(r, promise, zx_void());
  return promise;
}

static ZxValue canvas_frame(ZxRuntime *r, ZxValue data) {
  Canvas *source = canvas_source(r, field(r, data, "canvas"));
  if (!source || !source->width || !source->height ||
      zx_truth(field(r, data, "ended"))) {
    return zx_void();
  }
  ZxValue settings = field(r, data, "settings");
  int w = (int)field(r, settings, "width").number,
      h = (int)field(r, settings, "height").number;
  ZxValue frame = canvas_new(r, CANVAS_BITMAP, NULL, w, h);
  Canvas *target = zx_userdata_data(frame, &canvas_class);
  if (zx_truth(field(r, data, "enabled"))) {
    canvas_draw_image(target, source, 0, 0, source->width, source->height, 0, 0, w, h);
  } else {
    raster.set_source_rgba(target->cr, 0, 0, 0, 1);
    raster.paint(target->cr);
  }
  put(r, data, "frame", frame);
  return frame;
}

static ZxValue capture_fields(ZxRuntime *r, Canvas *canvas) {
  Node *doc = zx_userdata_data(canvas->document, &node_class);
  return doc && doc->window.type == ZX_USERDATA
             ? doc->window.heap->items[0].heap->items[1]
             : class_fields(r);
}

static ZxValue make_canvas_track(ZxRuntime *r, Canvas *canvas, double rate,
                                 ZxValue original) {
  int clone = original.type == ZX_OBJECT;
  ZxValue data = own_fields(r);
  ZxValue fields = capture_fields(r, canvas);
  ZxValue id = media_id(r);
  put(r, data, "id", id);
  put(r, data, "canvas", canvas->owner);
  put(r, data, "kind", zx_utf8(r, "video"));
  put(r, data, "label", clone ? field(r, original, "label") : id);
  put(r, data, "enabled", clone ? field(r, original, "enabled") : zx_boolean(1));
  put(r, data, "ended", clone ? field(r, original, "ended") : zx_boolean(0));
  put(r, data, "muted", zx_boolean(0));
  put(r, data, "contentHint",
      clone ? field(r, original, "contentHint") : zx_utf8(r, ""));
  put(r, data, "width", zx_number(canvas->width));
  put(r, data, "height", zx_number(canvas->height));
  put(r, data, "rate", zx_number(rate));
  put(r, data, "settings",
      clone ? field(r, original, "settings")
            : canvas_dimensions_record(r, canvas->width, canvas->height, rate, 0));
  put(r, data, "constraints",
      clone ? field(r, original, "constraints") : zx_object(r, NULL, NULL, 0));
  const char *name = "CanvasCaptureMediaStreamTrack";
  ZxValue track = webidl_target(r, HOST_MEDIA_TRACK_KEY, name, data,
                                class_prototype(r, fields, name));
  put(r, track, "onended", zx_null());
  put(r, track, "onmute", zx_null());
  put(r, track, "onunmute", zx_null());
  return track;
}

static ZxValue copy_capture_track(ZxRuntime *r, ZxValue track) {
  ZxValue data = track_data(r, track);
  return make_canvas_track(r, canvas_source(r, field(r, data, "canvas")),
                           field(r, data, "rate").number, data);
}

static const char *const track_props[] = {
    "kind", "id", "label", "enabled", "muted", "readyState", "contentHint", "canvas"};

static ZxValue capture_track_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                    size_t count) {
  (void)fn;
  (void)count;
  ZxValue *call = args[1].heap->items, data = track_data(r, call[0]);
  size_t n = args[1].heap->length - 1;
  if (args[0].type == ZX_NUMBER) {
    const char *name = track_props[(int)args[0].number];
    if (!strcmp(name, "readyState")) {
      return zx_utf8(r, zx_truth(field(r, data, "ended")) ? "ended" : "live");
    }
    if (n && !strcmp(name, "enabled")) {
      put(r, data, name, zx_boolean(zx_truth(call[1])));
    }
    if (n && !strcmp(name, "contentHint")) {
      ZxValue hint = zx_text(r, call[1]);
      if (!hint.heap->length || zx_same_value(hint, zx_utf8(r, "motion")) ||
          zx_same_value(hint, zx_utf8(r, "detail")) ||
          zx_same_value(hint, zx_utf8(r, "text"))) {
        put(r, data, name, hint);
      }
    }
    return field(r, data, name);
  }
  char op[64];
  member_name(args[0], op);
  if (!strcmp(op, "clone")) {
    return copy_capture_track(r, call[0]);
  }
  if (!strcmp(op, "stop")) {
    put(r, data, "ended", zx_boolean(1));
    put(r, data, "frame", zx_void());
    canvas_changed(r, canvas_source(r, field(r, data, "canvas")), data);
  } else if (!strcmp(op, "requestFrame")) {
    canvas_frame(r, data);
    canvas_changed(r, canvas_source(r, field(r, data, "canvas")), data);
  } else if (!strcmp(op, "getCapabilities")) {
    return canvas_dimensions_record(r, field(r, data, "width").number,
                                    field(r, data, "height").number,
                                    field(r, data, "rate").number, 1);
  } else if (!strcmp(op, "getSettings")) {
    return clone_value(r, field(r, data, "settings"));
  } else if (!strcmp(op, "getConstraints")) {
    return clone_value(r, field(r, data, "constraints"));
  } else if (!strcmp(op, "applyConstraints")) {
    ZxValue input = n ? call[1] : zx_void(), result;
    if (!zx_protected_call(r, zx_native_closure(r, apply_capture_options, &data, 1),
                           &input, 1, &result)) {
      return zx_promise_reject(r, zx_promise_new(r), result);
    }
    return result;
  }
  return zx_void();
}

static void capture_track_edit(ZxRuntime *r, ZxValue tracks, ZxValue track,
                               int remove) {
  (void)track_data(r, track);
  for (size_t i = 0; i < tracks.heap->length; i++) {
    if (zx_same_value(tracks.heap->items[i], track)) {
      if (remove) {
        remove_index(tracks, i);
      }
      return;
    }
  }
  if (!remove) {
    push(r, tracks, track);
  }
}

static ZxValue capture_stream(ZxRuntime *r, ZxValue proto, ZxValue tracks) {
  ZxValue data = own_fields(r);
  put(r, data, "tracks", tracks);
  put(r, data, "id", media_id(r));
  ZxValue stream = webidl_target(r, HOST_MEDIA_STREAM_KEY, "MediaStream", data, proto);
  put(r, stream, "onaddtrack", zx_null());
  put(r, stream, "onremovetrack", zx_null());
  return stream;
}

static ZxValue construct_capture(ZxRuntime *r, ZxValue ctor, ZxValue args) {
  ZxValue first = args.heap->length ? args.heap->items[0] : zx_void();
  if (zx_truth(ctor.heap->items[0])) {
    if (!args.heap->length) {
      dom_exception(r, "TypeError", "constraint name required");
    }
    return constraint_error(r, ctor, exception_text(r, first),
                            args.heap->length > 1
                                ? exception_text(r, args.heap->items[1])
                                : zx_utf8(r, ""));
  }
  ZxValue list = zx_array(r, NULL, 0);
  if (first.type != ZX_VOID) {
    if (first.type != ZX_ARRAY) {
      first = field(r, media_private(r, first, HOST_MEDIA_STREAM_KEY), "tracks");
    }
    for (size_t i = 0; i < first.heap->length; i++) {
      capture_track_edit(r, list, first.heap->items[i], 0);
    }
  }
  return capture_stream(r, field(r, ctor, "prototype"), list);
}

static ZxValue capture_stream_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                     size_t count) {
  (void)fn;
  (void)count;
  ZxValue *call = args[1].heap->items;
  ZxValue data = media_private(r, call[0], HOST_MEDIA_STREAM_KEY),
          tracks = field(r, data, "tracks");
  char op[64];
  member_name(args[0], op);
  if (!strcmp(op, "id")) {
    return field(r, data, "id");
  }
  ZxValue id = zx_void();
  if (token_in("addTrack removeTrack getTrackById", op)) {
    if (args[1].heap->length < 2) {
      dom_exception(r, "TypeError", "missing track argument");
    }
    if (strcmp(op, "getTrackById")) {
      capture_track_edit(r, tracks, call[1], !strcmp(op, "removeTrack"));
      return zx_void();
    }
    id = zx_text(r, call[1]);
  }
  ZxValue result = zx_array(r, NULL, 0);
  for (size_t i = 0; i < tracks.heap->length; i++) {
    ZxValue track = tracks.heap->items[i], record = track_data(r, track);
    if (!strcmp(op, "active")) {
      if (!zx_truth(field(r, record, "ended"))) {
        return zx_boolean(1);
      }
    } else if (id.type != ZX_VOID) {
      if (zx_same_value(field(r, record, "id"), id)) {
        return track;
      }
    } else if (!strcmp(op, "clone")) {
      push(r, result, copy_capture_track(r, track));
    } else if (!strcmp(op, "getTracks") ||
               zx_same_value(
                   field(r, record, "kind"),
                   zx_utf8(r, !strcmp(op, "getVideoTracks") ? "video" : "audio"))) {
      push(r, result, track);
    }
  }
  if (!strcmp(op, "active")) {
    return zx_boolean(0);
  }
  if (id.type != ZX_VOID) {
    return zx_null();
  }
  if (!strcmp(op, "clone")) {
    return capture_stream(r, class_prototype(r, class_fields(r), "MediaStream"),
                          result);
  }
  return result;
}

static ZxValue canvas_capture_stream(ZxRuntime *r, Canvas *canvas, const ZxValue *args,
                                     size_t count) {
  double rate =
      count && args[0].type != ZX_VOID ? webidl_number(r, args[0]).number : 60;
  if (!isfinite(rate)) {
    dom_exception(r, "TypeError", "invalid frame rate");
  }
  if (rate < 0 || !canvas->width || !canvas->height) {
    dom_exception(r, "NotSupportedError", "invalid capture dimensions or rate");
  }
  ZxValue track = make_canvas_track(r, canvas, rate, zx_void());
  ZxValue fields = capture_fields(r, canvas);
  return capture_stream(r, class_prototype(r, fields, "MediaStream"),
                        zx_array(r, &track, 1));
}

#include "dom_capture_video.h"

static void capture_globals(ZxRuntime *r, ZxValue fields) {
  ZxValue quality = webidl_interface(r, fields, "VideoPlaybackQuality");
  const char *metrics[] = {"creationTime", "totalVideoFrames", "droppedVideoFrames",
                           "corruptedVideoFrames"};
  for (int i = 0; i < 4; i++) {
    webidl_getter(r, quality, metrics[i], quality_member, i);
  }
  ZxValue event = class_prototype(r, fields, "EventTarget");
  ZxValue stream = zx_void();
  for (int error = 0; error <= 1; error++) {
    ZxValue flag = zx_boolean(error),
            ctor = zx_native_closure(r, capture_ctor, &flag, 1);
    const char *name = error ? "OverconstrainedError" : "MediaStream";
    put(r, fields, name, ctor);
    give_prototype(r, ctor, zx_utf8(r, name));
    ZxValue proto = field(r, ctor, "prototype");
    link_parent(r, proto, error ? field(r, exception_class(r), "prototype") : event);
    if (error) {
      webidl_getter(r, proto, "constraint", exception_member, EXCEPTION_SLOTS);
    } else {
      stream = proto;
    }
  }
  const char *stream_ops[] = {
      "id",    "active",       "getTracks", "getVideoTracks", "getAudioTracks",
      "clone", "getTrackById", "addTrack",  "removeTrack"};
  for (int i = 0; i < 9; i++) {
    const char *name = stream_ops[i];
    if (i < 2) {
      webidl_accessor(r, stream, name, capture_stream_member, zx_utf8(r, name));
    } else {
      om_method(r, stream, name, capture_stream_member, zx_utf8(r, name), i >= 6);
    }
  }
  ZxValue track = webidl_interface(r, fields, "MediaStreamTrack");
  ZxValue canvas = webidl_interface(r, fields, "CanvasCaptureMediaStreamTrack");
  link_parent(r, track, event);
  link_parent(r, canvas, track);
  for (int i = 0; i < 8; i++) {
    om_accessor(r, i == 7 ? canvas : track, track_props[i], capture_track_member, i,
                i == 3 || i == 6);
  }
  const char *ops[] = {"clone",           "stop",           "getSettings",
                       "getCapabilities", "getConstraints", "applyConstraints",
                       "requestFrame"};
  for (int i = 0; i < 7; i++) {
    om_method(r, i == 6 ? canvas : track, ops[i], capture_track_member,
              zx_utf8(r, ops[i]), 0);
  }
}
