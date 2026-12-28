#include "../../../modules/ip/ip.h"

/* The values exchanged during WebRTC signaling do not require a network
 * connection. Keep the supplied candidate intact even when it cannot be
 * parsed. Only a valid candidate supplies the derived, read-only fields. */
enum {
  ICE_TEXT,
  ICE_MID,
  ICE_INDEX,
  ICE_USERNAME,
  ICE_FOUNDATION,
  ICE_COMPONENT,
  ICE_PROTOCOL,
  ICE_PRIORITY,
  ICE_ADDRESS,
  ICE_PORT,
  ICE_TYPE,
  ICE_TCP,
  ICE_RELATED_ADDRESS,
  ICE_RELATED_PORT,
  ICE_FIELDS
};

enum {
  ICE_JSON = ICE_FIELDS,
  SDP_TYPE,
  SDP_TEXT,
  SDP_SET_TYPE,
  SDP_SET_TEXT,
  SDP_JSON
};

static const char *const ice_names[ICE_FIELDS] = {
    "candidate", "sdpMid",   "sdpMLineIndex",  "usernameFragment", "foundation",
    "component", "protocol", "priority",       "address",          "port",
    "type",      "tcpType",  "relatedAddress", "relatedPort"};

static int ice_unsigned(const char *s, unsigned limit, unsigned *value) {
  if (!s || !*s) {
    return 0;
  }
  unsigned n = 0;
  while (*s) {
    unsigned digit = (unsigned)(*s++ - '0');
    if (digit > 9 || n > (limit - digit) / 10) {
      return 0;
    }
    n = n * 10 + digit;
  }
  *value = n;
  return 1;
}

/* Keep empty fields visible: a doubled space in the fixed part is invalid. */
static char *ice_token(char **at) {
  char *part = *at;
  if (part) {
    char *end = strchr(part, ' ');
    if (end) {
      *end++ = 0;
    }
    *at = end;
  }
  return part;
}

/* Hostnames pass through unchanged. IPv6 uses bracketed host form. */
static ZxValue ice_address(ZxRuntime *r, const char *s) {
  ZiranIp ip;
  size_t length = strlen(s);
  if (length > 45 || !ip_parse(s, (int)length, &ip) || ip.size != 16) {
    return zx_utf8(r, s);
  }
  char host[48] = "[";
  ip_format(&ip, host + 1);
  strcat(host, "]");
  return zx_utf8(r, host);
}

static void parse_ice(ZxRuntime *r, char *line, ZxValue *fields) {
  size_t len = strcspn(line, "\r\n");
  if (line[len] && strcmp(line + len, "\r\n") && strcmp(line + len, "\n")) {
    return;
  }
  line[len] = 0;
  if (!strncmp(line, "a=", 2)) {
    line += 2;
  }
  if (strncmp(line, "candidate:", 10)) {
    return;
  }
  line += 10;
  char *fixed[8];
  for (int i = 0; i < 8; i++) {
    fixed[i] = ice_token(&line);
    if (!fixed[i] || !*fixed[i]) {
      return;
    }
  }
  unsigned component, priority, port, related_port = 0;
  int udp = !strcasecmp(fixed[2], "udp"), tcp = !strcasecmp(fixed[2], "tcp");
  if ((!udp && !tcp && strcasecmp(fixed[2], "ssltcp")) ||
      !ice_unsigned(fixed[1], 2147483647, &component) ||
      !ice_unsigned(fixed[3], UINT32_MAX, &priority) ||
      !ice_unsigned(fixed[5], 65535, &port) || strcmp(fixed[6], "typ") ||
      !token_in("host srflx prflx relay", fixed[7])) {
    return;
  }
  const char *related = NULL, *mode = udp ? NULL : "passive";
  while (line) {
    char *key = ice_token(&line), *value = ice_token(&line);
    if (!value) {
      break;
    }
    if (!strcmp(key, "raddr")) {
      related = value;
    } else if (!strcmp(key, "rport")) {
      if (!ice_unsigned(value, 65535, &related_port)) {
        return;
      }
    } else if (!strcmp(key, "tcptype")) {
      if (udp || !*value || !token_in("active passive so", value)) {
        return;
      }
      mode = value;
    } else if (!strcmp(key, "generation") || !strcmp(key, "network-id") ||
               !strcmp(key, "network-cost")) {
      unsigned ignored;
      if (!ice_unsigned(value, !strcmp(key, "generation") ? UINT32_MAX : 65535,
                        &ignored)) {
        return;
      }
    }
  }
  fields[ICE_FOUNDATION] = zx_utf8(r, fixed[0]);
  if (component == 1 || component == 2) {
    fields[ICE_COMPONENT] = zx_utf8(r, component == 1 ? "rtp" : "rtcp");
  }
  if (udp || tcp) {
    fields[ICE_PROTOCOL] = zx_utf8(r, udp ? "udp" : "tcp");
  }
  fields[ICE_PRIORITY] = zx_number(priority);
  fields[ICE_ADDRESS] = ice_address(r, fixed[4]);
  fields[ICE_PORT] = zx_number(port);
  fields[ICE_TYPE] = zx_utf8(r, fixed[7]);
  if (mode) {
    fields[ICE_TCP] = zx_utf8(r, mode);
  }
  if (related && *related) {
    fields[ICE_RELATED_ADDRESS] = ice_address(r, related);
    fields[ICE_RELATED_PORT] = zx_number(related_port);
  }
}

