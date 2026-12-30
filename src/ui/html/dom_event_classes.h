/* The classes of events, whose objects are ordinary ones with a hidden list of values.
 * A window makes a class when a script or an event first needs it.
 *
 * Each part is an attribute, with the value that it has at first after "=". That value
 * also says what the attribute takes: a whole number (0), any number (0.0), a truth
 * value, a text (nothing, or a text after a quote), an object of a class (its name,
 * with "!" if required) or anything (null, undefined). A part without a value is
 * computed. A type ending in [] stores a private sequence for a getter method.
 * For typed scalar fields, ? means nullable and ! means required. */
static const struct {
  const char *name, *parent, *parts, *methods;
} event_classes[] = {
    {"Event", "",
     "type target currentTarget eventPhase bubbles=false cancelable=false "
     "defaultPrevented composed=false timeStamp srcElement returnValue cancelBubble",
     "composedPath initEvent preventDefault stopImmediatePropagation stopPropagation"},
    {"UIEvent", "Event",
     "view=Window detail=0 sourceCapabilities=null which pseudoTarget=null",
     "initUIEvent"},
    {"MouseEvent", "UIEvent",
     "screenX=0.0 screenY=0.0 clientX=0.0 clientY=0.0 ctrlKey=false shiftKey=false "
     "altKey=false metaKey=false button=0 buttons=0 relatedTarget=EventTarget pageX "
     "pageY x y offsetX offsetY movementX=0 movementY=0 fromElement toElement layerX "
     "layerY",
     "getModifierState initMouseEvent"},
    {"PointerEvent", "MouseEvent",
     "pointerId=0 width=1.0 height=1.0 pressure=0.0 tiltX=0 tiltY=0 azimuthAngle=0.0 "
     "altitudeAngle=1.5707963267948966 tangentialPressure=0.0 twist=0 pointerType= "
     "isPrimary=false persistentDeviceId=0 coalescedEvents=PointerEvent[] "
     "predictedEvents=PointerEvent[]",
     "getCoalescedEvents getPredictedEvents"},
    {"DragEvent", "MouseEvent", "dataTransfer=null", ""},
    {"WheelEvent", "MouseEvent",
     "deltaX=0.0 deltaY=0.0 deltaZ=0.0 deltaMode=0 wheelDeltaX wheelDeltaY wheelDelta "
     "momentum=false",
     ""},
    {"KeyboardEvent", "UIEvent",
     "key= code= location=0 ctrlKey=false shiftKey=false altKey=false metaKey=false "
     "repeat=false isComposing=false charCode=0 keyCode=0",
     "getModifierState initKeyboardEvent"},
    {"InputEvent", "UIEvent",
     "data=null isComposing=false inputType= dataTransfer=null "
     "targetRanges=StaticRange[]",
     "getTargetRanges"},
    {"FocusEvent", "UIEvent", "relatedTarget=EventTarget", ""},
    {"CompositionEvent", "UIEvent", "data=", "initCompositionEvent"},
    {"TextEvent", "UIEvent", "data=", "initTextEvent"},
    {"TouchEvent", "UIEvent",
     "touches=Touch targetTouches=Touch changedTouches=Touch altKey=false "
     "metaKey=false ctrlKey=false shiftKey=false",
     ""},
    {"ClipboardEvent", "Event", "clipboardData=null", ""},
    {"CustomEvent", "Event", "detail=null", "initCustomEvent"},
    {"MessageEvent", "Event",
     "data=null origin= lastEventId= source=null ports=MessagePort userActivation=null",
     "initMessageEvent"},
    {"ErrorEvent", "Event", "message= filename= lineno=0 colno=0 error=undefined", ""},
    {"ProgressEvent", "Event", "lengthComputable=false loaded=0.0 total=0.0", ""},
    {"PromiseRejectionEvent", "Event", "promise=Promise! reason=undefined", ""},
    {"StorageEvent", "Event",
     "key=null oldValue=null newValue=null url= storageArea=Storage",
     "initStorageEvent"},
    {"HashChangeEvent", "Event", "oldURL= newURL=", ""},
    {"PopStateEvent", "Event", "state=null hasUAVisualTransition=false", ""},
    {"PageTransitionEvent", "Event", "persisted=false", ""},
    {"PageRevealEvent", "Event", "viewTransition=null", ""},
    {"PageSwapEvent", "Event", "activation=null viewTransition=null", ""},
    {"SubmitEvent", "Event", "submitter=HTMLElement", ""},
    {"FormDataEvent", "Event", "formData=FormData!", ""},
    {"WebGLContextEvent", "Event", "statusMessage=", ""},
    {"AnimationPlaybackEvent", "Event", "currentTime=double? timelineTime=double?", ""},
    {"IDBVersionChangeEvent", "Event", "newVersion=u64? oldVersion=u64", ""},
    {"BlobEvent", "Event", "data=Blob! timecode=double", ""},
    {"AudioProcessingEvent", "Event",
     "inputBuffer=AudioBuffer! outputBuffer=AudioBuffer! playbackTime=double!", ""},
    {"MediaEncryptedEvent", "Event", "initData=ArrayBuffer initDataType=", ""},
    {"RTCErrorEvent", "Event", "error=RTCError!", ""},
    {"FontFaceSetLoadEvent", "Event", "fontfaces=FontFace[]", ""},
    {"RTCPeerConnectionIceEvent", "Event", "candidate=RTCIceCandidate", ""},
    {"RTCDTMFToneChangeEvent", "Event", "tone=", ""},
    {"RTCPeerConnectionIceErrorEvent", "Event",
     "address=text? errorCode=u16! errorText= port=u16? url=", ""},
    {"GamepadEvent", "Event", "gamepad=Gamepad", ""},
    {"SpeechRecognitionEvent", "Event",
     "resultIndex=u32 results=SpeechRecognitionResultList", ""},
    {"PictureInPictureEvent", "Event", "pictureInPictureWindow=PictureInPictureWindow!",
     ""},
    {"SpeechRecognitionErrorEvent", "Event", "error= message=", ""},
    {"TaskPriorityChangeEvent", "Event", "previousPriority=priority!", ""},
    {"OfflineAudioCompletionEvent", "Event", "renderedBuffer=AudioBuffer!", ""},
    {"ToggleEvent", "Event", "oldState= newState= source=null", ""},
    {"CommandEvent", "Event", "source=null command=", ""},
    {"TransitionEvent", "Event",
     "propertyName= elapsedTime=0.0 pseudoElement= animation=null pseudoTarget=null",
     ""},
    {"AnimationEvent", "Event",
     "animationName= elapsedTime=0.0 pseudoElement= animation=null pseudoTarget=null",
     ""},
    {"CloseEvent", "Event", "wasClean=false code=0 reason=", ""},
    {"MediaStreamTrackEvent", "Event", "track=MediaStreamTrack!", ""},
    {"TrackEvent", "Event", "track=null", ""},
    {"MediaQueryListEvent", "Event", "media= matches=false", ""},
    {"SecurityPolicyViolationEvent", "Event",
     "documentURI= referrer= blockedURI= violatedDirective= effectiveDirective= "
     "originalPolicy= disposition='enforce sourceFile= statusCode=0 lineNumber=0 "
     "columnNumber=0 sample=",
     ""},
    {"BeforeUnloadEvent", "Event", "returnValue=", ""},
    {"ContentVisibilityAutoStateChangeEvent", "Event", "skipped=false", ""},
    {"DeviceMotionEvent", "Event",
     "acceleration=null accelerationIncludingGravity=null rotationRate=null "
     "interval=0.0",
     ""},
    {"DeviceOrientationEvent", "Event",
     "alpha=null beta=null gamma=null absolute=false", ""},
    {"NavigateEvent", "Event",
     "canIntercept=false destination=NavigationDestination! downloadRequest=text? "
     "formData=FormData hasUAVisualTransition=false hashChange=false info=undefined "
     "navigationType='push signal=AbortSignal! sourceElement=Element "
     "userInitiated=false",
     ""},
    {"NavigationCurrentEntryChangeEvent", "Event",
     "from=NavigationHistoryEntry! navigationType=null", ""},
    /* No events, but made of the same kind of parts. */
    {"Touch", "",
     "identifier=0 target=EventTarget! screenX=0.0 screenY=0.0 clientX=0.0 clientY=0.0 "
     "pageX=0.0 pageY=0.0 radiusX=0.0 radiusY=0.0 rotationAngle=0.0 force=0.0",
     ""},
    {"TouchList", "", "length", "item"}};

