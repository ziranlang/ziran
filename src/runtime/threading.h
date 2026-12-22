#ifndef ZIRAN_RUNTIME_THREADING_H
#define ZIRAN_RUNTIME_THREADING_H
#include <stddef.h>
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
  void *context;
  const char *name;
} ZxExecutorConfig;

ZxExecutor *zx_executor_create(const ZxExecutorConfig *config);
int zx_executor_submit(ZxExecutor *executor, ZxTask task);
int zx_executor_call(ZxExecutor *executor, ZxTaskRun run, void *payload);
/* Run RUN(PAYLOAD) on a worker at the time DUE of zx_executor_clock, once and only
 * while no task waits. It replaces the alarm set before; DUE 0 removes it. */
void zx_executor_alarm(ZxExecutor *executor, double due, ZxTaskRun run, void *payload);
/* Monotonic milliseconds. */
double zx_executor_clock(void);
int zx_executor_is_owner(const ZxExecutor *executor);
int zx_executor_destroy(ZxExecutor *executor);

typedef struct {
  ZxExecutor *app;
  ZxExecutor *render;
  ZxExecutor *jobs;
} ZxRuntimeThreads;

int zx_runtime_threads_create(ZxRuntimeThreads *threads, unsigned workers,
                              size_t capacity);
int zx_runtime_threads_destroy(ZxRuntimeThreads *threads);
#endif