static ZxValue rtc_field(ZxRuntime *r, ZxValue dict, const char *name,
                         ZxValue initial) {
  ZxValue value = webidl_object(dict) ? field(r, dict, name) : zx_void();
  if (value.type == ZX_VOID) {
    return initial;
  }
  return initial.type == ZX_STRING ? zx_text(r, value) : value;
}

static ZxValue rtc_description_type(ZxRuntime *r, ZxValue value) {
  ZxValue text = zx_text(r, value);
  const char *const types[] = {"offer", "answer", "pranswer", "rollback"};
  for (int i = 0; i < 4; i++) {
    if (zx_same_value(text, zx_utf8(r, types[i]))) {
      return text;
    }
  }
  dom_exception(r, "TypeError", "Invalid session description type");
}

static ZxValue rtc_value_ctor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  dom_exception(r, "TypeError", "WebRTC constructors require new");
}

enum { RTC_SESSION, RTC_ICE, RTC_ERROR };

static ZxValue construct_rtc_error(ZxRuntime *, ZxValue, ZxValue);

static ZxValue construct_rtc_value(ZxRuntime *r, ZxValue ctor, ZxValue args) {
  if (ctor.heap->items[0].number == RTC_ERROR) {
    return construct_rtc_error(r, ctor, args);
  }
  ZxValue dict = args.heap->length ? args.heap->items[0] : zx_void();
  if (dict.type != ZX_VOID && dict.type != ZX_NULL && !webidl_object(dict)) {
    dom_exception(r, "TypeError", "Expected a dictionary");
  }
  int ice = ctor.heap->items[0].number == RTC_ICE;
  ZxValue live[] = {zx_array(r, NULL, ice ? ICE_FIELDS : 2), zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  ZxValue *slots = live[0].heap->items;
  if (ice) {
    for (int i = 0; i < ICE_FIELDS; i++) {
      slots[i] = zx_null();
    }
    /* Read dictionary members in Web IDL order, including conversion hooks. */
    slots[ICE_TEXT] = rtc_field(r, dict, "candidate", zx_utf8(r, ""));
    slots[ICE_INDEX] =
        event_scalar(r, rtc_field(r, dict, "sdpMLineIndex", zx_null()), "u16?");
    slots[ICE_MID] = event_scalar(r, rtc_field(r, dict, "sdpMid", zx_null()), "text?");
    slots[ICE_USERNAME] =
        event_scalar(r, rtc_field(r, dict, "usernameFragment", zx_null()), "text?");
    if (slots[ICE_MID].type == ZX_NULL && slots[ICE_INDEX].type == ZX_NULL) {
      dom_exception(r, "TypeError", "An ICE candidate needs an SDP mid or line index");
    }
    size_t length;
    char *line = zx_to_utf8_bytes(r, slots[ICE_TEXT], &length);
    if (!memchr(line, 0, length)) {
      parse_ice(r, line, slots);
    }
    free(line);
  } else {
    slots[1] = rtc_field(r, dict, "sdp", zx_utf8(r, ""));
    ZxValue type = rtc_field(r, dict, "type", zx_void());
    slots[0] = type.type == ZX_VOID ? zx_null() : rtc_description_type(r, type);
  }
  ZxValue init[] = {zx_void(),
                    host_state(r).heap->items[ice ? HOST_ICE_KEY : HOST_SDP_KEY],
                    zx_utf8(r, ice ? "RTCIceCandidate" : "RTCSessionDescription"),
                    live[0], field(r, ctor, "prototype")};
  live[1] = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), init, 5);
  r->roots = roots.parent;
  return live[1];
}