enum { EVENT_CLASSES = sizeof event_classes / sizeof *event_classes };

/* The values of an event. The first ones after the class have the order of the parts of
 * Event; what its own class adds follows after EVENT_PARTS. */
enum {
  EVENT_CLASS,
  EVENT_TYPE,
  EVENT_TARGET,
  EVENT_CURRENT,
  EVENT_PHASE,
  EVENT_BUBBLES,
  EVENT_CANCELABLE,
  EVENT_PREVENTED,
  EVENT_COMPOSED,
  EVENT_TIME,
  EVENT_TRUSTED,
  EVENT_STOPPED,   /* no further targets */
  EVENT_HALTED,    /* no further listeners */
  EVENT_PASSIVE,   /* the listener that runs cannot prevent anything */
  EVENT_READY,     /* it has a type */
  EVENT_RUNNING,   /* it is being dispatched */
  EVENT_PATH,      /* the targets on its way, each with the one that it stands for */
  EVENT_MODIFIERS, /* the names of further keys that were down */
  EVENT_PARTS
};

typedef enum {
  PART_COMPUTED,
  PART_ANY,
  PART_TRUTH,
  PART_WHOLE,
  PART_NUMBER,
  PART_TEXT,
  PART_OBJECT,
  PART_SCALAR,
  PART_SEQUENCE
} PartKind;

typedef struct {
  char name[32], initial[32];
  PartKind kind;
} EventPart;

/* Reads the part at *AT and moves on, or gives 0 at the end. */
static int next_part(const char **at, EventPart *part) {
  size_t length = strcspn(*at, " "), name = strcspn(*at, " =");
  if (!length) {
    return 0;
  }
  snprintf(part->name, sizeof part->name, "%.*s", (int)name, *at);
  part->initial[0] = 0;
  part->kind = PART_COMPUTED;
  if (name < length) {
    snprintf(part->initial, sizeof part->initial, "%.*s", (int)(length - name - 1),
             *at + name + 1);
    char first = part->initial[0];
    char *sequence = strstr(part->initial, "[]");
    if (sequence) {
      *sequence = 0;
    }
    part->kind =
        sequence                       ? PART_SEQUENCE
        : !first || first == '\''      ? PART_TEXT
        : first >= 'A' && first <= 'Z' ? PART_OBJECT
        : first >= '0' && first <= '9'
            ? (strchr(part->initial, '.') ? PART_NUMBER : PART_WHOLE)
        : !strcmp(part->initial, "false") ? PART_TRUTH
        : token_in("double double! double? u64 u64? u32 u16! u16? text? priority!",
                   part->initial)
            ? PART_SCALAR
            : PART_ANY;
  }
  *at += length + ((*at)[length] == ' ');
  return 1;
}

static int event_class_named(const char *name) {
  for (int i = 0; i < EVENT_CLASSES; i++) {
    if (!strcmp(event_classes[i].name, name)) {
      return i;
    }
  }
  return -1;
}

static int event_class_is(int class, const char *name) {
  while (class >= 0 && strcmp(event_classes[class].name, name) != 0) {
    class = event_class_named(event_classes[class].parent);
  }
  return class >= 0;
}

/* How many values events of CLASS have. */
static int event_slots(int class) {
  if (class < 0 || !strcmp(event_classes[class].name, "Event")) {
    return EVENT_PARTS;
  }
  int count = event_slots(event_class_named(event_classes[class].parent));
  EventPart part;
  for (const char *at = event_classes[class].parts; next_part(&at, &part);) {
    count += part.kind != PART_COMPUTED;
  }
  return count;
}

/* The place of the value NAME of CLASS, or 0 if it has none of its own. The class that
 * has it goes into OWNER. */
static int event_slot(int class, const char *name, EventPart *part, int *owner) {
  for (; class >= 0; class = event_class_named(event_classes[class].parent)) {
    int base = !strcmp(event_classes[class].name, "Event"),
        slot = base ? EVENT_TYPE
                    : event_slots(event_class_named(event_classes[class].parent));
    for (const char *at = event_classes[class].parts; next_part(&at, part);) {
      int own = base ? slot <= EVENT_TIME : part->kind != PART_COMPUTED;
      if (!strcmp(part->name, name)) {
        *owner = class;
        return own ? slot : 0;
      }
      slot += own;
    }
  }
  return 0;
}

/* The member NAME of the options INIT, of the kind of INITIAL. */
static ZxValue init_field(ZxRuntime *r, ZxValue init, const char *name,
                          ZxValue initial) {
  ZxValue value = init.type == ZX_OBJECT ? field(r, init, name) : zx_void();
  if (value.type == ZX_VOID) {
    return initial;
  }
  if (initial.type == ZX_STRING) {
    return zx_text(r, value);
  }
  if (initial.type == ZX_BOOLEAN) {
    return zx_boolean(zx_truth(value));
  }
  return value;
}

/* The state of the program for its events: the key of their hidden values, how
 * `isTrusted` is defined, and for each class the values of a new event, their names and
 * the prototype that a worker has. */
enum { EVENTS_KEY, EVENTS_TRUSTED, EVENTS_CLASSES, EVENTS_EACH = 3 };

static ZxValue event_getter(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static ZxValue receiver_function(ZxRuntime *r, ZxNative function, ZxValue context,
                                 const char *name, int length) {
  ZxValue data[] = {zx_native_closure(r, function, NULL, 0), context, zx_utf8(r, name),
                    zx_number(length)};
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_RECEIVER_FUNCTION), data, 4);
}

