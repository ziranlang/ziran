/* A Window is owned by the active document. The accessor keeps expando
 * properties separate from named elements, which follow tree mutations. */
static ZxValue option_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  (void)fn;
  Node *node = create_element(r, zx_utf8(r, "option"));
  if (count && args[0].type != ZX_VOID) {
    replace_content(r, node, args[0], 0);
  }
  if (count > 1 && args[1].type != ZX_VOID) {
    write_attribute(r, node, "value", args[1], 0);
  }
  if (count > 2 && zx_truth(args[2])) {
    write_attribute(r, node, "selected", zx_utf8(r, ""), 0);
  }
  node->checked = zx_boolean(count > 3 && zx_truth(args[3]));
  return node->self;
}

#include "dom_webgl.h"

static ZxValue window_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  Node *doc = unwrap(fn.heap->items[0]);
  ZxValue fields = fn.heap->items[1];
  if (args[1].type == ZX_NUMBER && count == 2) {
    return args[1].number >= 0 ? named_frame(r, doc, NULL, args[1].number) : zx_void();
  }
  char name[64];
  member_name(args[1], name);
  if ((cross_origin_window(r, doc) && (count == 3 || !token_in(cross_members, name))) ||
      (doc->opaque_origin && token_in("localStorage sessionStorage", name))) {
    dom_exception(r, "SecurityError", "sandboxed frame has an opaque origin");
  }
  if (!strcmp(name, "closed")) {
    return zx_boolean(doc->closed);
  }
  if (!strcmp(name, "length")) {
    return named_frame(r, doc, NULL, -1);
  }
  /* Cross-origin callable members must not expose a replacement function
   * installed by the other document. */
  if (cross_origin_window(r, doc) && token_in("close focus blur", name)) {
    ZxValue pair[] = {doc->self, args[1]};
    return zx_native_closure(r, window_function, pair, 2);
  }
  if (cross_origin_window(r, doc) && !strcmp(name, "then")) {
    return zx_void();
  }
  if (count == 3 && window_has_handler(name)) {
    ZxValue value = handler_value(args[2]);
    if (value.type == ZX_FUNCTION && !strcmp(name, "onresize")) {
      watch_viewport(r, doc, zx_void());
    }
    write_expando(r, fn, args[1], value, args[0]);
    place_handler(r, doc->window_listeners, zx_utf8(r, handler_type(name)),
                  value.type != ZX_NULL, 0);
    return zx_void();
  }
  if (!strcmp(name, "event") && !zx_has(r, fields, args[1])) {
    return host_state(r).heap->items[HOST_EVENT];
  }
  if (count == 3) {
    write_expando(r, fn, args[1],
                  token_in("name status", name) ? zx_text(r, args[2]) : args[2],
                  args[0]);
    return zx_void();
  }
  if (token_in("window self globalThis frames", name)) {
    return args[0];
  }
  if (!strcmp(name, "document")) {
    return doc->self;
  }
  if (!strcmp(name, "frameElement")) {
    return doc->frame.type == ZX_VOID ? zx_null() : doc->frame;
  }
  if (!strcmp(name, "parent") || !strcmp(name, "top")) {
    while (doc->frame.type == ZX_USERDATA) {
      doc = tree_root(unwrap(doc->frame));
      if (!strcmp(name, "parent")) {
        break;
      }
    }
    return doc->window;
  }
  if (token_in("scrollY pageYOffset", name)) {
    return zx_number(doc->scroll_y);
  }
  if (token_in("innerWidth innerHeight", name)) {
    return zx_number(viewport_size(r, doc, !strcmp(name, "innerWidth")));
  }
  ZxValue result = zx_get(r, fields, args[1]);
  if (result.type == ZX_OBJECT) {
    result = accessor_value(r, fn, args[1], result, args[0]);
  } else if (result.type == ZX_VOID) {
    int flags = property_flags(r, fn.heap->items[2], args[1]);
    if (flags & PROPERTY_LAZY) {
      result = gpu_interface_name(name) ? gpu_type(r, gpu_scope(r, fields), name)
                                        : webgl_global(r, fn, name);
      zx_set(r, fields, args[1], result);
      zx_set(r, fn.heap->items[2], args[1], zx_number(flags & ~PROPERTY_LAZY));
    } else if (!(flags & PROPERTY_GONE) && !zx_has(r, fields, args[1])) {
      result = window_class(r, doc, name);
      if (result.type == ZX_VOID && !cross_origin_window(r, doc)) {
        result = make_member(r, doc, fn, args[1], name);
      }
    }
  }
  if (result.type != ZX_VOID) {
    return result;
  }
  if (window_has_handler(name)) {
    Node *body = page_body(doc);
    return body && window_handler(body, name) ? node_handler(r, body, name) : zx_null();
  }
  ZxValue frame = named_frame(r, doc, name, -1);
  if (frame.type != ZX_VOID) {
    return frame;
  }
  ZxValue named = find_element(doc, name, 1);
  return named.type == ZX_NULL ? zx_void() : named;
}

