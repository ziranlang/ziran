/* A marquee moves its contents by scrollamount pixels every scrolldelay
 * milliseconds. Layout derives the place from the time it has been running, so
 * a page without a display needs no frame timer. */
static void marquee_restart(Node *node) {
  if (element_in(node, "marquee")) {
    node->marquee_elapsed = 0;
    node->marquee_stopped = 0;
    node->marquee_started = monotonic_ms();
  }
}

static ZxValue marquee_switch(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)r;
  (void)args;
  (void)count;
  Node *node = unwrap(fn.heap->items[0]);
  int start = zx_truth(fn.heap->items[1]);
  if (start == !node->marquee_stopped) {
    return zx_void();
  }
  double now = monotonic_ms();
  if (start) {
    node->marquee_started = now;
  } else if (node->marquee_started) {
    node->marquee_elapsed += now - node->marquee_started;
  }
  node->marquee_stopped = !start;
  return zx_void();
}

static int marquee_word(Node *node, const char *name, const char *word) {
  const char *value = attribute(node, name);
  return value && !strcasecmp(value, word);
}

static int marquee_vertical(Node *node) {
  return marquee_word(node, "direction", "up") ||
         marquee_word(node, "direction", "down");
}

/* Where contents of size CONTENT start within ROOM, along the moving axis. */
static double marquee_place(Node *node, double room, double content) {
  double now = monotonic_ms();
  if (!node->marquee_started) {
    node->marquee_started = now;
  }
  double time =
      node->marquee_elapsed + (node->marquee_stopped ? 0 : now - node->marquee_started);
  double amount = number_attr(node, "scrollamount", 6),
         delay = number_attr(node, "scrolldelay", 85);
  amount = amount < 0 ? 6 : amount;
  delay = delay < 0 ? 85 : delay;
  if (delay < 60 && !attribute(node, "truespeed")) {
    delay = 60;
  }
  int slide = marquee_word(node, "behavior", "slide"),
      alternate = marquee_word(node, "behavior", "alternate"),
      forward = marquee_word(node, "direction", "right") ||
                marquee_word(node, "direction", "down");
  double low = alternate ? fmin(0, room - content) : -content,
         high = alternate ? fmax(0, room - content) : room;
  if (slide) { /* It stops where its leading edge meets the other side. */
    low = forward ? low : 0;
    high = forward ? room - content : high;
  }
  double range = high - low;
  if (!(range > 0)) {
    return low;
  }
  double moved = delay > 0 ? floor(time / delay) * amount : 0,
         loops = number_attr(node, "loop", slide ? 1 : -1);
  double passes = floor(moved / range), part = moved - passes * range;
  if (loops > 0 && passes >= loops) {
    passes = loops - 1;
    part = range;
  }
  int back = alternate && fmod(passes, 2) == 1;
  return forward != back ? low + part : high - part;
}
