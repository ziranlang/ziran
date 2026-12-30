/* Text tracks are independent of playback codecs. A declarative track belongs
 * to its <track> element, while addTextTrack creates a script-owned track. */
#include "dom_text_tracks.h"
#include "dom_av_tracks.h"

static ZxValue vtt_cue(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  if (count < 3 || args[0].type != ZX_NUMBER || args[1].type != ZX_NUMBER ||
      isnan(args[0].number) || isnan(args[1].number)) {
    dom_exception(r, "TypeError", "invalid cue times");
  }
  (void)fn;
  ZxValue cue = webidl_target(r, HOST_VTT_CUE_KEY, "VTTCue", own_fields(r),
                              class_prototype(r, class_fields(r), "VTTCue"));
  put(r, cue, "vertical", zx_utf8(r, ""));
  put(r, cue, "startTime", args[0]);
  put(r, cue, "endTime", args[1]);
  put(r, cue, "text", zx_text(r, args[2]));
  put(r, cue, "id", zx_utf8(r, ""));
  put(r, cue, "pauseOnExit", zx_boolean(0));
  put(r, cue, "track", zx_null());
  put(r, cue, "snapToLines", zx_boolean(1));
  put(r, cue, "align", zx_utf8(r, "center"));
  put(r, cue, "size", zx_number(100));
  put(r, cue, "line", zx_utf8(r, "auto"));
  put(r, cue, "position", zx_utf8(r, "auto"));
  return cue;
}

static void update_active_cues(ZxRuntime *r, ZxValue track, double time) {
  ZxValue data = text_track_data(r, track);
  ZxValue cues = field(r, data, "cues"), active = field(r, data, "activeCues");
  int disabled = zx_same_value(field(r, data, "mode"), zx_utf8(r, "disabled"));
  /* Both lists are ordered by cue start time. Keep activeCues live and queue
   * transitions only when membership actually changes. */
  int changed = 0;
  ZxValue next = zx_array(r, NULL, 0);
  ZxRoots keep = {r->roots, &next, 1};
  r->roots = &keep;
  for (size_t i = 0; !disabled && i < cues.heap->length; i++) {
    ZxValue cue = cues.heap->items[i];
    if (field(r, cue, "startTime").number <= time &&
        field(r, cue, "endTime").number > time) {
      push(r, next, cue);
    }
  }
  for (int entering = 0; entering <= 1; entering++) {
    ZxValue from = entering ? next : active, other = entering ? active : next;
    for (size_t i = 0; i < from.heap->length; i++) {
      ZxValue cue = from.heap->items[i];
      size_t j = 0;
      while (j < other.heap->length && !zx_same_value(other.heap->items[j], cue)) {
        j++;
      }
      if (j == other.heap->length) {
        queue_event(r, cue, new_event(r, "Event", entering ? "enter" : "exit"));
        changed = 1;
      }
    }
  }
  active.heap->length = 0;
  for (size_t i = 0; i < next.heap->length; i++) {
    push(r, active, next.heap->items[i]);
  }
  if (changed) {
    queue_event(r, track, new_event(r, "Event", "cuechange"));
    Node *owner = unwrap(field(r, data, "owner"));
    if (element_in(owner, "track")) {
      queue_event(r, owner->self, new_event(r, "Event", "cuechange"));
    }
  }
  r->roots = keep.parent;
}

static ZxValue edit_cue(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  if (!count || args[0].type != ZX_OBJECT) {
    dom_exception(r, "TypeError", "text track cue required");
  }
  ZxValue track = fn.heap->items[0], cues = field(r, text_track_data(r, track), "cues"),
          cue = args[0];
  (void)webidl_state(r, hidden_state(r, cue), HOST_VTT_CUE_KEY);
  ZxValue prev = field(r, cue, "track");
  Node *owner = unwrap(fn.heap->items[1]);
  if (element_in(owner, "track") && parent(owner)) {
    owner = parent(owner);
  }
  if (zx_truth(fn.heap->items[2])) {
    if (prev.type != ZX_OBJECT || prev.heap != track.heap) {
      dom_exception(r, "NotFoundError", "cue not on this track");
    }
    for (size_t i = 0; i < cues.heap->length; i++) {
      if (cues.heap->items[i].heap == cue.heap) {
        remove_index(cues, i);
        break;
      }
    }
    put(r, cue, "track", zx_null());
  } else {
    if (prev.type == ZX_OBJECT) {
      zx_call(r, field(r, prev, "removeCue"), &cue, 1);
    }
    ZxValue start = field(r, cue, "startTime"), end = field(r, cue, "endTime");
    if (start.type != ZX_NUMBER || end.type != ZX_NUMBER) {
      dom_exception(r, "TypeError", "invalid text track cue");
    }
    size_t i = cues.heap->length;
    push(r, cues, cue);
    while (i) {
      ZxValue other = cues.heap->items[i - 1];
      double earlier = field(r, other, "startTime").number;
      if (earlier < start.number || (earlier == start.number &&
                                     field(r, other, "endTime").number >= end.number)) {
        break;
      }
      cues.heap->items[i] = other;
      i--;
    }
    cues.heap->items[i] = cue;
    put(r, cue, "track", track);
  }
  update_active_cues(r, track, owner->media_time);
  return zx_void();
}