static ZxValue *events_of(ZxRuntime *r) {
  ZxValue *events = &host_state(r).heap->items[HOST_EVENTS];
  if (events->type == ZX_VOID) {
    ZxValue list = zx_array(r, NULL, 0), trusted = zx_object(r, NULL, NULL, 0);
    put(r, trusted, "get",
        receiver_function(r, event_getter, zx_number(EVENT_TRUSTED), "get isTrusted",
                          0));
    put(r, trusted, "enumerable", zx_boolean(1));
    put(r, trusted, "configurable", zx_boolean(0));
    push(r, list, zx_object(r, NULL, NULL, 0));
    push(r, list, trusted);
    for (int i = 0; i < EVENT_CLASSES * EVENTS_EACH; i++) {
      push(r, list, zx_void());
    }
    *events = list;
  }
  return events->heap->items;
}

/* The hidden values of OBJECT: a list for an event, an object with the listeners for
 * what takes events, or nothing. */
static ZxValue hidden_state(ZxRuntime *r, ZxValue object) {
  if (object.type != ZX_OBJECT || !object.heap->data) {
    return zx_void();
  }
  ZxValue args[] = {object, events_of(r)[EVENTS_KEY]};
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), args, 2);
}

static ZxValue with_state(ZxRuntime *r, const char *name, ZxValue state,
                          ZxValue parent) {
  ZxValue args[] = {zx_void(), events_of(r)[EVENTS_KEY], zx_utf8(r, name), state,
                    parent};
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), args, 5);
}

static ZxValue event_state(ZxRuntime *r, ZxValue object) {
  ZxValue state = hidden_state(r, object);
  return state.type == ZX_ARRAY &&
                 event_class_is((int)state.heap->items[0].number, "Event")
             ? state
             : zx_void();
}

static ZxValue frozen_list(ZxRuntime *r, ZxValue list) {
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_OBJECT_FREEZE), &list, 1);
}

static ZxValue event_prototype(ZxRuntime *, int);

/* The TouchList with the items of ITEMS. */
static ZxValue touch_list(ZxRuntime *r, ZxValue items) {
  int class = event_class_named("TouchList");
  ZxValue state = zx_array(r, NULL, 0);
  push(r, state, zx_number(class));
  push(r, state, items);
  ZxValue list = with_state(r, "TouchList", state, event_prototype(r, class));
  for (size_t i = 0; i < items.heap->length; i++) {
    zx_set(r, list, zx_text(r, zx_number((double)i)), items.heap->items[i]);
  }
  return list;
}

/* The value that PART of CLASS has in a new event. */
static ZxValue first_value(ZxRuntime *r, const EventPart *part) {
  switch (part->kind) {
  case PART_TEXT:
    return zx_utf8(r, part->initial + (part->initial[0] == '\''));
  case PART_WHOLE:
  case PART_NUMBER:
    return zx_number(ascii_strtod(part->initial, NULL));
  case PART_TRUTH:
    return zx_boolean(0);
  case PART_ANY:
    return !strcmp(part->initial, "null") ? zx_null() : zx_void();
  case PART_SCALAR:
    if (token_in("u32 u64", part->initial)) {
      return zx_number(0);
    }
    if (!strcmp(part->initial, "double")) {
      return zx_number(NAN);
    }
    return zx_null();
  default:
    return zx_null();
  }
}

/* The values of a new event of CLASS, and in *NAMES what an initializer calls them. */
static ZxValue *event_plan(ZxRuntime *r, int class) {
  ZxValue *plan = events_of(r) + EVENTS_CLASSES + class * EVENTS_EACH;
  if (plan->type == ZX_VOID) {
    ZxValue values = zx_array(r, NULL, 0), names = zx_array(r, NULL, 0);
    for (int i = 0; i < event_slots(class); i++) {
      push(r, values, zx_boolean(0));
      push(r, names, zx_void());
    }
    values.heap->items[EVENT_CLASS] = zx_number(class);
    values.heap->items[EVENT_PHASE] = zx_number(0);
    values.heap->items[EVENT_TARGET] = values.heap->items[EVENT_CURRENT] = zx_null();
    values.heap->items[EVENT_MODIFIERS] = values.heap->items[EVENT_PATH] = zx_void();
    for (int c = class; c >= 0; c = event_class_named(event_classes[c].parent)) {
      EventPart part, own;
      int owner;
      for (const char *at = event_classes[c].parts; next_part(&at, &part);) {
        int slot = event_slot(c, part.name, &own, &owner);
        if (part.kind != PART_COMPUTED) {
          values.heap->items[slot] = first_value(r, &part);
          names.heap->items[slot] = zx_utf8(r, part.name);
        }
      }
    }
    plan[0] = values;
    plan[1] = names;
  }
  return plan;
}

static _Noreturn void part_error(ZxRuntime *r, int class, int owner, const char *name,
                                 const char *why) {
  char message[320];
  snprintf(message, sizeof message,
           "Failed to construct '%s': Failed to read the '%s' property from '%sInit': "
           "%.120s",
           event_classes[class].name, name, event_classes[owner].name, why);
  dom_exception(r, "TypeError", message);
}

static double event_number(ZxRuntime *r, ZxValue value, int whole) {
  double number = zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMBER), &value, 1).number;
  return !whole ? number : isfinite(number) ? trunc(number) + 0. : 0;
}

static ZxValue audio_buffer_data(ZxRuntime *r, ZxValue value) {
  ZxValue args[] = {value, host_state(r).heap->items[HOST_AUDIO_BUFFER_KEY]};
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), args, 2);
}

static int is_offscreen_canvas(ZxValue);

static ZxValue signal_data(ZxRuntime *, ZxValue);

/* Whether VALUE is an object of the class NAME, as far as the page can tell. */

