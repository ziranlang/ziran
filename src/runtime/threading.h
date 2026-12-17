#ifndef ZIRAN_RUNTIME_THREADING_H
#define ZIRAN_RUNTIME_THREADING_H
#include <stddef.h>
/* Submit transfers ownership only on success. finish runs once after run.
 * Serial executors may exclusively own VM/layout/GPU state; pooled jobs must
 * use independent storage, with no VM, layout or live scene references. */
typedef void (*ZxTaskRun)(void *payload);

typedef struct {
  ZxTaskRun run, finish;
  void *payload;
} ZxTask;
typedef struct ZxExecutor ZxExecutor;

typedef struct {
  unsigned workers;
  size_t capacity;
  ZxTaskRun enter, leave;
  void *context;    /* immutable or independently synchronized hook context */
  const char *name; /* optional thread name for traces, at most 15 bytes kept */
} ZxExecutorConfig;

ZxExecutor *zx_executor_create(const ZxExecutorConfig *config);
/* Nonblocking admission: 0, EAGAIN (full), ESHUTDOWN (closed), EINVAL. */
int zx_executor_submit(ZxExecutor *executor, ZxTask task);
/* Ordered synchronous command; borrowed payload lives until return.
 * Self-call returns EDEADLK. Never invokes work on the calling thread. */
int zx_executor_call(ZxExecutor *executor, ZxTaskRun run, void *payload);
int zx_executor_is_owner(const ZxExecutor *executor);
/* Stop/join producers before destroy; drains accepted work and joins workers.
 * Self-destroy returns EDEADLK. Hooks cannot query ownership during startup. */
int zx_executor_destroy(ZxExecutor *executor);

typedef struct {
  ZxExecutor *app;    /* sole VM/layout/scene owner */
  ZxExecutor *render; /* sole GPU/context and submitted-frame owner */
  ZxExecutor *jobs;   /* independent pure jobs only */
} ZxRuntimeThreads;

/* One app thread, one render thread, 1..16 pure workers; bounded queues.
 * Pass complete owned frame snapshots across queues, never live App pointers. */
int zx_runtime_threads_create(ZxRuntimeThreads *threads, unsigned workers,
                              size_t capacity);
/* Producers stopped; app drains before workers/render. App tasks must finish
 * their pool dependencies before returning. */
int zx_runtime_threads_destroy(ZxRuntimeThreads *threads);
#endif
