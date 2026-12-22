#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "../../src/runtime/threading.h"
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct {
  pthread_mutex_t mutex;
  pthread_cond_t changed;
  int entered, released, finished;
} Gate;

static void block(void *payload) {
  Gate *g = payload;
  pthread_mutex_lock(&g->mutex);
  g->entered = 1;
  pthread_cond_signal(&g->changed);
  while (!g->released) {
    pthread_cond_wait(&g->changed, &g->mutex);
  }
  pthread_mutex_unlock(&g->mutex);
}

static void finish(void *payload) {
  ((Gate *)payload)->finished++;
}

static void nothing(void *payload) {
  (void)payload;
}

static void bounds(void) {
  ZxExecutorConfig config = {.workers = 1, .capacity = 1};
  ZxExecutor *e = zx_executor_create(&config);
  assert(e);
  Gate g = {.mutex = PTHREAD_MUTEX_INITIALIZER, .changed = PTHREAD_COND_INITIALIZER};
  assert(!zx_executor_submit(e, (ZxTask){block, finish, &g}));
  pthread_mutex_lock(&g.mutex);
  while (!g.entered) {
    pthread_cond_wait(&g.changed, &g.mutex);
  }
  assert(!zx_executor_submit(e, (ZxTask){nothing, finish, &g}));
  assert(zx_executor_submit(e, (ZxTask){nothing, finish, &g}) == EAGAIN);
  g.released = 1;
  pthread_cond_signal(&g.changed);
  pthread_mutex_unlock(&g.mutex);
  assert(!zx_executor_destroy(e));
  assert(g.finished == 2);
  pthread_cond_destroy(&g.changed);
  pthread_mutex_destroy(&g.mutex);
}

typedef struct {
  ZxExecutor *owner;
  int value;
} State;

static void increment(void *payload) {
  State *s = payload;
  assert(zx_executor_is_owner(s->owner));
  s->value++;
  assert(zx_executor_call(s->owner, nothing, NULL) == EDEADLK);
  assert(zx_executor_destroy(s->owner) == EDEADLK);
}

static void *producer(void *payload) {
  State *s = payload;
  for (int i = 0; i < 1000; i++) {
    assert(!zx_executor_call(s->owner, increment, s));
  }
  return NULL;
}

static void concurrent(void) {
  ZxExecutorConfig config = {.workers = 1, .capacity = 2};
  State s = {.owner = zx_executor_create(&config)};
  assert(s.owner);
  pthread_t producers[4];
  for (int i = 0; i < 4; i++) {
    assert(!pthread_create(&producers[i], NULL, producer, &s));
  }
  for (int i = 0; i < 4; i++) {
    assert(!pthread_join(producers[i], NULL));
  }
  assert(!zx_executor_destroy(s.owner));
  assert(s.value == 4000);
}

typedef struct {
  ZxExecutor *pool;
  unsigned input, output;
} Pure;

static void square(void *payload) {
  Pure *p = payload;
  assert(zx_executor_is_owner(p->pool));
  char name[16];
  assert(!pthread_getname_np(pthread_self(), name, sizeof name));
  assert(!strcmp(name, "zx-job"));
  p->output = p->input * p->input;
}

static void pool(void) {
  ZxRuntimeThreads t;
  assert(!zx_runtime_threads_create(&t, 4, 64));
  Pure work[1000];
  for (unsigned i = 0; i < 1000; i++) {
    work[i] = (Pure){t.jobs, i, 0};
    int result;
    do {
      result = zx_executor_submit(t.jobs, (ZxTask){square, NULL, &work[i]});
    } while (result == EAGAIN);
    assert(!result);
  }
  assert(!zx_runtime_threads_destroy(&t));
  for (unsigned i = 0; i < 1000; i++) {
    assert(work[i].output == i * i);
  }
}

typedef struct {
  ZxExecutor *owner;
  int rings, tasks;
  double due, late;
} Alarm;

static void ring(void *payload) {
  Alarm *a = payload;
  assert(zx_executor_is_owner(a->owner));
  double now = zx_executor_clock();
  assert(now >= a->due);
  if (now - a->due > a->late) {
    a->late = now - a->due;
  }
  if (++a->rings < 20) {
    a->due = now + 2;
    zx_executor_alarm(a->owner, a->due, ring, a);
  }
}

static void task(void *payload) {
  ((Alarm *)payload)->tasks++;
}

static void set(void *payload) {
  Alarm *a = payload;
  a->due = zx_executor_clock() + 2;
  zx_executor_alarm(a->owner, a->due, ring, a);
}

static void unset(void *payload) {
  Alarm *a = payload;
  zx_executor_alarm(a->owner, 0, ring, a);
}

/* An alarm rings once, at its time, also while tasks come in. */
static void alarms(void) {
  ZxExecutorConfig config = {.workers = 1, .capacity = 4};
  Alarm a = {.owner = zx_executor_create(&config)};
  assert(a.owner);
  assert(!zx_executor_call(a.owner, set, &a));
  double end = zx_executor_clock() + 200;
  while (zx_executor_clock() < end) {
    assert(!zx_executor_call(a.owner, task, &a));
    struct timespec pause = {0, 1000000};
    nanosleep(&pause, NULL);
  }
  assert(!zx_executor_call(a.owner, task, &a));
  assert(a.rings == 20 && a.tasks > 20);
  a.rings = 0;
  assert(!zx_executor_call(a.owner, set, &a));
  assert(!zx_executor_call(a.owner, unset, &a));
  struct timespec pause = {0, 10000000};
  nanosleep(&pause, NULL);
  assert(!zx_executor_call(a.owner, set, &a));
  assert(!zx_executor_destroy(a.owner)); /* a set alarm does not hold it up */
  assert(a.rings <= 1);
}

int main(void) {
  assert(!zx_executor_create(NULL));
  assert(zx_executor_submit(NULL, (ZxTask){0}) == EINVAL);
  for (int i = 0; i < 10; i++) {
    bounds();
    concurrent();
    pool();
  }
  alarms();
  puts("runtime threading: bounded admission, ownership, concurrent producers, alarms, "
       "named "
       "pure jobs, drain/join passed");
  return 0;
}
