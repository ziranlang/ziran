#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "threading.h"
#include "../platform/compat.h"
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

struct ZxExecutor {
  pthread_mutex_t mutex;
  pthread_cond_t available, space;
  pthread_t *threads;
  ZxTask *queue;
  size_t capacity, head, count;
  unsigned workers;
  int closed;
  ZxTaskRun enter, leave;
  void *context;
  double alarm_due;
  ZxTaskRun alarm_run;
  void *alarm_payload;
  char name[16];
};

double zx_executor_clock(void) {
  struct timespec time;
  clock_gettime(CLOCK_MONOTONIC, &time);
  return time.tv_sec * 1000.0 + time.tv_nsec / 1000000.0;
}

/* Wait for a task or the alarm. Condition variables wait by the wall clock, which
 * may jump, so the caller always measures again. */
static void executor_wait(ZxExecutor *e) {
  if (!e->alarm_run) {
    pthread_cond_wait(&e->available, &e->mutex);
    return;
  }
  double left = e->alarm_due - zx_executor_clock();
  if (left <= 0) {
    return;
  }
  struct timespec until;
  clock_gettime(CLOCK_REALTIME, &until);
  double nanoseconds = until.tv_nsec + left * 1e6;
  until.tv_sec += (time_t)(nanoseconds / 1e9);
  until.tv_nsec = (long)(nanoseconds - (double)(time_t)(nanoseconds / 1e9) * 1e9);
  pthread_cond_timedwait(&e->available, &e->mutex, &until);
}

static void *executor_main(void *argument) {
  ZxExecutor *e = argument;
  if (e->name[0]) {
    pthread_setname_np(pthread_self(), e->name);
  }
  if (e->enter) {
    e->enter(e->context);
  }
  for (;;) {
    pthread_mutex_lock(&e->mutex);
    while (!e->count && !e->closed &&
           !(e->alarm_run && zx_executor_clock() >= e->alarm_due)) {
      executor_wait(e);
    }
    if (!e->count && !e->closed) {
      ZxTaskRun run = e->alarm_run;
      void *payload = e->alarm_payload;
      e->alarm_run = NULL;
      pthread_mutex_unlock(&e->mutex);
      run(payload);
      continue;
    }
    if (!e->count) {
      pthread_mutex_unlock(&e->mutex);
      break;
    }
    ZxTask task = e->queue[e->head];
    e->head = (e->head + 1) % e->capacity;
    e->count--;
    pthread_cond_broadcast(&e->space);
    pthread_mutex_unlock(&e->mutex);
    task.run(task.payload);
    if (task.finish) {
      task.finish(task.payload);
    }
  }
  if (e->leave) {
    e->leave(e->context);
  }
  return NULL;
}

ZxExecutor *zx_executor_create(const ZxExecutorConfig *c) {
  if (!c || !c->workers || c->workers > 16 || !c->capacity || c->capacity > 65536) {
    return NULL;
  }
  ZxExecutor *e = calloc(1, sizeof *e);
  if (!e) {
    return NULL;
  }
  e->capacity = c->capacity;
  e->enter = c->enter;
  e->leave = c->leave;
  e->context = c->context;
  if (c->name) {
    snprintf(e->name, sizeof e->name, "%s", c->name);
  }
  e->queue = calloc(c->capacity, sizeof *e->queue);
  e->threads = calloc(c->workers, sizeof *e->threads);
  if (!e->queue || !e->threads) {
    goto allocation_failed;
  }
  if (pthread_mutex_init(&e->mutex, NULL)) {
    goto allocation_failed;
  }
  if (pthread_cond_init(&e->available, NULL)) {
    goto mutex_failed;
  }
  if (pthread_cond_init(&e->space, NULL)) {
    goto available_failed;
  }
  for (unsigned i = 0; i < c->workers; i++) {
    if (pthread_create(&e->threads[i], NULL, executor_main, e)) {
      zx_executor_destroy(e);
      return NULL;
    }
    e->workers++;
  }
  return e;
available_failed:
  pthread_cond_destroy(&e->available);
mutex_failed:
  pthread_mutex_destroy(&e->mutex);
allocation_failed:
  free(e->threads);
  free(e->queue);
  free(e);
  return NULL;
}

int zx_executor_is_owner(const ZxExecutor *e) {
  for (unsigned i = 0; i < e->workers; i++) {
    if (pthread_equal(pthread_self(), e->threads[i])) {
      return 1;
    }
  }
  return 0;
}