static int is_event_part(ZxRuntime *r, ZxValue value, const char *name) {
  if (!strcmp(name, "MediaStreamTrack")) {
    ZxValue keys[] = {hidden_state(r, value),
                      host_state(r).heap->items[HOST_MEDIA_TRACK_KEY]};
    return zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), keys, 2).type == ZX_OBJECT;
  }
  if (!strcmp(name, "NavigationHistoryEntry") ||
      !strcmp(name, "NavigationDestination")) {
    int entry = !strcmp(name, "NavigationHistoryEntry");
    ZxValue keys[] = {entry ? hidden_state(r, value) : value,
                      host_state(r).heap->items[entry ? HOST_HISTORY_ENTRY_KEY
                                                      : HOST_DESTINATION_KEY]};
    return zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), keys, 2).type == ZX_OBJECT;
  }
  if (!strcmp(name, "AbortSignal")) {
    return signal_data(r, value).type == ZX_ARRAY;
  }
  if (!strcmp(name, "Element")) {
    Node *node = zx_userdata_data(value, &node_class);
    return node && node->html.type == HTML_ELEMENT;
  }
  if (!strcmp(name, "ArrayBuffer")) {
    return zx_buffer_fixed_private(value);
  }
  if (!strcmp(name, "Blob")) {
    return value.type == ZX_USERDATA &&
           !strcmp(value.heap->userdata_class->name, "Blob");
  }
  if (!strcmp(name, "RTCError")) {
    ZxValue keys[] = {value, host_state(r).heap->items[HOST_EXCEPTION_KEY]};
    ZxValue data = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), keys, 2);
    return data.type == ZX_ARRAY && data.heap->length == RTC_ERROR_SLOTS;
  }
  if (!strcmp(name, "FontFace")) {
    ZxValue keys[] = {value, host_state(r).heap->items[HOST_FONT_FACE_KEY]};
    return zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), keys, 2).type == ZX_ARRAY;
  }
  if (!strcmp(name, "RTCIceCandidate")) {
    ZxValue keys[] = {value, host_state(r).heap->items[HOST_ICE_KEY]};
    return zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), keys, 2).type == ZX_ARRAY;
  }
  if (!strcmp(name, "AudioBuffer")) {
    return audio_buffer_data(r, value).type == ZX_ARRAY;
  }
  if (!strcmp(name, "StaticRange")) {
    return list_class(value) == STATIC_RANGE;
  }
  if (!strcmp(name, "PointerEvent")) {
    ZxValue state = event_state(r, value);
    return state.type == ZX_ARRAY &&
           event_class_is((int)state.heap->items[EVENT_CLASS].number, name);
  }
  if (value.type != ZX_USERDATA && value.type != ZX_OBJECT) {
    return 0;
  }
  if (value.type == ZX_USERDATA) {
    Node *node = zx_userdata_data(value, &node_class);
    const char *is = value.heap->userdata_class->name;
    return node ? !strcmp(name, "EventTarget") ||
                      (!strcmp(name, "HTMLElement") && node->html.type == HTML_ELEMENT)
                : !strcmp(is, name) || (!strcmp(name, "EventTarget") &&
                                        (token_in("Window MessagePort TextTrackList "
                                                  "VideoTrackList AudioTrackList",
                                                  is) ||
                                         is_offscreen_canvas(value)));
  }
  if (!strcmp(name, "EventTarget")) {
    return hidden_state(r, value).type == ZX_OBJECT;
  }
  return !token_in("Window HTMLElement MessagePort Storage Gamepad "
                   "SpeechRecognitionResultList PictureInPictureWindow",
                   name);
}

static ZxValue input_range(ZxRuntime *, ZxValue);
static ZxValue static_range(ZxRuntime *, ZxValue *);

/* The list of VALUE, whose items have the class NAME. */
static ZxValue part_list(ZxRuntime *r, ZxValue value, int class, int owner,
                         const EventPart *part) {
  if (value.type != ZX_ARRAY) {
    ZxValue walk = value.type == ZX_OBJECT || value.type == ZX_USERDATA
                       ? zx_get(r, value, well_known(r, "iterator"))
                       : zx_void();
    if (walk.type != ZX_FUNCTION) {
      part_error(r, class, owner, part->name,
                 "The provided value cannot be converted to a sequence.");
    }
    value = zx_call(r, zx_builtin(r, ZX_BUILTIN_ARRAY_FROM), &value, 1);
  }
  char why[80];
  snprintf(why, sizeof why, "Failed to convert value to '%s'.", part->initial);
  for (size_t i = 0; i < value.heap->length; i++) {
    if (!is_event_part(r, value.heap->items[i], part->initial)) {
      part_error(r, class, owner, part->name, why);
    }
  }
  value = zx_array(r, value.heap->items, value.heap->length);
  if (part->kind == PART_SEQUENCE) {
    if (!strcmp(part->initial, "StaticRange")) {
      ZxRoots roots = {r->roots, &value, 1};
      r->roots = &roots;
      for (size_t i = 0; i < value.heap->length; i++) {
        value.heap->items[i] = input_range(r, value.heap->items[i]);
      }
      r->roots = roots.parent;
    }
    return value;
  }
  return !strcmp(part->initial, "Touch") ? touch_list(r, value) : frozen_list(r, value);
}

static ZxValue webidl_number(ZxRuntime *, ZxValue);

static ZxValue event_scalar(ZxRuntime *r, ZxValue value, const char *type) {
  if (value.type == ZX_NULL && strchr(type, '?')) {
    return zx_null();
  }
  if (!strcmp(type, "text?")) {
    return zx_text(r, value);
  }
  if (!strcmp(type, "priority!")) {
    ZxValue text = zx_text(r, value);
    if (!zx_same_value(text, zx_utf8(r, "user-blocking")) &&
        !zx_same_value(text, zx_utf8(r, "user-visible")) &&
        !zx_same_value(text, zx_utf8(r, "background"))) {
      dom_exception(r, "TypeError", "Invalid task priority");
    }
    return text;
  }
  double n = webidl_number(r, value).number;
  if (type[0] == 'u') {
    double modulus = !strncmp(type, "u16", 3)   ? 0x1p16
                     : !strncmp(type, "u32", 3) ? 0x1p32
                                                : 0x1p64;
    n = isfinite(n) ? fmod(trunc(n), modulus) : 0;
    return zx_number(n < 0 ? n + modulus : n + 0.0);
  }
  if (!isfinite(n)) {
    dom_exception(r, "TypeError", "Expected a finite event time");
  }
  return zx_number(n);
}

static ZxValue part_value(ZxRuntime *r, ZxValue value, int class, int owner,
                          const EventPart *part) {
  if (!strcmp(part->name, "navigationType") &&
      (value.type != ZX_NULL || part->kind == PART_TEXT)) {
    ZxValue kind = zx_text(r, value);
    if (!zx_same_value(kind, zx_utf8(r, "push")) &&
        !zx_same_value(kind, zx_utf8(r, "replace")) &&
        !zx_same_value(kind, zx_utf8(r, "reload")) &&
        !zx_same_value(kind, zx_utf8(r, "traverse"))) {
      part_error(r, class, owner, part->name, "Invalid NavigationType.");
    }
    return kind;
  }
  switch (part->kind) {
  case PART_TEXT:
    return zx_text(r, value);
  case PART_WHOLE:
  case PART_NUMBER:
    return zx_number(event_number(r, value, part->kind == PART_WHOLE));
  case PART_TRUTH:
    return zx_boolean(zx_truth(value));
  case PART_SCALAR:
    return event_scalar(r, value, part->initial);
  case PART_SEQUENCE:
    return part_list(r, value, class, owner, part);
  case PART_OBJECT: {
    if (token_in("Touch MessagePort", part->initial)) {
      return part_list(r, value, class, owner, part);
    }
    char name[sizeof part->initial], why[80];
    snprintf(name, sizeof name, "%.*s", (int)strcspn(part->initial, "!"),
             part->initial);
    int given = strcmp(name, part->initial) != 0;
    if ((value.type != ZX_NULL || given) && !is_event_part(r, value, name)) {
      snprintf(why, sizeof why, "Failed to convert value to '%s'.", name);
      part_error(r, class, owner, part->name, why);
    }
    return value;
  }
  default:
    return value;
  }
}