static ZxValue create_track(ZxRuntime *r, Node *node, ZxValue kind, ZxValue label,
                            ZxValue language, int scripted) {
  ZxValue data = own_fields(r);
  ZxValue track = webidl_target(r, HOST_TEXT_TRACK_KEY, "TextTrack", data,
                                class_prototype(r, class_fields(r), "TextTrack"));
  put(r, data, "owner", node->self);
  define_hidden(r, track, "inBandMetadataTrackDispatchType", zx_utf8(r, ""), 0);
  put(r, track, "kind", kind);
  put(r, track, "label", label);
  put(r, track, "language", language);
  put(r, data, "mode", zx_utf8(r, scripted ? "hidden" : "disabled"));
  ZxValue cues = zx_array(r, NULL, 0), active = zx_array(r, NULL, 0);
  put(r, data, "cues", cues);
  put(r, data, "activeCues", active);
  put(r, data, "cueView", track_list_view(r, cues));
  put(r, data, "activeView", track_list_view(r, active));
  const char *id = scripted ? NULL : attribute(node, "id");
  put(r, track, "id", zx_utf8(r, id ? id : ""));
  for (int i = 0; i < 2; i++) {
    ZxValue captures[] = {track, node->self, zx_boolean(i)};
    put(r, track, i ? "removeCue" : "addCue",
        zx_native_closure(r, edit_cue, captures, 3));
  }
  return track;
}

static ZxValue element_track(ZxRuntime *r, Node *node) {
  const char *kind = attribute(node, "kind"), *label = attribute(node, "label"),
             *lang = attribute(node, "srclang");
  if (!kind) {
    kind = "subtitles";
  } else if (!token_in("subtitles captions descriptions chapters metadata", kind)) {
    kind = "metadata";
  }
  if (node->media.type == ZX_VOID) {
    node->media =
        create_track(r, node, zx_utf8(r, kind), zx_utf8(r, label ? label : ""),
                     zx_utf8(r, lang ? lang : ""), 0);
  } else {
    const char *id = attribute(node, "id");
    put(r, node->media, "id", zx_utf8(r, id ? id : ""));
    put(r, node->media, "kind", zx_utf8(r, kind));
    put(r, node->media, "label", zx_utf8(r, label ? label : ""));
    put(r, node->media, "language", zx_utf8(r, lang ? lang : ""));
  }
  return node->media;
}

static ZxValue media_tracks(ZxRuntime *r, Node *node) {
  ZxValue tracks = field(r, node->media, "textTracks"),
          scripted = field(r, node->media, "scripted");
  tracks.heap->length = 0;
  for (Node *n = first(node); n; n = next(n)) {
    if (element_in(n, "track")) {
      push(r, tracks, element_track(r, n));
    }
  }
  for (size_t i = 0; i < scripted.heap->length; i++) {
    push(r, tracks, scripted.heap->items[i]);
  }
  return tracks;
}

static ZxValue read_media(ZxRuntime *, Node *, const char *);
#include "dom_media_state.h"

static void pause_capture(ZxRuntime *, Node *);

static void track_membership(ZxRuntime *r, Node *owner, Node *child, int added) {
  if (!element_in(owner, "audio video") || !element_in(child, "track")) {
    return;
  }
  if (added) {
    request_track(r, child, 0);
  } else if (child->track_state == 1) {
    child->track_generation++;
    child->track_state = 0;
  }
  if (owner->media.type != ZX_OBJECT) {
    return;
  }
  ZxValue list = field(r, owner->media, "trackList");
  if (list.type == ZX_USERDATA) {
    ZxValue event = new_event(r, "TrackEvent", added ? "addtrack" : "removetrack");
    set_part(r, event, "track", element_track(r, child));
    queue_event(r, list, event);
  }
}

static int load_media(ZxRuntime *, Node *, Node *, const char *);
static void start_wave(ZxRuntime *, Node *);
static void wave_track(ZxRuntime *, Node *, int);
static void media_seek(ZxRuntime *, Node *, double);
static void settle_play(ZxRuntime *, Node *, const char *);

static ZxValue ask_player(ZxRuntime *, Node *, const char *, ZxValue, ZxValue, ZxValue);
static ZxValue media_library(ZxRuntime *, Node *, const char *);

static int media_playable(ZxRuntime *, Node *);