static ZxValue rtc_member(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  int op = (int)args[0].number, ice = op <= ICE_JSON;
  ZxValue call = args[1],
          keys[] = {call.heap->items[0],
                    host_state(r).heap->items[ice ? HOST_ICE_KEY : HOST_SDP_KEY]};
  ZxValue state = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), keys, 2);
  if (state.type != ZX_ARRAY) {
    dom_exception(r, "TypeError", "Illegal WebRTC invocation");
  }
  ZxValue *slots = state.heap->items;
  if (ice && op < ICE_FIELDS) {
    return slots[op];
  }
  if (op == SDP_TYPE || op == SDP_TEXT) {
    return slots[op - SDP_TYPE];
  }
  if (op == SDP_SET_TYPE || op == SDP_SET_TEXT) {
    ZxValue value = call.heap->length > 1 ? call.heap->items[1] : zx_void();
    slots[op - SDP_SET_TYPE] = value.type == ZX_NULL || value.type == ZX_VOID
                                   ? zx_null()
                               : op == SDP_SET_TYPE ? rtc_description_type(r, value)
                                                    : zx_text(r, value);
    return zx_void();
  }
  ZxValue out = zx_object(r, NULL, NULL, 0);
  ZxRoots roots = {r->roots, &out, 1};
  r->roots = &roots;
  if (ice) {
    for (int i = ICE_TEXT; i <= ICE_USERNAME; i++) {
      if (i == ICE_INDEX && slots[i].type == ZX_NULL) {
        continue;
      }
      put(r, out, ice_names[i], slots[i].type == ZX_NULL ? zx_utf8(r, "") : slots[i]);
    }
  } else {
    put(r, out, "type", slots[0]);
    put(r, out, "sdp", slots[1]);
  }
  r->roots = roots.parent;
  return out;
}

/* RTCError carries the DOMException fields and six additional read-only
 * fields. Read dictionary members in Web IDL order before the message. */
static const char *const rtc_error_names[] = {"errorDetail",   "httpRequestStatusCode",
                                              "receivedAlert", "sctpCauseCode",
                                              "sdpLineNumber", "sentAlert"};

static ZxValue rtc_detail(ZxRuntime *r, ZxValue value) {
  static const char *const details[] = {"data-channel-failure",
                                        "dtls-failure",
                                        "fingerprint-failure",
                                        "hardware-encoder-error",
                                        "hardware-encoder-not-available",
                                        "sctp-failure",
                                        "sdp-syntax-error"};
  ZxValue text = zx_text(r, value);
  for (size_t i = 0; i < sizeof details / sizeof *details; i++) {
    if (zx_same_value(text, zx_utf8(r, details[i]))) {
      return text;
    }
  }
  dom_exception(r, "TypeError", "Invalid WebRTC error detail");
}

