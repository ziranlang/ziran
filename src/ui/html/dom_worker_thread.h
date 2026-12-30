/* Once memory is shared, either agent may block waiting for the other. Give
 * the worker its own thread. Packets own a temporary heap, so neither agent
 * has to read the other agent's heap while its collector can run. */
#include <pthread.h>

typedef struct WorkerPacket {
  struct WorkerPacket *next;
  ZxRuntime heap;
  ZxValue data;
  int error;
} WorkerPacket;

typedef struct {
  WorkerPacket *head, *tail;
} WorkerQueue;

typedef struct {
  pthread_t thread;
  pthread_mutex_t lock;
  pthread_cond_t wake;
  WorkerQueue in, out;
  int busy, launched;
} WorkerAgent;

static void drop_packet(WorkerPacket *packet) {
  zx_dispose(&packet->heap);
  free(packet);
}

static void drop_queue(WorkerQueue *queue) {
  while (queue->head) {
    WorkerPacket *packet = queue->head;
    queue->head = packet->next;
    drop_packet(packet);
  }
}

static WorkerPacket *take_packets(WorkerQueue *queue) {
  WorkerPacket *list = queue->head;
  queue->head = queue->tail = NULL;
  return list;
}

static ZxValue worker_copy(ZxRuntime *, ZxValue);

static void post_packet(WorkerAgent *agent, WorkerQueue *queue, ZxValue data, int error) {
  WorkerPacket *packet = calloc(1, sizeof *packet);
  if (!packet) {
    zx_error("out of memory");
  }
  packet->data = worker_copy(&packet->heap, data);
  packet->error = error;
  pthread_mutex_lock(&agent->lock);
  if (queue->tail) {
    queue->tail->next = packet;
  } else {
    queue->head = packet;
  }
  queue->tail = packet;
  if (queue == &agent->in) {
    agent->busy = 1;
    pthread_cond_signal(&agent->wake);
  }
  pthread_mutex_unlock(&agent->lock);
}
