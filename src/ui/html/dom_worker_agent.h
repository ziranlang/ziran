/* Called with the agent lock held. No owner task is needed while the agent
 * is idle. A new message schedules one and wakes this thread together. */
static void worker_wait(WorkerAgent *a, double delay) {
  if (delay < 0) {
    a->busy = 0;
    pthread_cond_wait(&a->wake, &a->lock);
  } else if (delay > 0) {
    struct timespec until;
    clock_gettime(CLOCK_REALTIME, &until);
    until.tv_sec += (time_t)fmin(delay / 1000, 2147483647);
    until.tv_nsec += (long)(fmod(delay, 1000) * 1000000);
    if (until.tv_nsec >= 1000000000) {
      until.tv_sec++;
      until.tv_nsec -= 1000000000;
    }
    pthread_cond_timedwait(&a->wake, &a->lock, &until);
  }
}

static void *worker_main(void *data) {
  WorkerRealm *w = data;
  WorkerAgent *a = w->agent;
  ZxRuntime *r = &w->runtime;
  zx_raise_runtime(r);
  zx_stack_measure(r);
  double delay = 0;
  pthread_mutex_lock(&a->lock);
  while (!worker_closed(w)) {
    if (!a->in.head) {
      worker_wait(a, delay);
    }
    if (worker_closed(w)) {
      break;
    }
    a->busy = 1;
    WorkerPacket *packet = take_packets(&a->in);
    pthread_mutex_unlock(&a->lock);
    while (packet) {
      WorkerPacket *next = packet->next;
      ZxValue e = new_event(r, "MessageEvent", "message");
      set_part(r, e, "data", worker_copy(r, packet->data));
      queue_event(r, w->scope, e);
      drop_packet(packet);
      packet = next;
    }
    delay = worker_step(w);
    pthread_mutex_lock(&a->lock);
  }
  a->busy = 0;
  pthread_mutex_unlock(&a->lock);
  return NULL;
}

static void start_agent(WorkerRealm *w) {
  cancel_worker_timer(w);
  if (!w->started && !load_worker(w, 0)) {
    stop_worker(w);
    report_worker_error(w, zx_utf8(w->owner, "cannot load worker script"));
    return;
  }
  WorkerAgent *a = calloc(1, sizeof *a);
  if (!a) {
    zx_error("out of memory");
  }
  pthread_mutex_init(&a->lock, NULL);
  pthread_cond_init(&a->wake, NULL);
  w->agent = a;
  for (size_t i = 0; i < w->endpoints.heap->length; ++i) {
    post_packet(a, &a->in, w->endpoints.heap->items[i], 0);
  }
  w->endpoints.heap->length = 0;
  if (pthread_create(&a->thread, NULL, worker_main, w)) {
    stop_worker(w);
    report_worker_error(w, zx_utf8(w->owner, "cannot start worker thread"));
    return;
  }
  a->launched = 1;
}

static void poll_agent(WorkerRealm *w) {
  WorkerAgent *a = w->agent;
  ZxRuntime *r = w->owner;
  pthread_mutex_lock(&a->lock);
  int busy = a->busy;
  WorkerPacket *packet = take_packets(&a->out);
  pthread_mutex_unlock(&a->lock);
  while (packet) {
    WorkerPacket *next = packet->next;
    ZxValue data = worker_copy(r, packet->data);
    if (packet->error) {
      report_worker_error(w, data);
    } else {
      ZxValue e = new_event(r, "MessageEvent", "message");
      set_part(r, e, "data", data);
      send_worker_event(w, w->clients.heap->items[0], e);
    }
    drop_packet(packet);
    packet = next;
  }
  if (busy) {
    schedule_worker(w, 1);
  }
}
