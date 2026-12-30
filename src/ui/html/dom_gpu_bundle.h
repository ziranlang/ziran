#ifndef ZIRAN_DOM_GPU_BUNDLE_H
#define ZIRAN_DOM_GPU_BUNDLE_H

/* Render bundles retain buffer references for submission-time
 * checks. The attachment layout is captured at encoding, never re-read from
 * mutable JavaScript descriptors when the bundle is executed. */
static void bundle_layout(ZxRuntime *r, ZxValue s, ZxValue d) {
  ZxValue formats = field(r, d, "colorFormats");
  if (formats.type != ZX_ARRAY) {
    dom_exception(r, "TypeError", "Expected render bundle color formats");
  }
  ZxValue colors = zx_array(r, NULL, 0);
  put(r, s, "formats", colors);
  unsigned samples = gr_member(r, d, s, "sampleCount", 1);
  size_t count = formats.heap->length;
  int valid = count <= 8 && (samples == 1 || samples == 4);
  int attached = 0;
  char name[64];
  for (size_t i = 0; i < count; i++) {
    ZxValue f = zx_get(r, formats, zx_number(i));
    if (f.type == ZX_NULL || f.type == ZX_VOID) {
      f = zx_null();
    } else {
      f = zx_text(r, f);
      gr_format(r, f, name);
      valid &= !strstr(name, "depth") && !strstr(name, "stencil") &&
               !strstr(name, "snorm") && !strstr(name, "ufloat");
      attached = 1;
    }
    zx_array_push(r, colors, f);
  }
  ZxValue depth = field(r, d, "depthStencilFormat");
  if (depth.type != ZX_VOID) {
    depth = zx_text(r, depth);
    gr_format(r, depth, name);
    valid &= strstr(name, "depth") != NULL || strstr(name, "stencil") != NULL;
    attached = 1;
    put(r, s, "depthStencilFormat", depth);
  }
  put(r, s, "depthReadOnly", zx_boolean(zx_truth(field(r, d, "depthReadOnly"))));
  put(r, s, "stencilReadOnly", zx_boolean(zx_truth(field(r, d, "stencilReadOnly"))));
  if (!valid || !attached || gr_dead(r, s)) {
    gr_invalid(r, s, "Invalid render bundle layout");
  }
}

static int bundle_matches(ZxRuntime *r, ZxValue pass, ZxValue s) {
  if (gr_dead(r, s) ||
      !zx_same_value(field(r, pass, "deviceState"), field(r, s, "deviceState")) ||
      !zx_same_value(field(r, pass, "depthStencilFormat"),
                     field(r, s, "depthStencilFormat")) ||
      !zx_same_value(field(r, pass, "sampleCount"), field(r, s, "sampleCount")) ||
      (zx_truth(field(r, pass, "depthReadOnly")) &&
       !zx_truth(field(r, s, "depthReadOnly"))) ||
      (zx_truth(field(r, pass, "stencilReadOnly")) &&
       !zx_truth(field(r, s, "stencilReadOnly")))) {
    return 0;
  }
  ZxValue a = field(r, pass, "formats"), b = field(r, s, "formats");
  for (size_t i = 0; i < a.heap->length || i < b.heap->length; i++) {
    if (!zx_same_value(i < a.heap->length ? a.heap->items[i] : zx_null(),
                       i < b.heap->length ? b.heap->items[i] : zx_null())) {
      return 0;
    }
  }
  return 1;
}

