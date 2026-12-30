#ifndef ZIRAN_DOM_GPU_TIMING_H
#define ZIRAN_DOM_GPU_TIMING_H

/* A timestamp is sampled on the queue, not when the descriptor is read.
 * Both slots in a command's resource prefix participate in submit validation. */
static void gpu_timestamp(ZxRuntime *r, ZxValue commands, ZxValue query,
                          ZxValue index) {
  if (index.type == ZX_VOID) {
    return;
  }
  ZxValue v[] = {query, zx_void(), index};
  zx_array_push(r, commands, zx_array(r, v, 3));
}

static int gpu_pass_timing(ZxRuntime *r, ZxValue state, ZxValue descriptor) {
  ZxValue writes = field(r, descriptor, "timestampWrites");
  if (writes.type == ZX_VOID) {
    return 1;
  }
  if (!webidl_object(writes)) {
    dom_exception(r, "TypeError", "Expected pass timestamp writes");
  }
  ZxValue device = field(r, state, "deviceState");
  ZxValue start = field(r, writes, "beginningOfPassWriteIndex"),
          end = field(r, writes, "endOfPassWriteIndex");
  ZxValue q = gc_require(r, field(r, writes, "querySet"), "GPUQuerySet");
  if (start.type != ZX_VOID) {
    start = zx_number(gr_uint(r, start, -1, 0x1p32));
  }
  if (end.type != ZX_VOID) {
    end = zx_number(gr_uint(r, end, -1, 0x1p32));
  }
  double count = field(r, q, "count").number;
  if (!zx_truth(field(r, device, "timestamp-query")) || gr_dead(r, q) ||
      !zx_same_value(field(r, q, "deviceState"), device) ||
      !zx_same_value(field(r, q, "type"), zx_utf8(r, "timestamp")) ||
      zx_same_value(start, end) || (start.type != ZX_VOID && start.number >= count) ||
      (end.type != ZX_VOID && end.number >= count)) {
    return 0;
  }
  put(r, state, "timestampQuery", q);
  put(r, state, "timestampStart", start);
  put(r, state, "timestampEnd", end);
  return 1;
}

static void gpu_append_pass(ZxRuntime *r, ZxValue encoder, ZxValue state) {
  ZxValue list = field(r, encoder, "commands"), commands = field(r, state, "commands"),
          query = field(r, state, "timestampQuery");
  gpu_timestamp(r, list, query, field(r, state, "timestampStart"));
  size_t draws = 0;
  for (size_t i = 0; i < commands.heap->length; i++) {
    ZxValue cmd = commands.heap->items[i];
    if (cmd.heap->length == 5) {
      ZxValue target = field(r, state, "target");
      if (target.type != ZX_ARRAY || ++draws > field(r, state, "maxDrawCount").number) {
        put(r, encoder, "invalid", zx_boolean(1));
        continue;
      }
      zx_array_push(r, cmd, target);
      zx_array_push(r, cmd, zx_void());
    }
    zx_array_push(r, list, cmd);
  }
  gpu_timestamp(r, list, query, field(r, state, "timestampEnd"));
  put(r, state, "commands", zx_void());
  put(r, state, "encoder", zx_void());
}

/* A compute pass can bracket queue timing and debug groups independently
 * of shader dispatch. No dispatch is exposed without a shader evaluator. */
static ZxValue gpu_compute_pass(ZxRuntime *r, ZxValue state, const char *method,
                                const ZxValue *args, size_t count) {
  if (!strcmp(method, "beginComputePass")) {
    ZxValue d = count ? args[0] : zx_void();
    if (d.type == ZX_VOID || d.type == ZX_NULL) {
      d = own_fields(r);
    }
    if (!webidl_object(d)) {
      dom_exception(r, "TypeError", "Expected compute pass descriptor");
    }
    ZxValue s = own_fields(r);
    ZxRoots roots = {r->roots, &s, 1};
    r->roots = &roots;
    put(r, s, "deviceState", field(r, state, "deviceState"));
    put(r, s, "commands", zx_array(r, NULL, 0));
    ZxValue label = field(r, d, "label");
    put(r, s, "label", label.type == ZX_VOID ? zx_utf8(r, "") : zx_text(r, label));
    int valid = gpu_pass_timing(r, s, d);
    if (zx_truth(field(r, state, "finished")) || zx_truth(field(r, state, "locked"))) {
      gr_invalid(r, state, "Command encoder unavailable");
      put(r, s, "finished", zx_boolean(1));
    } else {
      put(r, state, "locked", zx_boolean(1));
      put(r, s, "encoder", state);
      if (!valid) {
        put(r, state, "invalid", zx_boolean(1));
      }
    }
    ZxValue out = gpu_new(r, field(r, state, "scope"), "GPUComputePassEncoder", s);
    r->roots = roots.parent;
    return out;
  }
  ZxValue encoder = field(r, state, "encoder");
  if (zx_truth(field(r, state, "finished")) ||
      zx_truth(field(r, encoder, "finished"))) {
    gpu_validation(r, field(r, state, "deviceState"), "Compute pass already finished");
    return zx_void();
  }
  if (strcmp(method, "end")) {
    return gpu_command_call(r, state, method, args, count);
  }
  if (gr_dead(r, state) || zx_truth(field(r, state, "groups"))) {
    put(r, encoder, "invalid", zx_boolean(1));
  }
  put(r, state, "finished", zx_boolean(1));
  put(r, encoder, "locked", zx_boolean(0));
  gpu_append_pass(r, encoder, state);
  return zx_void();
}
#endif