#include "dom_storage.h"
#include "dom_channels.h"
#include "dom_file_reader.h"
#include "dom_xhr.h"
#include "dom_memory.h"
#include "dom_rtc.h"
#include "dom_performance.h"

/* Use the same array storage and methods as the main realm. Only the
 * constructor and prototype identities belong to the child Window. */
static ZxValue realm_array(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  ZxValue result = zx_call(r, zx_builtin(r, ZX_BUILTIN_ARRAY), args, count);
  result.heap->array_prototype = fn.heap->items[0].heap;
  return result;
}

static ZxValue realm_array_instance(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                    size_t count) {
  (void)r;
  return zx_boolean(count && args[0].type == ZX_ARRAY &&
                    args[0].heap->array_prototype == fn.heap->items[0].heap);
}

static ZxValue window_array(ZxRuntime *r, Node *doc) {
  if (doc->self.heap == host_state(r).heap->items[0].heap) {
    return zx_builtin(r, ZX_BUILTIN_ARRAY);
  }
  ZxValue prototype = zx_object(r, NULL, NULL, 0), props = zx_object(r, NULL, NULL, 0);
  ZxValue captures[] = {prototype, props};
  ZxValue ctor = zx_native_closure(r, realm_array, captures, 2);
  ctor.heap->function_properties = ctor.heap->items + 1;
  put(r, prototype, "constructor", ctor);
  put(r, props, "prototype", prototype);
  put(r, props, "isArray", zx_builtin(r, 20));
  put(r, props, "@@hasInstance",
      zx_native_closure(r, realm_array_instance, &prototype, 1));
  return ctor;
}

/* The constructor of functions of a document. The program's own realm shares the
 * constructor of its functions, if the image names their parent at all. */
static ZxValue document_function(ZxRuntime *r, Node *doc) {
  if (doc->self.heap == host_state(r).heap->items[0].heap) {
    ZxValue name = zx_utf8(r, "Function");
    ZxValue parent = zx_call(r, zx_builtin(r, ZX_BUILTIN_PROTOTYPE), &name, 1);
    if (parent.type == ZX_OBJECT || parent.type == ZX_FUNCTION) {
      return zx_get(r, parent, zx_utf8(r, "constructor"));
    }
  }
  return zx_native_closure(r, function_constructor, &doc->self, 1);
}

#include "dom_origin.h"