static void clear_wave(ZxRuntime *r, Node *node) {
  wave_track(r, node, 0);
  if (field(r, node->media, "player").type != ZX_VOID) {
    ask_player(r, node, "close", zx_void(), zx_void(), zx_void());
    put(r, node->media, "player", zx_void());
  }
  put(r, node->media, "videoWidth", zx_void());
  put(r, node->media, "videoHeight", zx_void());
  put(r, node->media, "wave", zx_void());
  put(r, node->media, "seekTask", zx_void());
  put(r, node->media, "seeking", zx_boolean(0));
  put(r, node->media, "ended", zx_boolean(0));
  put(r, node->media, "currentSrc", zx_utf8(r, ""));
}

/* Tells that NODE gives up what it had. */
static void media_emptied(ZxRuntime *r, Node *node) {
  int network = (int)field(r, node->media, "networkState").number;
  if (network == 1 || network == 2) {
    queue_event(r, node->self, new_event(r, "Event", "abort"));
  }
  if (network != 0) {
    queue_event(r, node->self, new_event(r, "Event", "emptied"));
  }
}

/* Tries SOURCE and the source elements after it until one loads or is on its way. */
static void media_sources(ZxRuntime *r, Node *node, Node *source) {
  int candidates = source && source != first(node);
  for (Node *n = source; n; n = next(n)) {
    if (!element_in(n, "source")) {
      continue;
    }
    if (!candidates++) {
      put(r, node->media, "networkState", zx_number(2));
      queue_event(r, node->self, new_event(r, "Event", "loadstart"));
    }
    if (load_media(r, node, n, attribute(n, "src"))) {
      return;
    }
    queue_event(r, n->self, new_event(r, "Event", "error"));
  }
  put(r, node->media, "networkState", zx_number(candidates ? 3 : 0));
}

static void media_error(ZxRuntime *, Node *, int, const char *);

static void media_failed(ZxRuntime *r, Node *node) {
  media_error(r, node, 4, "No supported media source");
  fire_event(r, node, "onerror", 0, 0);
}

static ZxValue media_load(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)args;
  (void)count;
  Node *node = unwrap(fn.heap->items[0]);
  if (field(r, node->media, "loadId").number != fn.heap->items[1].number) {
    return zx_void();
  }
  const char *src = attribute(node, "src");
  if (!src) {
    media_sources(r, node, first(node));
    return zx_void();
  }
  put(r, node->media, "networkState", zx_number(2));
  fire_event(r, node, "onloadstart", 0, 0);
  if (field(r, node->media, "loadId").number != fn.heap->items[1].number) {
    return zx_void();
  }
  if (!load_media(r, node, NULL, attribute(node, "src"))) {
    media_failed(r, node);
  }
  return zx_void();
}

static ZxValue media_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  Node *node = unwrap(fn.heap->items[0]);
  char name[64];
  member_name(fn.heap->items[1], name);
  if (!strcmp(name, "getStartDate")) {
    /* Neither an empty resource nor a canvas stream has a wall-clock offset. */
    ZxValue create = language_value(r, host_state(r).heap->items[0],
                                    zx_utf8(r, "(value => new Date(value))"));
    ZxValue offset = zx_number(NAN);
    return zx_call(r, create, &offset, 1);
  }
  if (!strcmp(name, "fastSeek")) {
    if (!count || args[0].type != ZX_NUMBER || !isfinite(args[0].number)) {
      dom_exception(r, "TypeError", "invalid seek position");
    }
    if (media_playable(r, node)) {
      media_seek(r, node, args[0].number);
    }
    return zx_void();
  }
  if (!strcmp(name, "canPlayType")) {
    if (!count) {
      dom_exception(r, "TypeError", "media type required");
    }
    char *type = zx_to_utf8(r, args[0]);
    const char *name = type + strspn(type, " \t\r\n\f");
    if (!strncasecmp(name, "video/webm", 10) || !strncasecmp(name, "audio/webm", 10)) {
      free(type);
      ZxValue given = zx_text(r, args[0]);
      return zx_call(r, media_library(r, node, "canPlay"), &given, 1);
    }
    char *params = strchr(type, ';');
    if (params) {
      *params++ = 0;
    }
    const char *result = "";
    if (!strcasecmp(type, "audio/wav") || !strcasecmp(type, "audio/x-wav") ||
        !strcasecmp(type, "audio/wave")) {
      if (!params) {
        result = "maybe";
      } else {
        params += strspn(params, " \t");
        if (!strcasecmp(params, "codecs=\"1\"") || !strcasecmp(params, "codecs=1")) {
          result = "probably";
        }
      }
    }
    free(type);
    return zx_utf8(r, result);
  }
  if (!strcmp(name, "load")) {
    pause_capture(r, node);
    clear_wave(r, node);
    media_emptied(r, node);
    ZxValue gen = zx_number(field(r, node->media, "loadId").number + 1);
    put(r, node->media, "loadId", gen);
    /* Resource selection starts at NETWORK_NO_SOURCE. With no metadata,
     * currentTime still holds the requested default playback position. */
    if (field(r, node->media, "readyState").number != 0) {
      node->media_time = 0;
    }
    put(r, node->media, "readyState", zx_number(0));
    put(r, node->media, "frame", zx_void());
    put(r, node->media, "played", zx_array(r, NULL, 0));
    put(r, node->media, "duration", zx_number(NAN));
    put(r, node->media, "playbackRate", field(r, node->media, "defaultPlaybackRate"));
    put(r, node->media, "presented", zx_number(0));
    put(r, node->media, "networkState", zx_number(3));
    put(r, node->media, "error", zx_null());
    ZxValue pair[] = {node->self, gen};
    queue_task(r, zx_native_closure(r, media_load, pair, 2), zx_array(r, NULL, 0), 0, 0,
               0);
    return zx_void();
  }
  if (!count) {
    dom_exception(r, "TypeError", "track kind required");
  }
  char kind[64];
  member_name(args[0], kind);
  if (!token_in("subtitles captions descriptions chapters metadata", kind)) {
    dom_exception(r, "TypeError", "invalid kind");
  }
  ZxValue empty = zx_utf8(r, "");
  ZxValue track =
      create_track(r, node, args[0], count > 1 ? zx_text(r, args[1]) : empty,
                   count > 2 ? zx_text(r, args[2]) : empty, 1);
  push(r, field(r, node->media, "scripted"), track);
  media_tracks(r, node);
  ZxValue list = read_media(r, node, "textTracks");
  ZxValue event = new_event(r, "TrackEvent", "addtrack");
  set_part(r, event, "track", track);
  queue_event(r, list, event);
  queue_event(r, list, new_event(r, "Event", "change"));
  return track;
}