int zx_executor_submit(ZxExecutor *e, ZxTask task) {
  if (!e || !task.run) {
    return EINVAL;
  }
  pthread_mutex_lock(&e->mutex);
  int error = e->closed ? ESHUTDOWN : e->count == e->capacity ? EAGAIN : 0;
  if (!error) {
    e->queue[(e->head + e->count) % e->capacity] = task;
    e->count++;
    pthread_cond_signal(&e->available);
  }
  pthread_mutex_unlock(&e->mutex);
  return error;
}

void zx_executor_alarm(ZxExecutor *e, double due, ZxTaskRun run, void *payload) {
  pthread_mutex_lock(&e->mutex);
  e->alarm_due = due;
  e->alarm_run = due > 0 ? run : NULL;
  e->alarm_payload = payload;
  pthread_cond_signal(&e->available);
  pthread_mutex_unlock(&e->mutex);
}

typedef struct {
  pthread_mutex_t mutex;
  pthread_cond_t complete;
  ZxTaskRun run;
  void *payload;
  int done;
} Call;

static void execute_call(void *payload) {
  Call *c = payload;
  c->run(c->payload);
  pthread_mutex_lock(&c->mutex);
  c->done = 1;
  pthread_cond_signal(&c->complete);
  pthread_mutex_unlock(&c->mutex);
}

int zx_executor_call(ZxExecutor *e, ZxTaskRun run, void *payload) {
  if (!e || !run) {
    return EINVAL;
  }
  if (zx_executor_is_owner(e)) {
    return EDEADLK;
  }
  Call c = {.run = run, .payload = payload};
  int error = pthread_mutex_init(&c.mutex, NULL);
  if (error) {
    return error;
  }
  error = pthread_cond_init(&c.complete, NULL);
  if (error) {
    pthread_mutex_destroy(&c.mutex);
    return error;
  }
  pthread_mutex_lock(&e->mutex);
  while (e->count == e->capacity && !e->closed) {
    pthread_cond_wait(&e->space, &e->mutex);
  }
  error = e->closed ? ESHUTDOWN : 0;
  if (!error) {
    e->queue[(e->head + e->count) % e->capacity] = (ZxTask){execute_call, NULL, &c};
    e->count++;
    pthread_cond_signal(&e->available);
  }
  pthread_mutex_unlock(&e->mutex);
  if (!error) {
    pthread_mutex_lock(&c.mutex);
    while (!c.done) {
      pthread_cond_wait(&c.complete, &c.mutex);
    }
    pthread_mutex_unlock(&c.mutex);
  }
  pthread_cond_destroy(&c.complete);
  pthread_mutex_destroy(&c.mutex);
  return error;
}

int zx_executor_destroy(ZxExecutor *e) {
  if (!e) {
    return 0;
  }
  if (zx_executor_is_owner(e)) {
    return EDEADLK;
  }
  pthread_mutex_lock(&e->mutex);
  e->closed = 1;
  pthread_cond_broadcast(&e->available);
  pthread_cond_broadcast(&e->space);
  pthread_mutex_unlock(&e->mutex);
  for (unsigned i = 0; i < e->workers; i++) {
    pthread_join(e->threads[i], NULL);
  }
  pthread_cond_destroy(&e->space);
  pthread_cond_destroy(&e->available);
  pthread_mutex_destroy(&e->mutex);
  free(e->threads);
  free(e->queue);
  free(e);
  return 0;
}

int zx_runtime_threads_create(ZxRuntimeThreads *t, unsigned workers, size_t capacity) {
  if (!t || !workers || workers > 16 || !capacity || capacity > 65536) {
    return EINVAL;
  }
  memset(t, 0, sizeof *t);
  ZxExecutorConfig c = {.workers = 1, .capacity = capacity, .name = "zx-app"};
  t->app = zx_executor_create(&c);
  c.name = "zx-render";
  t->render = zx_executor_create(&c);
  c.workers = workers;
  c.name = "zx-job";
  t->jobs = zx_executor_create(&c);
  if (!t->app || !t->render || !t->jobs) {
    zx_runtime_threads_destroy(t);
    return ENOMEM;
  }
  return 0;
}

int zx_runtime_threads_destroy(ZxRuntimeThreads *t) {
  if (!t) {
    return EINVAL;
  }
  if ((t->app && zx_executor_is_owner(t->app)) ||
      (t->render && zx_executor_is_owner(t->render)) ||
      (t->jobs && zx_executor_is_owner(t->jobs))) {
    return EDEADLK;
  }
  zx_executor_destroy(t->app);
  zx_executor_destroy(t->jobs);
  zx_executor_destroy(t->render);
  memset(t, 0, sizeof *t);
  return 0;
}