/* Chromium exposes only these extended modifier states on synthetic events.
 * FnLock, Hyper, Super and SymbolLock have dictionary fields but no key state. */
static const char event_modifiers[] = "AltGraph CapsLock Fn NumLock ScrollLock Symbol";

/* Takes what the initializer INIT says into STATE. */
static void initialize_event(ZxRuntime *r, ZxValue state, int class, ZxValue init) {
  ZxValue names = event_plan(r, class)[1], *values = state.heap->items;
  for (size_t i = 0; i < names.heap->length; i++) {
    ZxValue key = names.heap->items[i];
    if (key.type != ZX_STRING) {
      continue;
    }
    ZxValue value = init.type == ZX_VOID ? init : zx_get(r, init, key);
    /* Lists are new for every event. */
    int list = values[i].type == ZX_NULL && i >= EVENT_PARTS;
    if (value.type == ZX_VOID && !list) {
      continue;
    }
    char name[64];
    member_name(key, name);
    EventPart part;
    int owner;
    event_slot(class, name, &part, &owner);
    if (value.type != ZX_VOID) {
      values[i] = part_value(r, value, class, owner, &part);
    } else if (token_in("Touch MessagePort", part.initial)) {
      ZxValue empty = zx_array(r, NULL, 0);
      values[i] = part.initial[0] == 'T' ? touch_list(r, empty) : frozen_list(r, empty);
    } else if (strchr(part.initial, '!') && zx_truth(values[EVENT_READY])) {
      part_error(r, class, owner, name, "Required member is undefined.");
    }
  }
  if (init.type == ZX_VOID || !event_class_is(class, "UIEvent")) {
    return;
  }
  for (const char *at = event_modifiers; *at;) {
    size_t length = strcspn(at, " ");
    char name[32];
    snprintf(name, sizeof name, "modifier%.*s", (int)length, at);
    if (zx_truth(field(r, init, name))) {
      ZxValue known = values[EVENT_MODIFIERS];
      ZxValue more = zx_utf8(r, name + strlen("modifier"));
      values[EVENT_MODIFIERS] =
          known.type == ZX_VOID
              ? more
              : zx_join_strings(r, zx_join_strings(r, known, zx_utf8(r, " ")), more);
    }
    at += length + (at[length] == ' ');
  }
  if (event_class_is(class, "MouseEvent") && !event_class_is(class, "PointerEvent")) {
    static const char *const places[] = {"screenX", "screenY", "clientX", "clientY"};
    for (int i = 0; i < 4; i++) {
      EventPart part;
      int owner;
      ZxValue *value = &values[event_slot(class, places[i], &part, &owner)];
      value->number = floor(value->number);
    }
  }
}

static ZxValue make_event(ZxRuntime *r, int class, ZxValue name, ZxValue init,
                          int trusted) {
  ZxValue plan = event_plan(r, class)[0];
  ZxValue state = zx_array(r, plan.heap->items, plan.heap->length);
  ZxValue live[] = {state, init, name};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  ZxValue *values = state.heap->items;
  if (name.type != ZX_VOID) {
    values[EVENT_TYPE] = zx_text(r, name);
    values[EVENT_READY] = zx_boolean(1);
  } else {
    values[EVENT_TYPE] = zx_utf8(r, "");
  }
  values[EVENT_TIME] = zx_number(monotonic_ms() - host_state(r).heap->items[3].number);
  values[EVENT_TRUSTED] = zx_boolean(trusted);
  if (init.type != ZX_VOID || event_class_is(class, "TouchEvent") ||
      event_class_is(class, "MessageEvent")) {
    initialize_event(r, state, class, init);
  }
  ZxValue event =
      with_state(r, event_classes[class].name, state, event_prototype(r, class));
  if (event_class_is(class, "Event")) {
    ZxValue define[] = {event, zx_utf8(r, "isTrusted"), events_of(r)[EVENTS_TRUSTED]};
    zx_call(r, zx_builtin(r, ZX_BUILTIN_PROPERTY_DEFINE), define, 3);
  }
  r->roots = roots.parent;
  return event;
}

/* An event that the page itself sends. */
static ZxValue new_event(ZxRuntime *r, const char *class, const char *type) {
  return make_event(r, event_class_named(class), zx_utf8(r, type), zx_void(), 1);
}

/* Sets the attribute NAME of an event. */
static void set_part(ZxRuntime *r, ZxValue event, const char *name, ZxValue value) {
  ZxValue state = event_state(r, event);
  EventPart part;
  int owner;
  int class = (int)state.heap->items[EVENT_CLASS].number;
  int slot = !strcmp(name, "isTrusted") ? EVENT_TRUSTED
                                        : event_slot(class, name, &part, &owner);
  state.heap->items[slot] = value;
}

/* `new Event(type, init)` and the like */
/* The options of a DeviceMotionEvent with the numbers of its vectors, read once. */
static ZxValue motion_init(ZxRuntime *r, ZxValue init) {
  static const char *const names[] = {"bubbles",
                                      "cancelable",
                                      "composed",
                                      "acceleration",
                                      "accelerationIncludingGravity",
                                      "interval",
                                      "rotationRate"};
  ZxValue out = zx_object(r, NULL, NULL, 0);
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    ZxValue value = field(r, init, names[i]);
    if (value.type == ZX_VOID) {
      continue;
    }
    if (value.type == ZX_OBJECT && i > 2) {
      const char *const parts[] = {"x", "y", "z"}, *const turns[] = {"alpha", "beta",
                                                                     "gamma"};
      ZxValue vector = zx_object(r, NULL, NULL, 0);
      put(r, out, names[i], vector);
      for (int k = 0; k < 3; k++) {
        const char *part = i == 6 ? turns[k] : parts[k];
        ZxValue number = field(r, value, part);
        put(r, vector, part,
            number.type == ZX_VOID || number.type == ZX_NULL
                ? zx_null()
                : webidl_number(r, number));
      }
      continue;
    }
    put(r, out, names[i], value);
  }
  return out;
}