static ZxValue read_media(ZxRuntime *r, Node *node, const char *name) {
  if (node->media.type == ZX_VOID) {
    node->media = zx_object(r, NULL, NULL, 0);
    const char *lists[] = {"audioTracks", "videoTracks", "textTracks", "scripted",
                           "played"};
    for (size_t i = 0; i < sizeof lists / sizeof *lists; i++) {
      put(r, node->media, lists[i], zx_array(r, NULL, 0));
    }
    put(r, node->media, "networkState", zx_number(0));
    put(r, node->media, "readyState", zx_number(0));
    put(r, node->media, "paused", zx_boolean(1));
    put(r, node->media, "error", zx_null());
    put(r, node->media, "duration", zx_number(NAN));
    put(r, node->media, "currentSrc", zx_utf8(r, ""));
    put(r, node->media, "loadId", zx_number(0));
    put(r, node->media, "srcObject", zx_null());
    put(r, node->media, "presented", zx_number(0));
    put(r, node->media, "nextCallback", zx_number(0));
    put(r, node->media, "volume", zx_number(1));
    put(r, node->media, "playbackRate", zx_number(1));
    put(r, node->media, "defaultPlaybackRate", zx_number(1));
    put(r, node->media, "preservesPitch", zx_boolean(1));
    put(r, node->media, "muted", zx_boolean(attribute(node, "muted") != NULL));
    put(r, node->media, "seeking", zx_boolean(0));
    put(r, node->media, "ended", zx_boolean(0));
  }
  if (token_in("buffered played seekable", name)) {
    return media_ranges(r, node, name);
  }
  if (!strcmp(name, "remote")) {
    return remote_playback(r, node);
  }
  if (!strcmp(name, "disableRemotePlayback")) {
    return zx_boolean(attribute(node, "disableremoteplayback") != NULL);
  }
  if (!strcmp(name, "currentTime")) {
    return zx_number(node->media_time);
  }
  if (token_in("audioTracks videoTracks", name)) {
    return playback_list(r, node, !strcmp(name, "videoTracks"));
  }
  if (!strcmp(name, "textTracks")) {
    ZxValue list = field(r, node->media, "trackList");
    if (list.type == ZX_VOID) {
      list = track_list_view(r, node->self);
      put(r, node->media, "trackList", list);
    }
    return list;
  }
  if (token_in("addTextTrack load canPlayType fastSeek getStartDate", name)) {
    ZxValue pair[] = {node->self, zx_utf8(r, name)};
    return zx_native_closure(r, media_method, pair, 2);
  }
  return field(r, node->media, name);
}

/* Runs the resource selection algorithm as load() does. */
static void media_select(ZxRuntime *r, Node *node) {
  (void)read_media(r, node, "paused");
  ZxValue pair[] = {node->self, zx_utf8(r, "load")};
  media_method(r, zx_native_closure(r, media_method, pair, 2), NULL, 0);
}