static ZxValue construct_rtc_error(ZxRuntime *r, ZxValue ctor, ZxValue args) {
  if (!args.heap->length || !webidl_object(args.heap->items[0])) {
    dom_exception(r, "TypeError", "Expected an RTCErrorInit dictionary");
  }
  ZxValue init = args.heap->items[0], data[RTC_ERROR_SLOTS] = {0};
  ZxRoots roots = {r->roots, data, RTC_ERROR_SLOTS};
  r->roots = &roots;
  data[1] = zx_utf8(r, "OperationError");
  data[2] = zx_number(0);
  data[EXCEPTION_SLOTS] = rtc_detail(r, field(r, init, rtc_error_names[0]));
  for (int i = 1; i < RTC_ERROR_SLOTS - EXCEPTION_SLOTS; i++) {
    ZxValue value = field(r, init, rtc_error_names[i]);
    if (value.type == ZX_VOID) {
      data[EXCEPTION_SLOTS + i] = zx_null();
      continue;
    }
    double number = webidl_number(r, value).number;
    number = isfinite(number) ? fmod(trunc(number), 0x1p32) : 0;
    if (number < 0) {
      number += 0x1p32;
    }
    /* The TLS alerts are unsigned. Status, cause and line are signed. */
    if (i != 2 && i != 5 && number >= 0x1p31) {
      number -= 0x1p32;
    }
    data[EXCEPTION_SLOTS + i] = zx_number(number + 0.0);
  }
  data[0] = args.heap->length > 1 && args.heap->items[1].type != ZX_VOID
                ? exception_text(r, args.heap->items[1])
                : zx_utf8(r, "");
  ZxValue result = exception_instance(r, ctor, "RTCError", data, RTC_ERROR_SLOTS);
  r->roots = roots.parent;
  return result;
}

static void rtc_error_global(ZxRuntime *r, ZxValue fields) {
  ZxValue kind = zx_number(RTC_ERROR), base = exception_class(r),
          ctor = zx_native_closure(r, rtc_value_ctor, &kind, 1);
  put(r, fields, "RTCError", ctor);
  give_prototype(r, ctor, zx_utf8(r, "RTCError"));
  define_with(r, ctor, zx_utf8(r, "length"), property_of(r, zx_number(1), 0, 0));
  ZxValue pair[] = {ctor, base};
  zx_call(r, zx_builtin(r, ZX_BUILTIN_PARENT_SET), pair, 2);
  ZxValue proto = field(r, ctor, "prototype");
  link_parent(r, proto, field(r, base, "prototype"));
  for (int i = 0; i < RTC_ERROR_SLOTS - EXCEPTION_SLOTS; i++) {
    webidl_getter(r, proto, rtc_error_names[i], exception_member, EXCEPTION_SLOTS + i);
  }
}

static void rtc_globals(ZxRuntime *r, ZxValue fields) {
  rtc_error_global(r, fields);
  for (int ice = 0; ice < 2; ice++) {
    const char *name = ice ? "RTCIceCandidate" : "RTCSessionDescription";
    ZxValue kind = zx_number(ice ? RTC_ICE : RTC_SESSION),
            ctor = zx_native_closure(r, rtc_value_ctor, &kind, 1);
    put(r, fields, name, ctor);
    give_prototype(r, ctor, zx_utf8(r, name));
    ZxValue proto = field(r, ctor, "prototype");
    put(r, proto, "toJSON",
        receiver_function(r, rtc_member, zx_number(ice ? ICE_JSON : SDP_JSON), "toJSON",
                          0));
    if (ice) {
      for (int i = 0; i < ICE_FIELDS; i++) {
        webidl_getter(r, proto, ice_names[i], rtc_member, i);
      }
    } else {
      for (int i = 0; i < 2; i++) {
        ZxValue desc = own_fields(r);
        put(r, desc, "get",
            receiver_function(r, rtc_member, zx_number(SDP_TYPE + i),
                              i ? "get sdp" : "get type", 0));
        put(r, desc, "set",
            receiver_function(r, rtc_member, zx_number(SDP_SET_TYPE + i),
                              i ? "set sdp" : "set type", 1));
        put(r, desc, "enumerable", zx_boolean(1));
        put(r, desc, "configurable", zx_boolean(1));
        define_with(r, proto, zx_utf8(r, i ? "sdp" : "type"), desc);
      }
    }
  }
}