static void create_window(ZxRuntime *r, Node *doc, ZxValue proxy, DocumentLoad *load) {
  doc->load_phase = 1;
  if (!load->received) {
    load->received = monotonic_ms();
  }
  /* Only a page's Window agent may not block. A command has a document, made
   * as soon as it reads a timer or the clock, but no window of its own. */
  if (r->program.view >= 0) {
    r->nonblocking_agent = 1;
  }
  static const ZxClass cls = {"Window", NULL, NULL};
  ZxValue fields = zx_object(r, NULL, NULL, 0);
  ZxValue captures[WINDOW_CAPTURE_COUNT] = {doc->self,
                                            fields,
                                            zx_object(r, NULL, NULL, 0),
                                            zx_object(r, NULL, NULL, 0),
                                            zx_object(r, NULL, NULL, 0),
                                            [WINDOW_WEBGL] = zx_void(),
                                            [WINDOW_WEBGL2] = zx_void(),
                                            [WINDOW_GL_PRECISION] = zx_void()};
  ZxValue accessor =
      zx_native_closure(r, window_access, captures, WINDOW_CAPTURE_COUNT);
  if (proxy.type == ZX_USERDATA) {
    doc->window = proxy;
    proxy.heap->items[0] = accessor;
  } else {
    doc->window = zx_userdata(r, &cls, NULL, accessor);
  }
  put(r, fields, "Array", window_array(r, doc));
  init_history(r, doc, fields);
  init_timers(r, fields);
  init_events(r, fields);
  put(r, fields, "MutationRecord", zx_native_closure(r, illegal_constructor, NULL, 0));
  put(r, fields, "MutationObserver",
      zx_native_closure(r, mutation_constructor, NULL, 0));
  websocket_globals(r, fields, doc);
  window_events(r, doc, fields);
  put(r, fields, "VTTCue", zx_native_closure(r, vtt_cue, NULL, 0));
  sanitizer_globals(r, fields);
  put(r, fields, "DOMParser", zx_builtin(r, ZX_BUILTIN_DOM_PARSER));
  put(r, fields, "DataTransfer", zx_native_closure(r, data_transfer, &fields, 1));
  put(r, fields, "DataTransferItem",
      zx_native_closure(r, illegal_constructor, NULL, 0));
  put(r, fields, "DataTransferItemList",
      zx_native_closure(r, illegal_constructor, NULL, 0));
  put(r, fields, "ValidityState", zx_native_closure(r, illegal_constructor, NULL, 0));
  put(r, fields, "CustomStateSet", zx_native_closure(r, illegal_constructor, NULL, 0));
  put(r, fields, "ElementInternals",
      zx_native_closure(r, illegal_constructor, NULL, 0));
  put(r, fields, "IdleDeadline", zx_native_closure(r, illegal_constructor, NULL, 0));
  put(r, fields, "FileList", zx_native_closure(r, illegal_constructor, NULL, 0));
  put(r, fields, "navigator", navigator_object(r, fields, doc));
  custom_globals(r, doc, fields);
  put(r, fields, "find", zx_native_closure(r, find_in_page, &doc->self, 1));
  put(r, fields, "MessageChannel", zx_native_closure(r, message_channel, NULL, 0));
  resource_constructors(r, doc, fields);
  put(r, fields, "Symbol", zx_builtin(r, ZX_BUILTIN_SYMBOL));
  put(r, fields, "FormData", zx_native_closure(r, form_data, NULL, 0));
  put(r, fields, "URLSearchParams", zx_native_closure(r, search_params, NULL, 0));
  put(r, fields, "postMessage", zx_native_closure(r, post_message, &doc->self, 1));
  const char *ops[] = {"open", "stop"};
  for (size_t i = 0; i < sizeof ops / sizeof *ops; i++) {
    ZxValue pair[] = {doc->self, zx_utf8(r, ops[i])};
    put(r, fields, ops[i], zx_native_closure(r, window_action, pair, 2));
  }
  display_globals(r, doc, fields);
  put(r, fields, "isSecureContext", zx_boolean(DOM_SECURE_CONTEXT));
  put(r, fields, "crossOriginIsolated", zx_boolean(0));
  put(r, fields, "getSelection", zx_native_closure(r, window_selection, &doc->self, 1));
  put(r, fields, "getComputedStyle", zx_native_closure(r, computed_style, NULL, 0));
  put(r, fields, "matchMedia", zx_native_closure(r, match_media, &doc->self, 1));
  canvas_globals(r, fields);
  origin_globals(r, fields);
  worker_globals(r, fields);
  audio_globals(r, fields);
  ZxValue css = zx_object(r, NULL, NULL, 0);
  put(r, css, "supports", zx_native_closure(r, supports_css, NULL, 0));
  put(r, css, "escape", zx_native_closure(r, escape_css, NULL, 0));
  put(r, css, "registerProperty",
      zx_native_closure(r, register_property, &doc->self, 1));
  put(r, fields, "CSS", css);
  put(r, fields, "fetch", zx_native_closure(r, window_fetch, &doc->self, 1));
  put(r, fields, "opener", zx_null());
  put(r, fields, "XMLSerializer", zx_native_closure(r, xml_serializer, NULL, 0));
  put(r, fields, "XPathEvaluator", zx_native_closure(r, xpath_evaluator, NULL, 0));
  put(r, fields, "XPathExpression", zx_native_closure(r, illegal_constructor, NULL, 0));
  put(r, fields, "XPathResult", zx_native_closure(r, illegal_constructor, NULL, 0));
  channel_globals(r, doc, fields);
  reader_globals(r, fields);
  xhr_globals(r, fields, doc);
  memory_globals(r, doc, fields);
  put(r, fields, "Request", zx_native_closure(r, request_constructor, &doc->self, 1));
  put(r, fields, "Response", response_class(r));
  put(r, fields, "Headers", zx_native_closure(r, headers_constructor, NULL, 0));
  module_globals(r, doc, fields);
  rtc_globals(r, fields);
  performance_globals(r, doc, fields, load);
  put(r, fields, "originAgentCluster", zx_boolean(doc->opaque_origin || doc->isolated));
  error_globals(r, fields);
  put(r, fields, "eval", zx_native_closure(r, window_eval, &doc->self, 1));
  put(r, fields, "Function", document_function(r, doc));
  init_host_constructors(r, fields, doc->window);
  init_classes(r, fields);
  init_validity(r, fields);
  init_xpath_result(r, fields);
  init_xpath_evaluator(r, fields);
  link_parent(r, doc->registry, class_prototype(r, fields, "CustomElementRegistry"));
  init_node_classes(r, doc);
  typed_style_globals(r, doc, fields, css);
  animation_globals(r, doc, fields);
  library_members(r, doc, fields);
  highlight_globals(r, fields, css);
  codec_globals(r, doc, fields);
  capture_globals(r, fields);
  media_globals(r, fields);
  text_track_globals(r, fields);
  gpu_install(r, fields, doc);
  init_storage(r, doc, fields, "localStorage");
  init_storage(r, doc, fields, "sessionStorage");
  for (size_t i = 0; i < fields.heap->length; i++) {
    ZxValue key = fields.heap->keys[i];
    if (key.heap->length && key.heap->text[0] <= 'Z') {
      /* Classes are not listed. */
      zx_set(r, captures[2], key, zx_number(PROPERTY_WRITE | PROPERTY_CONFIG));
    }
  }
  /* Nor are these names of the language. */
  put(r, captures[2], "eval", zx_number(PROPERTY_WRITE | PROPERTY_CONFIG));
  put(r, captures[2], "globalThis", zx_number(PROPERTY_WRITE | PROPERTY_CONFIG));
  /* Expose the names to ownKeys without allocating their constants for every page. */
  for (int i = 0; gpu_interfaces[i].name; i++) {
    const char *name = gpu_interfaces[i].name;
    put(r, fields, name, zx_void());
    put(r, captures[2], name,
        zx_number(PROPERTY_WRITE | PROPERTY_CONFIG | PROPERTY_LAZY));
  }
  for (int i = 0; i < WG_KINDS + 3; i++) {
    const char *name = i < WG_KINDS ? webgl_names[i] : webgl_interfaces[i - WG_KINDS];
    put(r, fields, name, zx_void());
    put(r, captures[2], name,
        zx_number(PROPERTY_WRITE | PROPERTY_CONFIG | PROPERTY_LAZY));
  }
}