static ZxValue event_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  int class = (int)fn.heap->items[0].number;
  const char *name = event_classes[class].name;
  char message[128];
  if (token_in("BeforeUnloadEvent TextEvent TouchList", name)) {
    snprintf(message, sizeof message, "Failed to construct '%s': Illegal constructor",
             name);
    dom_exception(r, "TypeError", message);
  }
  int touch = !strcmp(name, "Touch");
  size_t wanted = strchr(event_classes[class].parts, '!') && !touch ? 2 : 1;
  if (count < wanted) {
    snprintf(message, sizeof message,
             "Failed to construct '%s': %zu argument%s required, but only %zu present.",
             name, wanted, wanted == 1 ? "" : "s", count);
    dom_exception(r, "TypeError", message);
  }
  ZxValue init = touch ? args[0] : count > 1 ? args[1] : zx_void();
  if (init.type == ZX_NULL) {
    init = zx_void();
  }
  if (init.type != ZX_VOID && init.type != ZX_OBJECT && init.type != ZX_FUNCTION &&
      init.type != ZX_ARRAY && init.type != ZX_USERDATA) {
    snprintf(message, sizeof message,
             "Failed to construct '%s': The provided value is not of type '%sInit'.",
             name, name);
    dom_exception(r, "TypeError", message);
  }
  if (init.type == ZX_VOID && strchr(event_classes[class].parts, '!')) {
    init = zx_object(r, NULL, NULL, 0);
  }
  ZxValue type = touch ? zx_utf8(r, "") : args[0];
  if (!strcmp(name, "RTCDTMFToneChangeEvent")) {
    /* The constructor uses tonechange even for a custom type string. */
    (void)zx_text(r, type);
    type = zx_utf8(r, "tonechange");
  }
  if (!strcmp(name, "DeviceMotionEvent") && init.type != ZX_VOID) {
    init = motion_init(r, init);
  }
  return make_event(r, class, type, init, 0);
}

/* document.createEvent(name) */
static ZxValue create_event(ZxRuntime *r, ZxValue name) {
  static const char *const names[][2] = {{"events", "Event"},
                                         {"htmlevents", "Event"},
                                         {"svgevents", "Event"},
                                         {"uievents", "UIEvent"},
                                         {"mouseevents", "MouseEvent"}};
  static const char known[] =
      "Event UIEvent MouseEvent KeyboardEvent CompositionEvent CustomEvent DragEvent "
      "FocusEvent HashChangeEvent MessageEvent StorageEvent TextEvent TransitionEvent "
      "BeforeUnloadEvent DeviceMotionEvent DeviceOrientationEvent";
  char *requested = zx_to_utf8(r, zx_text(r, name));
  int class = -1;
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    if (!strcasecmp(requested, names[i][0])) {
      class = event_class_named(names[i][1]);
    }
  }
  for (int i = 0; i < EVENT_CLASSES; i++) {
    if (!strcasecmp(requested, event_classes[i].name) &&
        token_in(known, event_classes[i].name)) {
      class = i;
    }
  }
  if (class < 0) {
    char why[320];
    snprintf(why, sizeof why, "The provided event type ('%.240s') is invalid.",
             requested);
    free(requested);
    failed(r, "NotSupportedError", "Document", "createEvent", why);
  }
  free(requested);
  return make_event(r, class, zx_void(), zx_void(), 0);
}

/* Whether the click or key of an event came with the key NAME down. */
static int event_modifier(ZxRuntime *r, ZxValue state, const char *name) {
  static const char *const keys[][2] = {{"Alt", "altKey"},
                                        {"Control", "ctrlKey"},
                                        {"Meta", "metaKey"},
                                        {"Shift", "shiftKey"},
                                        {"Accel", "ctrlKey"}};
  for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) {
    if (!strcmp(name, keys[i][0])) {
      EventPart part;
      int owner;
      return zx_truth(state.heap->items[event_slot(
          (int)state.heap->items[EVENT_CLASS].number, keys[i][1], &part, &owner)]);
    }
  }
  if (state.heap->items[EVENT_MODIFIERS].type != ZX_STRING) {
    return 0;
  }
  char *down = zx_to_utf8(r, state.heap->items[EVENT_MODIFIERS]);
  int found = token_in(down, name);
  free(down);
  return found;
}

static ZxValue known_part(ZxValue state, const char *name) {
  EventPart part;
  int owner;
  int slot =
      event_slot((int)state.heap->items[EVENT_CLASS].number, name, &part, &owner);
  return slot ? state.heap->items[slot] : zx_null();
}

static void element_place(ZxRuntime *, Node *, double *, double *);

/* Where the mouse was on one axis: in the page, or in the element of its target. */
static void layer_place(ZxRuntime *, Node *, double *, double *);

static double mouse_place(ZxRuntime *r, ZxValue state, int horizontal, int inside) {
  double at = known_part(state, horizontal ? "clientX" : "clientY").number;
  Node *node = zx_userdata_data(state.heap->items[EVENT_TARGET], &node_class);
  if (inside && node && node->html.type == HTML_ELEMENT) {
    double x = 0, y = 0;
    element_place(r, node, &x, &y);
    return at - (horizontal ? x : y);
  }
  Node *doc = unwrap(host_state(r).heap->items[0]);
  return at + (horizontal ? 0 : doc->scroll_y);
}

/* layerX and layerY count from the target or its nearest placed parent. */
static double mouse_layer(ZxRuntime *r, ZxValue state, int horizontal) {
  Node *node = zx_userdata_data(state.heap->items[EVENT_TARGET], &node_class);
  double x = 0, y = 0;
  if (node && node->html.type == HTML_ELEMENT) {
    layer_place(r, node, &x, &y);
  }
  return mouse_place(r, state, horizontal, 0) - (horizontal ? x : y);
}

/* The parts of an event that others give. */
static ZxValue computed_part(ZxRuntime *r, ZxValue state, const char *name) {
  ZxValue *values = state.heap->items;
  int class = (int)values[EVENT_CLASS].number;
  if (!strcmp(name, "srcElement")) {
    return values[EVENT_TARGET];
  }
  if (!strcmp(name, "returnValue")) {
    return zx_boolean(!zx_truth(values[EVENT_PREVENTED]));
  }
  if (!strcmp(name, "cancelBubble")) {
    return values[EVENT_STOPPED];
  }
  if (!strcmp(name, "which")) {
    return event_class_is(class, "MouseEvent")
               ? zx_number(known_part(state, "button").number + 1)
           : event_class_is(class, "KeyboardEvent") ? known_part(state, "keyCode")
                                                    : zx_number(0);
  }
  if (token_in("x y", name)) {
    return known_part(state, *name == 'x' ? "clientX" : "clientY");
  }
  if (token_in("layerX layerY", name)) {
    return zx_number(mouse_layer(r, state, name[5] == 'X'));
  }
  if (token_in("pageX pageY layerX layerY offsetX offsetY", name)) {
    return zx_number(mouse_place(r, state, name[strlen(name) - 1] == 'X',
                                 !strncmp(name, "offset", 6)));
  }
  if (token_in("fromElement toElement", name)) {
    char *type = zx_to_utf8(r, values[EVENT_TYPE]);
    int leaves = token_in("mouseout mouseleave", type);
    free(type);
    return leaves == (*name == 'f') ? values[EVENT_TARGET]
                                    : known_part(state, "relatedTarget");
  }
  if (token_in("wheelDeltaX wheelDeltaY", name)) {
    return known_part(state, strstr(name, "X") ? "deltaX" : "deltaY");
  }
  if (!strcmp(name, "wheelDelta")) {
    ZxValue y = known_part(state, "deltaY");
    return y.number ? y : known_part(state, "deltaX");
  }
  return zx_void();
}