static ZxValue gpu_bundle_call(ZxRuntime *r, ZxValue state, const char *method,
                               const ZxValue *args, size_t n) {
  ZxValue d = n ? args[0] : zx_void();
  int create = !strcmp(method, "createRenderBundleEncoder");
  if (create || !strcmp(method, "finish")) {
    if (!webidl_object(d) && (create || (d.type != ZX_VOID && d.type != ZX_NULL))) {
      dom_exception(r, "TypeError", "Expected render bundle descriptor");
    }
    ZxValue s = own_fields(r);
    ZxRoots roots = {r->roots, &s, 1};
    r->roots = &roots;
    ZxValue label = webidl_object(d) ? field(r, d, "label") : zx_void();
    put(r, s, "label", label.type == ZX_VOID ? zx_utf8(r, "") : zx_text(r, label));
    if (create) {
      put(r, s, "deviceState", state);
      put(r, s, "commands", zx_array(r, NULL, 0));
      bundle_layout(r, s, d);
    } else {
      const char *keys[] = {"deviceState", "formats",       "depthStencilFormat",
                            "sampleCount", "depthReadOnly", "stencilReadOnly",
                            "commands"};
      for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) {
        put(r, s, keys[i], field(r, state, keys[i]));
      }
      if (gr_dead(r, state) || zx_truth(field(r, state, "finished")) ||
          zx_truth(field(r, state, "groups"))) {
        gr_invalid(r, s, "Invalid render bundle encoder");
      }
      put(r, state, "finished", zx_boolean(1));
      put(r, state, "commands", zx_void());
    }
    ZxValue out = gpu_new(r, field(r, state, "scope"),
                          create ? "GPURenderBundleEncoder" : "GPURenderBundle", s);
    r->roots = roots.parent;
    return out;
  }
  if (zx_truth(field(r, state, "finished"))) {
    gpu_validation(r, field(r, state, "deviceState"),
                   "Render encoder already finished");
    return zx_void();
  }
  if (!strcmp(method, "executeBundles")) {
    if (d.type != ZX_ARRAY) {
      dom_exception(r, "TypeError", "Expected render bundles");
    }
    ZxValue list = zx_array(r, NULL, 0);
    ZxRoots roots = {r->roots, &list, 1};
    r->roots = &roots;
    for (size_t i = 0; i < d.heap->length; i++) {
      zx_array_push(r, list,
                    gc_require(r, zx_get(r, d, zx_number(i)), "GPURenderBundle"));
    }
    /* Sequence getters can end the pass during argument conversion. */
    if (zx_truth(field(r, state, "finished"))) {
      r->roots = roots.parent;
      gpu_validation(r, field(r, state, "deviceState"), "Render pass already finished");
      return zx_void();
    }
    for (size_t i = 0; i < list.heap->length; i++) {
      ZxValue b = list.heap->items[i];
      if (!bundle_matches(r, state, b)) {
        put(r, state, "invalid", zx_boolean(1));
        break;
      }
      ZxValue refs = field(r, b, "commands");
      for (size_t j = 0; j < refs.heap->length; j++) {
        ZxValue cmd = refs.heap->items[j];
        if (cmd.heap->length == 5) {
          cmd = zx_array(r, cmd.heap->items, 5);
          cmd.heap->items[3] = field(r, state, "viewport");
          cmd.heap->items[4] = field(r, state, "scissor");
        }
        zx_array_push(r, field(r, state, "commands"), cmd);
      }
    }
    put(r, state, "pipeline", zx_void());
    put(r, state, "vertexBuffer", zx_void());
    put(r, state, "indexBuffer", zx_void());
    r->roots = roots.parent;
  } else if (token_in("setIndexBuffer setVertexBuffer", method)) {
    if (n < 2) {
      dom_exception(r, "TypeError", "Missing render buffer arguments");
    }
    int vertex = !strcmp(method, "setVertexBuffer");
    unsigned align = 4;
    int valid = 1;
    unsigned slot = 0;
    if (vertex) {
      slot = gr_uint(r, d, -1, 0x1p32);
      valid = slot < 8;
    } else {
      ZxValue fmt = zx_text(r, args[1]);
      if (zx_same_value(fmt, zx_utf8(r, "uint16"))) {
        align = 2;
      } else if (!zx_same_value(fmt, zx_utf8(r, "uint32"))) {
        dom_exception(r, "TypeError", "Invalid index format");
      }
    }
    ZxValue buffer = vertex ? args[1] : d;
    uint64_t offset = n > 2 ? gr_uint(r, args[2], 0, 0x1p53) : 0;
    int rest = n <= 3 || args[3].type == ZX_VOID;
    uint64_t size = rest ? 0 : gr_uint(r, args[3], 0, 0x1p53);
    if (vertex && (buffer.type == ZX_NULL || buffer.type == ZX_VOID)) {
      valid &= !offset && !size;
      if (valid && !slot) {
        put(r, state, "vertexBuffer", zx_void());
      }
    } else {
      ZxValue b = gc_require(r, buffer, "GPUBuffer");
      uint64_t total = field(r, b, "size").number;
      valid &= gc_usage(r, b, field(r, state, "deviceState"), vertex ? 32 : 16) &&
               !(offset % align) && offset <= total && size <= total - offset;
      if (valid) {
        ZxValue record[] = {b, zx_number(offset),
                            zx_number(rest ? total - offset : size), zx_number(align)};
        if (!slot) {
          put(r, state, vertex ? "vertexBuffer" : "indexBuffer",
              zx_array(r, record, 4));
        }
        GpuEndpoint ref = {.resource = b};
        gc_record(r, state, ref, ref, 0, 0, 0);
      }
    }
    if (!valid) {
      put(r, state, "invalid", zx_boolean(1));
    }
  } else {
    return gpu_command_call(r, state, method, args, n);
  }
  return zx_void();
}
#endif