/* Reads the attribute of an event: the context is its place, or its name if it is
 * worked out. */
static ZxValue event_getter(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)count;
  ZxValue state = hidden_state(r, args[1].heap->items[0]);
  if (state.type != ZX_ARRAY) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  ZxValue member = args[0];
  if (member.type == ZX_ARRAY) {
    int owner = (int)member.heap->items[0].number;
    if (!event_class_is((int)state.heap->items[EVENT_CLASS].number,
                        event_classes[owner].name)) {
      dom_exception(r, "TypeError", "Illegal invocation");
    }
    member = member.heap->items[1];
  }
  if (member.type == ZX_NUMBER) {
    size_t slot = (size_t)member.number;
    if (slot == EVENT_PARTS && slot < state.heap->length &&
        event_class_is((int)state.heap->items[EVENT_CLASS].number,
                       "FontFaceSetLoadEvent")) {
      ZxValue items = state.heap->items[slot];
      return frozen_list(r, items.type == ZX_ARRAY
                                ? zx_array(r, items.heap->items, items.heap->length)
                                : zx_array(r, NULL, 0));
    }
    return slot < state.heap->length ? state.heap->items[slot] : zx_void();
  }
  char name[64];
  member_name(member, name);
  if (!strcmp(name, "length")) {
    return zx_number((double)state.heap->items[1].heap->length);
  }
  return computed_part(r, state, name);
}

static void prevent_event(ZxValue state) {
  ZxValue *values = state.heap->items;
  if (zx_truth(values[EVENT_CANCELABLE]) && !zx_truth(values[EVENT_PASSIVE])) {
    values[EVENT_PREVENTED] = zx_boolean(1);
  }
}

static ZxValue event_setter(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)count;
  ZxValue state = event_state(r, args[1].heap->items[0]);
  ZxValue value = args[1].heap->length > 1 ? args[1].heap->items[1] : zx_void();
  if (state.type != ZX_ARRAY) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  ZxValue *values = state.heap->items;
  if (args[0].type == ZX_NUMBER) {
    values[(size_t)args[0].number] = zx_text(r, value);
    return zx_void();
  }
  char name[64];
  member_name(args[0], name);
  if (!strcmp(name, "cancelBubble")) {
    if (zx_truth(value)) {
      values[EVENT_STOPPED] = zx_boolean(1);
    }
  } else if (!zx_truth(value)) {
    prevent_event(state);
  }
  return zx_void();
}

/* The targets of a dispatched event that the current one may know: those inside a
 * closed shadow root are for the ones inside it. */
static ZxValue composed_path(ZxRuntime *r, ZxValue state) {
  ZxValue result = zx_array(r, NULL, 0), path = state.heap->items[EVENT_PATH];
  Node *current = zx_userdata_data(state.heap->items[EVENT_CURRENT], &node_class);
  for (size_t i = 0; path.type == ZX_ARRAY && i < path.heap->length; i += 2) {
    Node *node = zx_userdata_data(path.heap->items[i], &node_class);
    int hidden = 0;
    for (Node *n = node; n && !hidden; n = parent_or_host(n)) {
      hidden = n->shadow_host.type == ZX_USERDATA &&
               unwrap(n->shadow_host)->shadow_closed && !shadow_includes(n, current);
    }
    if (!hidden) {
      push(r, result, path.heap->items[i]);
    }
  }
  return result;
}

/* initEvent and the like: the names of what each takes after the first three. */
static int init_method(ZxRuntime *r, ZxValue state, const char *name,
                       const ZxValue *args, size_t count) {
  static const char *const methods[][2] = {
      {"initEvent", ""},
      {"initUIEvent", "view detail"},
      {"initMouseEvent",
       "view detail screenX screenY clientX clientY ctrlKey altKey shiftKey metaKey "
       "button relatedTarget"},
      {"initKeyboardEvent", "view - location ctrlKey altKey shiftKey metaKey"},
      {"initCompositionEvent", "view data"},
      {"initTextEvent", "view data"},
      {"initCustomEvent", "detail"},
      {"initMessageEvent", "data origin lastEventId source ports"},
      {"initStorageEvent", "key oldValue newValue url storageArea"}};
  size_t method = 0;
  while (method < sizeof methods / sizeof *methods &&
         strcmp(name, methods[method][0])) {
    method++;
  }
  if (method == sizeof methods / sizeof *methods) {
    return 0;
  }
  ZxValue *values = state.heap->items;
  int class = (int)values[EVENT_CLASS].number;
  need_arguments(r, event_classes[class].name, name, count, 1);
  /* Reject a bad final argument before mutating an existing event. */
  if (!strcmp(name, "initStorageEvent") && count > 7 && args[7].type != ZX_NULL &&
      args[7].type != ZX_VOID && !is_event_part(r, args[7], "Storage")) {
    dom_exception(r, "TypeError", "Expected a Storage object");
  }
  if (zx_truth(values[EVENT_RUNNING])) {
    return 1;
  }
  values[EVENT_TYPE] = zx_text(r, args[0]);
  values[EVENT_READY] = zx_boolean(1);
  values[EVENT_BUBBLES] = zx_boolean(count > 1 && zx_truth(args[1]));
  values[EVENT_CANCELABLE] = zx_boolean(count > 2 && zx_truth(args[2]));
  values[EVENT_STOPPED] = values[EVENT_HALTED] = values[EVENT_PREVENTED] =
      values[EVENT_TRUSTED] = zx_boolean(0);
  values[EVENT_TARGET] = zx_null();
  size_t next = 3;
  for (const char *at = methods[method][1]; *at; next++) {
    size_t length = strcspn(at, " ");
    char key[32];
    snprintf(key, sizeof key, "%.*s", (int)length, at);
    at += length + (at[length] == ' ');
    EventPart part;
    int owner, slot = *key == '-' ? 0 : event_slot(class, key, &part, &owner);
    if (slot) {
      values[slot] = next < count && args[next].type != ZX_VOID
                         ? part_value(r, args[next], class, owner, &part)
                     : token_in("Touch MessagePort", part.initial)
                         ? values[slot]
                         : first_value(r, &part);
    }
  }
  return 1;
}

static ZxValue event_method(ZxRuntime *r, ZxValue state, const char *name,
                            const ZxValue *args, size_t count) {
  ZxValue *values = state.heap->items;
  if (!strcmp(name, "preventDefault")) {
    prevent_event(state);
  } else if (!strcmp(name, "stopPropagation")) {
    values[EVENT_STOPPED] = zx_boolean(1);
  } else if (!strcmp(name, "stopImmediatePropagation")) {
    values[EVENT_STOPPED] = values[EVENT_HALTED] = zx_boolean(1);
  } else if (!strcmp(name, "composedPath")) {
    return composed_path(r, state);
  } else if (!strcmp(name, "getModifierState")) {
    need_arguments(r, event_classes[(int)values[EVENT_CLASS].number].name, name, count,
                   1);
    char *key = zx_to_utf8(r, zx_text(r, args[0]));
    int down = event_modifier(r, state, key);
    free(key);
    return zx_boolean(down);
  } else if (token_in("getCoalescedEvents getPredictedEvents getTargetRanges", name)) {
    int ranges = !strcmp(name, "getTargetRanges");
    const char *key = ranges                                ? "targetRanges"
                      : !strcmp(name, "getPredictedEvents") ? "predictedEvents"
                                                            : "coalescedEvents";
    if (!event_class_is((int)values[EVENT_CLASS].number,
                        ranges ? "InputEvent" : "PointerEvent")) {
      dom_exception(r, "TypeError", "Illegal invocation");
    }
    ZxValue items = known_part(state, key);
    if (items.type != ZX_ARRAY) {
      return zx_array(r, NULL, 0);
    }
    ZxValue result = zx_array(r, items.heap->items, items.heap->length);
    if (ranges) {
      ZxRoots roots = {r->roots, &result, 1};
      r->roots = &roots;
      for (size_t i = 0; i < result.heap->length; i++) {
        result.heap->items[i] = static_range(r, list_state(items.heap->items[i]));
      }
      r->roots = roots.parent;
    }
    return result;
  } else if (!strcmp(name, "item")) {
    ZxValue list = values[1];
    double at = count ? event_number(r, args[0], 1) : 0;
    return at >= 0 && at < (double)list.heap->length ? list.heap->items[(size_t)at]
                                                     : zx_null();
  } else if (!strcmp(name, "values")) {
    ZxValue walk = zx_get(r, values[1], well_known(r, "iterator"));
    return zx_call_this(r, walk, values[1], NULL, 0);
  } else {
    init_method(r, state, name, args, count);
  }
  return zx_void();
}

static void define_with(ZxRuntime *r, ZxValue object, ZxValue key, ZxValue desc) {
  ZxValue args[] = {object, key, desc};
  zx_call(r, zx_builtin(r, ZX_BUILTIN_PROPERTY_DEFINE), args, 3);
}

/* The constants of the class NAME, for its constructor and its prototype. */
static void event_constants(ZxRuntime *r, const char *name, ZxValue object) {
  static const struct {
    const char *class, *names[4];
  } constants[] = {
      {"Event", {"NONE", "CAPTURING_PHASE", "AT_TARGET", "BUBBLING_PHASE"}},
      {"WheelEvent", {"DOM_DELTA_PIXEL", "DOM_DELTA_LINE", "DOM_DELTA_PAGE", NULL}},
      {"KeyboardEvent",
       {"DOM_KEY_LOCATION_STANDARD", "DOM_KEY_LOCATION_LEFT", "DOM_KEY_LOCATION_RIGHT",
        "DOM_KEY_LOCATION_NUMPAD"}}};

  for (size_t i = 0; i < sizeof constants / sizeof *constants; i++) {
    for (int j = 0; j < 4 && !strcmp(constants[i].class, name); j++) {
      if (constants[i].names[j]) {
        ZxValue desc = property_of(r, zx_number(j), 0, 1);
        put(r, desc, "configurable", zx_boolean(0));
        define_with(r, object, zx_utf8(r, constants[i].names[j]), desc);
      }
    }
  }
}

static void make_event_class(ZxRuntime *r, int class, ZxValue *kept) {
  const char *name = event_classes[class].name;
  int above = event_class_named(event_classes[class].parent);
  ZxValue base = above < 0 ? zx_void() : event_prototype(r, above);
  ZxValue key = zx_utf8(r, name), number = zx_number(class);
  ZxValue type = zx_native_closure(r, event_constructor, &number, 1);
  ZxRoots roots = {r->roots, &type, 1};
  r->roots = &roots;
  give_prototype(r, type, key);
  define_hidden(r, type, "length",
                zx_number(token_in("BeforeUnloadEvent TextEvent TouchList", name) ? 0
                          : strchr(event_classes[class].parts, '!') && above >= 0 ? 2
                                                                                  : 1),
                0);
  ZxValue fields = class_fields(r);
  if (fields.type != ZX_OBJECT) {
    fields = field(r, host_state(r).heap->items[0], "defaultView");
  }
  if (fields.type == ZX_OBJECT) { /* A document without a window names none. */
    define_hidden(r, fields, name, type, 1);
  }
  ZxValue proto = *kept = field(r, type, "prototype");
  if (above >= 0) {
    link_parent(r, proto, base);
    ZxValue pair[] = {type, field(r, base, "constructor")};
    zx_call(r, zx_builtin(r, ZX_BUILTIN_PARENT_SET), pair, 2);
  }
  EventPart part, own;
  for (const char *at = event_classes[class].parts; next_part(&at, &part);) {
    if (part.kind == PART_SEQUENCE && strcmp(part.name, "fontfaces")) {
      continue;
    }
    int owner, slot = event_slot(class, part.name, &own, &owner);
    ZxValue desc = zx_object(r, NULL, NULL, 0),
            context = slot ? zx_number(slot) : zx_utf8(r, part.name);
    char title[48];
    snprintf(title, sizeof title, "get %s", part.name);
    ZxValue getter[] = {number, context};
    put(r, desc, "get",
        receiver_function(r, event_getter, zx_array(r, getter, 2), title, 0));
    if (token_in("returnValue cancelBubble", part.name)) {
      *title = 's';
      put(r, desc, "set", receiver_function(r, event_setter, context, title, 1));
    }
    put(r, desc, "enumerable", zx_boolean(1));
    put(r, desc, "configurable", zx_boolean(1));
    define_with(r, proto, zx_utf8(r, part.name), desc);
  }
  event_constants(r, name, type);
  event_constants(r, name, proto);
  for (const char *at = event_classes[class].methods; *at;) {
    size_t length = strcspn(at, " ");
    char method[32];
    snprintf(method, sizeof method, "%.*s", (int)length, at);
    define_with(r, proto, zx_utf8(r, method),
                property_of(r, shared_function(r, method), 1, 1));
    at += length + (at[length] == ' ');
  }
  if (!strcmp(name, "TouchList")) {
    define_with(r, proto, well_known(r, "iterator"),
                property_of(r, shared_function(r, "values"), 1, 0));
  }
  r->roots = roots.parent;
}

/* The prototype of a class of events in the page or worker that runs. */
static ZxValue event_prototype(ZxRuntime *r, int class) {
  ZxValue document = host_state(r).heap->items[0];
  Node *doc = zx_userdata_data(document, &node_class);
  /* A window keeps them after the classes of its nodes. */
  ZxHeap *own =
      doc && doc->node_classes.type == ZX_ARRAY ? doc->node_classes.heap : NULL;
  ZxValue *kept = own ? own->items + own->length - EVENT_CLASSES + class
                      : events_of(r) + EVENTS_CLASSES + class * EVENTS_EACH + 2;
  if (kept->type == ZX_VOID) {
    make_event_class(r, class, kept);
  }
  return *kept;
}
