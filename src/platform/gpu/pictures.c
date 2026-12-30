#include "pictures.h"
#include "internal.h"
#include "jpeg.h"
#include "../../ui/image_draw.h"
#include "../../zx/picture_file.h"
#include "premultiply.h"
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* A resource has a picture for each way to show it. The lowest bit of MASK is set for
 * one that shows a tint, and the others have the radius of its blur. */
typedef struct Picture {
  int resource, mask;
  GpuImage *pixels; /* NULL for one that is far away or failed */
  int w, h;         /* the whole picture */
  float part[4];    /* x, y, w and h of what the pixels cover of it */
  int reduction;    /* how many of its pixels became one, across and down */
  int paged, failed;
  int finest;       /* a sharper one failed */
  int used;         /* a scene has had it */
  int late;         /* its place was in sight before it */
  double shown;     /* when a scene first had it after that, or 0 */
  int follows;      /* a drag can still bring this thumbnail into view */
  unsigned mounted; /* the last scene with it, or 0 before the first */
  unsigned pass;    /* the last scene that asked for it */
  float distance;   /* there, from the visible part in windows */
  struct Picture *next;
} Picture;

enum { Queued, Running, Done };

typedef struct Job {
  int id, state;
  AppImage source; /* without its bytes; in display pixels */
  int mask, paged;
  int offered;  /* the renderer has already seen this completed decode */
  int awaited;  /* a scene changes when it's there */
  int prepared; /* no scene has it yet */
  int listener; /* the program wants to hear of it, however far away */
  int64_t most; /* pixels it may have */
  int alone;    /* takes so much memory that no other such one is decoded meanwhile */
  int tiny;     /* stands in for a larger one, so it goes first */
  int late;     /* its place is in sight already */
  unsigned mounted;
  unsigned pass;        /* the last scene that asked for it */
  float distance;       /* there */
  int way;              /* among those that contents of the scene glide on, or 0 */
  float from, to;       /* on it: where the picture starts and ends */
  unsigned char *bytes; /* while it waits for a worker that takes the next one */
  size_t length;
  char mime[GPU_PICTURE_MIME];
  GpuImage *pixels;
  int w, h, reduction;
  float part[4];
  struct Job *next;
  struct Job **link; /* the queue slot pointing to this job */
  struct Job *same_bucket;
} Job;

/* In windows: decode pictures this near ahead of time, and drop them beyond. */
static const float AHEAD = 1, BEYOND = 1.5f;

/* How many may wait or be decoded: of the visible ones, and with those close by. Where
 * workers take the nearest first, one limit keeps them busy until the next scene. */
enum {
  BUCKETS = 256,
  VISIBLE_JOBS = 16,
  NEAR_JOBS = 6,
  QUEUED_JOBS = 96,
  QUEUED_BYTES = 16 << 20,
  TINY_TIME = 12 /* milliseconds that a scene may spend on the tiny ones near it */
};

/* JPEGs in rounds that have more pixels than this wait for each other. */
enum { ALONE = 1 << 24 };

static struct {
  GpuPictureHost host;
  Picture *buckets[BUCKETS];
  Job *pending[BUCKETS];
  int pending_count;
  uint64_t pending_bytes;
  float scale;
  int ahead;           /* the scene is for later */
  unsigned pass, last; /* this scene, and the last one that was shown */
  int scenes;          /* shown, up to 2 */
  double spent;        /* milliseconds of this scene on small pictures */
  double spent_tiny;   /* and on tiny ones */
  const AppAhead *glides;
  int refused;          /* too many waited */
  int untold;           /* the next scene has something to tell a listener */
  int capturing, wakes; /* workers start when the scene has asked for all it needs */
  char error[96];
} store;

/* Contents that the window moves on without the program: how far at which moment. */
enum { WAYS = 4, STEPS = 64 };

typedef struct {
  int down;       /* along the height */
  float from, to; /* the frame they show in */
  float least, most;
  int count;
  double time[STEPS]; /* of milliseconds() */
  float shift[STEPS];
} Way;

static struct {
  pthread_mutex_t lock;
  pthread_cond_t done;
  Way ways[WAYS];
  /* Once collected, a decode is no longer a job and may not yet be in a
   * scene. Keep at most one screen of references across that interval. */
  GpuImage *tiles[VISIBLE_JOBS];
  float ranks[VISIBLE_JOBS];
  int tile_count;
  Job *jobs;
  int id;
  int passed; /* workers that found only pictures that had to wait for another */
} work = {.lock = PTHREAD_MUTEX_INITIALIZER, .done = PTHREAD_COND_INITIALIZER};

static int fragment_image(const AppImage *source) {
  return source->resource < 0 && source->mime &&
         !strcmp(source->mime, "image/x-ziran-fragment");
}

static int rgba(const AppImage *source) {
  return source->mime && !strcmp(source->mime, "image/x-ziran-rgba");
}

static Picture **bucket(int resource) {
  return &store.buckets[(unsigned)resource % BUCKETS];
}

static Picture *find(int resource, int mask) {
  Picture *p = *bucket(resource);
  while (p && (p->resource != resource || p->mask != mask)) {
    p = p->next;
  }
  return p;
}

static size_t bytes_of(const Picture *p) {
  return p->pixels ? (size_t)p->pixels->width * p->pixels->height *
                         gpu_pixel_bytes(p->pixels->mask)
                   : 0;
}

static int resident(const Picture *p) {
  return p && p->pixels && gpu_image_usable(p->pixels);
}

static void drop_pixels(Picture *p) {
  gpu_image_release(p->pixels);
  p->pixels = NULL;
}

static void forget(Picture *p) {
  Picture **slot = bucket(p->resource);
  while (*slot != p) {
    slot = &(*slot)->next;
  }
  *slot = p->next;
  drop_pixels(p);
  free(p);
}

/* Calls VISIT for every picture, which may forget it. */
static void each(void (*visit)(Picture *)) {
  for (int i = 0; i < BUCKETS; i++) {
    for (Picture *p = store.buckets[i], *next; p; p = next) {
      next = p->next;
      visit(p);
    }
  }
}

static int fail(const char *what, int resource) {
  snprintf(store.error, sizeof store.error, "%s %d", what, resource);
  return 0;
}

const char *gpu_pictures_error(void) {
  return store.error;
}

static Job *job_find(int id) {
  Job *job = work.jobs;
  while (job && job->id != id) {
    job = job->next;
  }
  return job;
}

/* Only the scene thread looks up jobs by resource. Workers keep the full
 * queue in scheduling order, including jobs already being decoded. */
static Job **job_bucket(int resource) {
  return &store.pending[(unsigned)resource % BUCKETS];
}

static Job *job_for(int resource, int mask) {
  Job *job = *job_bucket(resource);
  while (job && (job->source.resource != resource || job->mask != mask)) {
    job = job->same_bucket;
  }
  return job;
}

/* Only the scene thread unlinks jobs. Hold the queue lock until workers
 * can no longer find them, then free their bytes outside the lock. */
static void job_unlink_locked(Job *job) {
  *job->link = job->next;
  if (job->next) {
    job->next->link = job->link;
  }
}

static void job_free(Job *job) {
  Job **slot = job_bucket(job->source.resource);
  while (*slot != job) {
    slot = &(*slot)->same_bucket;
  }
  *slot = job->same_bucket;
  store.pending_count--;
  store.pending_bytes -= job->length;
  gpu_image_release(job->pixels);
  gpu_picture_bytes_free(job->bytes, job->length);
  free(job);
}

static void free_jobs(Job *jobs) {
  while (jobs) {
    Job *job = jobs;
    jobs = job->next;
    job_free(job);
  }
}

static int job_cancel(Job *job) {
  pthread_mutex_lock(&work.lock);
  if (job->state != Queued) {
    pthread_mutex_unlock(&work.lock);
    return 0;
  }
  job_unlink_locked(job);
  pthread_mutex_unlock(&work.lock);
  job_free(job);
  return 1;
}

static int job_state(const Job *job) {
  pthread_mutex_lock(&work.lock);
  int state = job->state;
  pthread_mutex_unlock(&work.lock);
  return state;
}

/* What a JPEG says before its pixels, also one that lies in a file. */
static int photo_head(const AppImage *source, JpegHead *head) {
  if (source->mime && !strcmp(source->mime, ZX_PICTURE_FILE)) {
    const ZxPictureFile *file = (const ZxPictureFile *)source->bytes;
    *head = (JpegHead){file->width, file->height, file->rounds};
    return 1;
  }
  return jpeg_head(source->bytes, source->length, head);
}

static Job *job_create(const AppImage *source, int mask) {
  Job *job = calloc(1, sizeof *job);
  if (!job) {
    return NULL;
  }
  job->source = *source;
  job->source.bytes = NULL;
  job->source.mime = NULL;
  job->source.load = NULL;
  job->source.result = NULL;
  job->source.source = NULL;
  job->mask = mask;
  job->paged = source->paged && source->resource >= 0;
  job->mounted = store.pass;
  job->reduction = 1;
  job->most = JPEG_PIXELS; /* decoders have a lower limit for what they can't reduce */
  JpegHead head;
  if (photo_head(source, &head) && head.rounds) {
    job->most = JPEG_ROUND_PIXELS;
    job->alone = (int64_t)head.w * head.h > ALONE;
  }
  return job;
}

/* Finish setting up the job before workers can select it. Only the scene
 * thread uses the resource index, including its count and byte total. */
static void job_publish(Job *job) {
  Job **slot = job_bucket(job->source.resource);
  job->same_bucket = *slot;
  *slot = job;
  store.pending_count++;
  store.pending_bytes += job->length;

  pthread_mutex_lock(&work.lock);
  job->id = work.id = work.id == INT32_MAX ? 1 : work.id + 1;
  job->link = &work.jobs;
  job->next = work.jobs;
  if (job->next) {
    job->next->link = &job->next;
  }
  work.jobs = job;
  pthread_mutex_unlock(&work.lock);
}

/* A picture that shows a tint through its alpha keeps nothing else. */
static GpuImage *coverage(const GpuPixels *p) {
  unsigned char *alpha = malloc((size_t)p->width * p->height);
  if (!alpha) {
    return NULL;
  }
  for (int y = 0; y < p->height; y++) {
    const unsigned char *row = p->pixels + (size_t)y * p->stride;
    for (int x = 0; x < p->width; x++) {
      alpha[(size_t)y * p->width + x] = row[(size_t)x * 4 + 3];
    }
  }
  return gpu_image_take(alpha, p->width, p->height, GPU_MASK);
}

/* The mean of the pixels up to RADIUS away along each line of COUNT pixels, STEP bytes
 * apart. The pixels at both ends count for what lies behind them. */
static void blur_lines(unsigned char *out, const unsigned char *in, int lines,
                       size_t next, int count, size_t step, int radius) {
  const int width = 2 * radius + 1;
  for (int line = 0; line < lines; line++) {
    const unsigned char *from = in + line * next;
    unsigned char *to = out + line * next;
    for (int part = 0; part < 4; part++) {
      unsigned sum = 0;
      for (int i = -radius; i <= radius; i++) {
        int at = i < 0 ? 0 : i < count ? i : count - 1;
        sum += from[at * step + part];
      }
      for (int i = 0; i < count; i++) {
        to[i * step + part] = (unsigned char)((sum + width / 2) / width);
        int left = i - radius, enters = i + radius + 1;
        sum += from[(enters < count ? enters : count - 1) * step + part];
        sum -= from[(left > 0 ? left : 0) * step + part];
      }
    }
  }
}

/* A copy of P without gaps between its rows, blurred twice in both directions as
 * Android does for React Native. */
static unsigned char *blurred(const GpuPixels *p, int radius) {
  size_t row = (size_t)p->width * 4, bytes = row * p->height;
  unsigned char *pixels = malloc(bytes), *other = malloc(bytes);
  if (pixels && other) {
    for (int y = 0; y < p->height; y++) {
      memcpy(pixels + y * row, p->pixels + y * p->stride, row);
    }
    for (int i = 0; i < 2; i++) {
      blur_lines(other, pixels, p->height, row, p->width, 4, radius);
      blur_lines(pixels, other, p->width, 4, p->height, row, radius);
    }
  } else {
    free(pixels);
    pixels = NULL;
  }
  free(other);
  return pixels;
}

/* OWNED is P's memory if the image may have it. SHRUNK pixels became one across. */
static GpuImage *image_of(const GpuPixels *p, int mask, float shrunk,
                          unsigned char *owned) {
  GpuPixels own = *p;
  GpuImage *image;
  int radius = (int)lroundf((mask >> 1) / fmaxf(shrunk, 1));
  if (radius) {
    unsigned char *pixels = blurred(p, radius);
    free(owned);
    if (!pixels) {
      return NULL;
    }
    own.pixels = owned = pixels;
    own.stride = (size_t)p->width * 4;
  }
  if (!(mask & 1) && owned == own.pixels && own.stride == (size_t)own.width * 4) {
    image = gpu_image_take(owned, own.width, own.height, 0);
  } else {
    image = mask & 1 ? coverage(&own) : gpu_image_create(&own);
    free(owned);
  }
  gpu_image_renewable(image);
  return image;
}

/* The part of an image that isn't empty, unless that would save little. */
static int filled(const unsigned char *pixels, int w, int h, size_t stride,
                  int rect[4]) {
  /* Pictures without a margin should cost only two reads. */
  if (pixels[3] && pixels[(h - 1) * stride + 4 * (size_t)(w - 1) + 3]) {
    return 0;
  }
  int left = w, right = 0, top = h, bottom = 0;
  for (int y = 0; y < h; y++) {
    const unsigned char *row = pixels + (size_t)y * stride;
    int x = 0;
    while (x < w && !row[4 * x + 3]) {
      x++;
    }
    if (x == w) {
      continue;
    }
    top = top == h ? y : top;
    bottom = y + 1;
    left = x < left ? x : left;
    x = w;
    while (x > right && !row[4 * (x - 1) + 3]) {
      x--;
    }
    right = x;
  }
  if (!bottom) {
    return 0;
  }
  /* One empty pixel around the picture keeps its edge smooth. */
  left -= left > 0;
  top -= top > 0;
  right += right < w;
  bottom += bottom < h;
  if ((int64_t)(right - left) * (bottom - top) > (int64_t)w * h * 7 / 8) {
    return 0;
  }
  rect[0] = left;
  rect[1] = top;
  rect[2] = right - left;
  rect[3] = bottom - top;
  return 1;
}

void gpu_picture_bytes_free(unsigned char *bytes, size_t length) {
  if (bytes) {
    memset(bytes, 0, length);
    __asm__ volatile("" : : "r"(bytes) : "memory"); /* they may be private */
    free(bytes);
  }
}

static double milliseconds(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return now.tv_sec * 1e3 + now.tv_nsec / 1e6;
}

/* Predict the position when a worker finishes decoding. */
static float way_shift(const Way *way, double now) {
  enum { DECODING = 40 };

  double time = now + DECODING;
  int i = 0;
  while (i + 1 < way->count && way->time[i + 1] <= time) {
    i++;
  }
  if (i + 1 == way->count || time <= way->time[0]) {
    return way->shift[i];
  }
  double part = (time - way->time[i]) / (way->time[i + 1] - way->time[i]);
  return way->shift[i] + (way->shift[i + 1] - way->shift[i]) * (float)part;
}

/* Keeps where the contents of SLIDE will be. OFFSET leads from the clock of the scenes
 * to that of milliseconds(). */
static void way_keep(Way *way, const AppSlide *slide, double offset) {
  *way = (Way){0};
  if (slide->count < 2) {
    return; /* a finger holds them, which can go either way */
  }
  const float *last = slide->pose[slide->count - 1].transform;
  const int down = last[5] != 0, steps = slide->count < STEPS ? slide->count : STEPS;
  way->down = down;
  way->from = down ? slide->port.y : slide->port.x;
  way->to = way->from + (down ? slide->port.h : slide->port.w);
  if (way->to <= way->from) {
    return;
  }
  for (int i = 0; i < steps; i++) {
    const AppPose *pose = &slide->pose[(int64_t)i * (slide->count - 1) / (steps - 1)];
    way->time[i] = pose->time + offset;
    way->shift[i] = pose->transform[4 + down];
    way->least = fminf(way->least, way->shift[i]);
    way->most = fmaxf(way->most, way->shift[i]);
  }
  way->count = steps;
}

/* How far FROM to TO is from the frame when it has moved by SHIFT, in frames. */
static float way_distance(const Way *way, float from, float to, float shift) {
  float gap = fmaxf(from + shift - way->to, way->from - (to + shift));
  return fmaxf(gap, 0) / (way->to - way->from);
}

/* The order in which workers take pictures, the lowest first. While their contents
 * glide, it goes by the moment when the picture would be there: those in sight then,
 * the longest first, then those that are still to come, and last what has gone past. */
static float turn(const Job *job, float shift) {
  enum { PASSED = 1000 };

  if (!job->way) {
    return job->distance;
  }
  const Way *way = &work.ways[job->way - 1];
  float left = way->shift[way->count - 1] - shift,
        distance = way_distance(way, job->from, job->to, shift);
  if (fabsf(left) < 1) {
    return distance;
  }
  float until = left < 0 ? job->to + shift - way->from : way->to - (job->from + shift);
  return until <= 0     ? PASSED + distance
         : distance > 0 ? distance
                        : -until / (way->to - way->from);
}

/* Mounted pictures precede requested pages, then speculative icons. Within
 * each group, take tiny previews before the pictures they stand in for. */
static int job_group(const Job *job) {
  int group = !job->prepared ? 0 : job->paged ? 1 : 2;
  return 2 * group + !job->tiny;
}

/* A large photo may have to wait for another one to finish. */
static int large_photo_running(void) {
  for (Job *job = work.jobs; job; job = job->next) {
    if (job->alone && job->state == Running) {
      return 1;
    }
  }
  return 0;
}

/* A single queue scan samples each moving list only once, even when a
 * whole screen of its thumbnails finishes decoding together. */
typedef struct {
  float shift[WAYS + 1];
  int sampled[WAYS + 1];
} Positions;

static float job_turn(const Job *job, Positions *positions, double now) {
  int way = job->way;
  if (way && !positions->sampled[way]) {
    positions->shift[way] = way_shift(&work.ways[way - 1], now);
    positions->sampled[way] = 1;
  }
  return turn(job, positions->shift[way]);
}

/* Called with the queue locked. All pictures on a slide share its position
 * for this selection. The next worker samples the slides again. */
static Job *next_job(double now) {
  int large_busy = -1; /* Check only when a large photo is waiting. */
  Job *next = NULL;
  int best_group = 0;
  float best_turn = 0;
  Positions positions = {0};
  for (Job *job = work.jobs; job; job = job->next) {
    if (job->state != Queued || !job->bytes) {
      continue;
    }
    if (job->alone) {
      if (large_busy < 0) {
        large_busy = large_photo_running();
      }
      if (large_busy) {
        continue;
      }
    }
    if (!next && !job->next) {
      return job;
    }
    int group = job_group(job);
    if (next && group > best_group) {
      continue;
    }
    float order = job_turn(job, &positions, now);
    if (!next || group < best_group || order < best_turn ||
        (order == best_turn && job->id < next->id)) {
      next = job;
      best_group = group;
      best_turn = order;
    }
  }
  work.passed += large_busy > 0 && !next;
  return next;
}

int gpu_picture_next(unsigned char **bytes, size_t *length,
                     char mime[GPU_PICTURE_MIME]) {
  int id = 0;
  double now = milliseconds();
  pthread_mutex_lock(&work.lock);
  Job *next = next_job(now);
  if (next) {
    id = next->id;
    next->state = Running;
    *bytes = next->bytes;
    *length = next->length;
    if (mime) {
      memcpy(mime, next->mime, sizeof next->mime);
    }
    next->bytes = NULL;
  }
  pthread_mutex_unlock(&work.lock);
  return id;
}

int gpu_picture_wanted(int id) {
  pthread_mutex_lock(&work.lock);
  Job *job = job_find(id);
  int wanted = job && job->state == Queued;
  if (wanted) {
    job->state = Running;
  }
  pthread_mutex_unlock(&work.lock);
  return wanted;
}

/* How far SOURCE, in display pixels, lets a picture of W by H be reduced. */
static int reduction(const AppImage *source, int w, int h) {
  int scale = gpu_picture_reduction(source, w, h), longest = w > h ? w : h;
  while (source->decode_edge > 0 && longest / (scale * 2) >= source->decode_edge) {
    scale *= 2;
  }
  while (longest / scale > 16384 || (int64_t)(w / scale) * (h / scale) > 16777216) {
    scale *= 2;
  }
  return scale;
}

int gpu_picture_reduce(int id, int w, int h) {
  int result = 0;
  pthread_mutex_lock(&work.lock);
  Job *job = job_find(id);
  if (job && w > 0 && h > 0 && (int64_t)w * h <= job->most) {
    job->w = w;
    job->h = h;
    result = job->reduction = reduction(&job->source, w, h);
  }
  pthread_mutex_unlock(&work.lock);
  return result;
}

static void done(int id, const GpuPixels *p, unsigned char *owned) {
  pthread_mutex_lock(&work.lock);
  Job *job = job_find(id); /* a running job stays until it's done */
  pthread_mutex_unlock(&work.lock);
  if (!job) {
    free(owned);
    return;
  }
  GpuImage *image = NULL;
  if (p && p->width > 0 && p->height > 0 && job->w > 0) {
    int rect[4] = {0, 0, p->width, p->height};
    if (job->paged && !job->mask && (int64_t)job->w * job->h >= 512 * 512) {
      filled(p->pixels, p->width, p->height, p->stride, rect);
    }
    GpuPixels part = {p->pixels + (size_t)rect[1] * p->stride + (size_t)rect[0] * 4,
                      rect[2], rect[3], p->stride, 0};
    float across = (float)job->w / p->width, down = (float)job->h / p->height;
    image = image_of(&part, job->mask, across, owned);
    owned = NULL;
    job->part[0] = rect[0] * across;
    job->part[1] = rect[1] * down;
    job->part[2] = rect[2] * across;
    job->part[3] = rect[3] * down;
  }
  free(owned);
  pthread_mutex_lock(&work.lock);
  job->pixels = image;
  job->state = Done;
  pthread_cond_broadcast(&work.done);
  pthread_mutex_unlock(&work.lock);
}

void gpu_picture_done(int id, const GpuPixels *p) {
  done(id, p, NULL);
}

void gpu_picture_take(int id, unsigned char *rgba, int w, int h) {
  done(id, rgba ? &(GpuPixels){rgba, w, h, (size_t)w * 4, 0} : NULL, rgba);
}

static Picture *insert(int resource, int mask) {
  Picture *p = calloc(1, sizeof *p);
  if (p) {
    p->resource = resource;
    p->mask = mask;
    p->mounted = store.pass;
    p->next = *bucket(resource);
    *bucket(resource) = p;
  }
  return p;
}

/* Move the pixels from a detached job into the picture cache. */
static void keep(Job *job) {
  Picture *p = find(job->source.resource, job->mask);
  if (!job->pixels && resident(p)) {
    p->finest = 1;
  } else if (job->pixels || !job->prepared) {
    if (!p && (p = insert(job->source.resource, job->mask)) && job->prepared) {
      p->mounted = 0;
    }
    if (p && !(resident(p) && p->reduction <= job->reduction)) {
      drop_pixels(p);
      p->pixels = job->pixels;
      job->pixels = NULL;
      p->failed = !p->pixels;
      p->w = job->w;
      p->h = job->h;
      p->reduction = job->reduction;
      p->paged = job->paged;
      p->late |= job->late;
      p->shown = 0;
      memcpy(p->part, job->part, sizeof p->part);
    }
  }
  job_free(job);
}

/* Wakes a worker for each picture that was asked for, or tries again next time. */
static void wake(void) {
  while (store.wakes && store.host.wake()) {
    store.wakes--;
  }
}

static int coming_into_view(const Job *job) {
  if (!job->way) {
    return 0;
  }
  const Way *way = &work.ways[job->way - 1];
  return turn(job, way_shift(way, milliseconds())) <= 0;
}

/* Packaged pictures may still need their CPU pixels for tinting. */
static int tile_candidate(const Job *job) {
  return job->state == Done && !job->offered && job->way && job->source.resource < 0 &&
         job->pixels && !job->mask && !job->paged &&
         (size_t)job->pixels->width * job->pixels->height <= GPU_THUMBNAIL_PIXELS;
}

static void clear_tiles(void) {
  if (!store.host.prepare_tiles) {
    return;
  }
  GpuImage *tiles[VISIBLE_JOBS];
  pthread_mutex_lock(&work.lock);
  int count = work.tile_count;
  memcpy(tiles, work.tiles, count * sizeof *tiles);
  work.tile_count = 0;
  pthread_mutex_unlock(&work.lock);
  for (int i = 0; i < count; i++) {
    gpu_image_release(tiles[i]);
  }
}

GpuImage *gpu_picture_ready_tile(void) {
  if (pthread_mutex_trylock(&work.lock)) {
    return NULL;
  }
  double now = milliseconds();
  Job *best = NULL;
  float nearest = 0;
  Positions positions = {0};
  for (Job *job = work.jobs; job; job = job->next) {
    if (!tile_candidate(job)) {
      continue;
    }
    float rank = job_turn(job, &positions, now);
    if (rank <= 0 && (!best || rank < nearest)) {
      best = job;
      nearest = rank;
    }
  }
  int slot = -1;
  for (int i = 0; i < work.tile_count; i++) {
    if ((!best && slot < 0) || work.ranks[i] < nearest) {
      slot = i;
      nearest = work.ranks[i];
    }
  }
  GpuImage *image = NULL;
  if (slot >= 0) {
    image = work.tiles[slot];
    int last = --work.tile_count;
    work.tiles[slot] = work.tiles[last];
    work.ranks[slot] = work.ranks[last];
  } else if (best) {
    best->offered = 1;
    image = best->pixels;
    gpu_image_retain(image);
  }
  pthread_mutex_unlock(&work.lock);
  return image;
}

int gpu_pictures_collect(void) {
  /* Detach one snapshot in queue order. A worker finishing after this
   * pass signals another collection, just as it would after a lone job. */
  Job *finished = NULL, **tail = &finished;
  int waiting = 0;
  Positions positions = {0};
  double now = store.host.prepare_tiles ? milliseconds() : 0;
  pthread_mutex_lock(&work.lock);
  for (Job *job = work.jobs, *next; job; job = next) {
    next = job->next;
    if (job->state == Done) {
      if (store.host.prepare_tiles && work.tile_count < VISIBLE_JOBS &&
          tile_candidate(job)) {
        float rank = job_turn(job, &positions, now);
        if (rank <= 0) {
          gpu_image_retain(job->pixels);
          work.ranks[work.tile_count] = rank;
          work.tiles[work.tile_count++] = job->pixels;
        }
      }
      job_unlink_locked(job);
      *tail = job;
      tail = &job->next;
    } else {
      waiting |= !job->prepared;
    }
  }
  *tail = NULL;
  store.wakes += work.passed;
  work.passed = 0;
  pthread_mutex_unlock(&work.lock);

  int ready = 0;
  while (finished) {
    Job *job = finished;
    finished = job->next;
    ready |= job->awaited || store.refused || coming_into_view(job);
    store.refused = 0;
    store.untold |= job->listener;
    keep(job);
  }
  if (!store.capturing) {
    wake();
  }
  /* One scene for all that finished far away, when the near ones are through. */
  ready |= store.untold && !waiting;
  store.untold &= !ready;
  return ready;
}

/* Decode at the requested size if still queued. The decoder calls back into
 * the queue, so let go of its lock for the call. */
static void finish(Job *job, const AppImage *source, int prepared) {
  pthread_mutex_lock(&work.lock);
  job->prepared = prepared;
  if (job->state == Queued) {
    job->source.w = source->w;
    job->source.h = source->h;
    pthread_mutex_unlock(&work.lock);
    store.host.decode(job->id, source, 1);
    pthread_mutex_lock(&work.lock);
  }
  while (job->state == Running) {
    pthread_cond_wait(&work.done, &work.lock);
  }
  job_unlink_locked(job); /* Also remove a decode that could not start. */
  pthread_mutex_unlock(&work.lock);
  keep(job);
}

/* An oversized picture may run on its own. */
static int fits(int count, uint64_t bytes, size_t extra, int limit) {
  return !count ||
         (count < limit && bytes <= QUEUED_BYTES && extra <= QUEUED_BYTES - bytes);
}

static int room(const AppImage *source, int limit) {
  /* The index includes preloads, pages and uncollected results. Only take
   * the worker lock to exclude them if the full index would be too big. */
  if (fits(store.pending_count, store.pending_bytes, source->length, limit)) {
    return 1;
  }
  uint64_t bytes = 0;
  int count = 0;
  pthread_mutex_lock(&work.lock);
  for (Job *job = work.jobs; job; job = job->next) {
    if (!job->prepared && !job->paged && job->state != Done) {
      count++;
      bytes += job->length;
    }
  }
  pthread_mutex_unlock(&work.lock);
  return fits(count, bytes, source->length, limit);
}

static int copy_source(Job *job, const AppImage *source) {
  job->bytes = malloc(source->length);
  if (!job->bytes) {
    return 0;
  }
  memcpy(job->bytes, source->bytes, source->length);
  job->length = source->length;
  snprintf(job->mime, sizeof job->mime, "%s", source->mime ? source->mime : "");
  return 1;
}

/* Where a scene has a picture. */
typedef struct {
  float now;  /* the way to the visible part, in windows */
  float soon; /* the same for the nearest that its contents glide on to */
  int way;    /* as in a job */
  float from, to;
} Place;

static void job_place(Job *job, const Place *at) {
  if (job->pass != store.pass || at->now < job->distance) {
    job->distance = at->now;
    job->way = at->way;
    job->from = at->from;
    job->to = at->to;
  }
  job->pass = store.pass;
}

/* Whether SOURCE has at most BYTES and PIXELS. OTHERS is the answer for a format that
 * only tells its size to its decoder. */
static int within(const AppImage *source, size_t bytes, int64_t pixels, int others) {
  const unsigned char *b = source->bytes;
  JpegHead head = {0};
  int elsewhere = source->mime && !strcmp(source->mime, ZX_PICTURE_FILE);
  size_t length = elsewhere ? ((const ZxPictureFile *)b)->length : source->length;
  if (!length || length > bytes) {
    return 0;
  }
  if (photo_head(source, &head)) {
    return (int64_t)head.w * head.h <= pixels;
  }
  if (source->length < 24 || memcmp(b, "\x89PNG", 4) != 0) {
    return others;
  }
  return !b[16] && !b[17] && !b[20] && !b[21] &&
         (int64_t)(b[18] << 8 | b[19]) * (b[22] << 8 | b[23]) <= pixels;
}

/* Whether SOURCE is decoded in a few milliseconds. */
static int small(const AppImage *source) {
  return within(source, 1 << 17, 1 << 20, 1);
}

/* Whether SOURCE is a preview of a few hundred bytes, which nobody should wait for. */
static int tiny(const AppImage *source) {
  return within(source, 1 << 12, 32 * 32, 0);
}

static int later(const AppImage *source, int mask, int awaited, int prepared, int limit,
                 const Place *at) {
  Job *job = job_for(source->resource, mask);
  if (job) {
    pthread_mutex_lock(&work.lock);
    if (job->state == Queued) {
      job->source.w = source->w;
      job->source.h = source->h;
      job->paged |= app_page_image(source);
    }
    job->awaited |= awaited;
    job->listener |= source->result != NULL;
    job->prepared &= prepared;
    job->mounted = store.pass;
    job_place(job, at);
    pthread_mutex_unlock(&work.lock);
    return 1;
  }
  if (limit && !room(source, limit)) {
    store.refused = 1;
    return 0;
  }
  job = job_create(source, mask);
  if (!job) {
    return 0;
  }
  if (store.host.wake && !copy_source(job, source)) {
    free(job);
    return 0;
  }
  job->tiny = tiny(source);
  job->awaited = awaited;
  job->listener = source->result != NULL;
  job->prepared = prepared;
  job_place(job, at);
  job_publish(job);
  if (store.host.wake) {
    store.wakes++;
    if (!store.capturing) {
      wake();
    }
  } else if (!store.host.decode(job->id, source, 0)) {
    job_cancel(job);
    return 0;
  }
  return 1;
}

/* Any picture of RESOURCE, and any job for one, however it is shown. */
static Picture *any_picture(int resource) {
  Picture *p = *bucket(resource);
  while (p && p->resource != resource) {
    p = p->next;
  }
  return p;
}

static Job *any_job(int resource) {
  Job *job = *job_bucket(resource);
  while (job && job->source.resource != resource) {
    job = job->same_bucket;
  }
  return job;
}

int gpu_picture_known(int resource) {
  return any_picture(resource) || any_job(resource);
}

int gpu_picture_prepare(const AppImage *source) {
  AppImage image = *source;
  image.w = image.h = 0; /* nobody knows how large it will be shown */
  return gpu_picture_known(image.resource) || later(&image, 0, 0, 1, 0, &(Place){0});
}

/* Nobody knew of the tint when a small packaged picture was prepared. */
static Picture *tinted(const AppImage *source) {
  Job *job = job_for(source->resource, 0);
  if (job && job->prepared && !job_cancel(job)) {
    finish(job, source, 1);
  }
  Picture *p = find(source->resource, 0);
  if (!p || p->used || !p->pixels || !p->pixels->pixels) {
    return NULL;
  }
  Picture *mask = insert(source->resource, 1);
  if (!mask) {
    return NULL;
  }
  const GpuImage *from = p->pixels;
  mask->pixels = image_of(
      &(GpuPixels){from->pixels, from->width, from->height, (size_t)from->width * 4, 0},
      1, 1, NULL);
  mask->w = p->w;
  mask->h = p->h;
  mask->reduction = p->reduction;
  mask->paged = p->paged;
  memcpy(mask->part, p->part, sizeof mask->part);
  forget(p);
  if (!mask->pixels) {
    forget(mask);
    return NULL;
  }
  return mask;
}

static unsigned little(const unsigned char *b) {
  return b[0] | b[1] << 8 | b[2] << 16 | (unsigned)b[3] << 24;
}

/* Straight RGBA of a canvas or a live frame, behind its dimensions. */
static Picture *raw(const AppImage *source, int mask) {
  Picture *p = find(source->resource, mask);
  p = p ? p : insert(source->resource, mask);
  if (!p) {
    return NULL;
  }
  drop_pixels(p);
  p->failed = 1;
  unsigned w = source->length >= 8 ? little(source->bytes) : 0;
  unsigned h = source->length >= 8 ? little(source->bytes + 4) : 0;
  int fragment = fragment_image(source);
  size_t bytes = (size_t)w * h * 4;
  if (!w || !h || w > 16384 || h > 16384 || w * h > 16777216 ||
      source->length - 8 < bytes) {
    return p;
  }
  size_t extra = source->length - 8 - bytes;
  if (fragment ? (mask || extra <= sizeof(GpuFragment) + 1 || extra > 65536 ||
                  source->bytes[source->length - 1])
               : extra != 0) {
    return p;
  }
  int rect[4] = {0, 0, (int)w, (int)h};
  if (!fragment && mask < 2 && source->resource < 0 && w * h >= 4096 &&
      w * h <= 512 * 512) {
    filled(source->bytes + 8, (int)w, (int)h, (size_t)w * 4, rect);
  }
  size_t stride = (size_t)rect[2] * 4;
  unsigned char *pixels = malloc(stride * rect[3]);
  if (!pixels) {
    return p;
  }
  if (fragment) {
    memcpy(pixels, source->bytes + 8, bytes);
  } else {
    for (int y = 0; y < rect[3]; y++) {
      gpu_premultiply(pixels + y * stride,
                      source->bytes + 8 + ((size_t)(rect[1] + y) * w + rect[0]) * 4,
                      rect[2]);
    }
  }
  p->pixels =
      image_of(&(GpuPixels){pixels, rect[2], rect[3], stride, 0}, mask, 1, pixels);
  if (fragment && p->pixels) {
    p->pixels->fragment = malloc(extra);
    if (!p->pixels->fragment) {
      drop_pixels(p);
      return p;
    }
    memcpy(p->pixels->fragment, source->bytes + 8 + bytes, extra);
    memcpy(p->pixels->seen, rect, sizeof rect);
  }
  p->failed = !p->pixels;
  p->w = (int)w;
  p->h = (int)h;
  p->reduction = 1;
  for (int i = 0; i < 4; i++) {
    p->part[i] = (float)rect[i];
  }
  return p;
}

/* Required pictures can wait for a worker. Opportunistic decodes charge
 * the scene's time budget and leave a running worker alone. */
static int at_once(const AppImage *source, int mask, double *spent) {
  double start = spent ? milliseconds() : 0;
  Job *job = job_for(source->resource, mask);
  if (!job) {
    job = job_create(source, mask);
    if (!job) {
      return 0;
    }
    job_publish(job);
  } else if (spent && job_state(job) != Queued) {
    return 0;
  }
  finish(job, source, 0);
  if (spent) {
    *spent += milliseconds() - start;
  }
  return 1;
}

/* React Native halves the radius on Android, to look like other platforms. */
static int way_to_show(const AppImage *image) {
  int radius = (int)(image->blur * store.scale) / 2;
  return (image->tinted != 0) | (radius < 1024 ? radius : 1024) << 1;
}

static AppImage on_display(const AppImage *source, float zoom) {
  AppImage image = *source;
  float scale = store.scale * (app_page_image(source) ? 1 : fmaxf(1, zoom));
  image.w = (int)ceilf(image.w * scale);
  image.h = (int)ceilf(image.h * scale);
  return image;
}

/* The picture as it can be shown now, or NULL while it's decoded elsewhere. SOURCE has
 * the pixels it covers. */
static Picture *load(const AppImage *source, int mask, const Place *at) {
  int page = app_page_image(source), packaged = source->resource >= 0;
  Picture *p = find(source->resource, mask);
  if (p &&
      (p->failed ||
       (resident(p) && (p->finest || p->reduction <= reduction(source, p->w, p->h))))) {
    return p;
  }
  if (!page && at->soon > AHEAD && (p || !source->result)) {
    return p;
  }
  if (rgba(source) || fragment_image(source)) {
    return raw(source, mask);
  }
  if (!p && mask == 1 && packaged && !store.host.waits && (p = tinted(source))) {
    return p;
  }
  /* What the program brings along is there from the first picture on, and one that was
   * lost with the graphics context comes back at once. Others follow when they are
   * ready, as in React Native. */
  int lost = p && p->pixels && !resident(p);
  int now = !store.host.waits && !store.ahead && at->now <= 0;
  // Neighbouring pages join after the first display. A layer touching the
  // viewport edge must not make capture wait for a worker or decode it here.
  int late = (store.host.late || (page && store.host.wake)) && store.scenes > 1 && !p;
  if (now && !resident(p) && ((packaged && !late) || lost)) {
    at_once(source, mask, NULL);
    return find(source->resource, mask);
  }
  int preview = !packaged && !resident(p) && tiny(source);
  if (!packaged && !resident(p) && !store.host.waits && !store.ahead &&
      (preview
           ? store.spent_tiny < TINY_TIME && at_once(source, mask, &store.spent_tiny)
           : now && store.spent < store.host.spare && small(source) &&
                 at_once(source, mask, &store.spent))) {
    return find(source->resource, mask);
  }
  if (store.ahead && !packaged) {
    return p; /* it would go before the page is shown */
  }
  if (store.ahead) {
    later(source, mask, 0, 1, 0, &(Place){0});
  } else {
    int limit = page || preview   ? 0
                : store.host.wake ? QUEUED_JOBS
                : at->now <= 0    ? VISIBLE_JOBS
                                  : NEAR_JOBS;
    later(source, mask, page || at->now <= 0, 0, limit, page ? &(Place){0} : at);
  }
  return p;
}

/* A picture that comes when its place is in sight already appears bit by bit. */
static void appear(GpuBuilder *b, Picture *p, int fade) {
  if (!fade || !p->late || !store.host.fades) {
    return;
  }
  double now = app_ahead_moves(store.glides) ? store.glides->time : milliseconds();
  if (!p->shown) {
    p->shown = now;
  }
  if (now < p->shown + fade) {
    gpu_builder_fade(b, now, p->shown, p->shown + fade);
  } else {
    p->late = 0;
  }
}

static Place place_of(const GpuBuilder *b, const AppImage *image) {
  /* The frame offset moves a picture by less than one unit. */
  Place at = {.now = gpu_builder_distance(b, image->x - 1, image->y - 1, image->w + 2,
                                          image->h + 2)};
  at.soon = at.now;
  const AppSlide *slide = gpu_builder_slide(b);
  ptrdiff_t index = slide && store.glides ? slide - store.glides->slide : WAYS;
  if (index < 0 || index >= WAYS || !work.ways[index].count) {
    return at;
  }
  const Way *way = &work.ways[index];
  at.way = (int)index + 1;
  at.from = way->down ? image->y : image->x;
  at.to = at.from + (way->down ? image->h : image->w);
  if (at.from + way->least < way->to && at.to + way->most > way->from) {
    at.soon = 0;
  } else {
    at.soon = way_distance(way, at.from, at.to, way->shift[way->count - 1]);
  }
  return at;
}

/* A cached decode may omit transparent margins. Intersect in source pixels
 * before mapping the remaining part into the snapped destination. */
static int draw_picture(GpuBuilder *b, Picture *p, const AppImage *image) {
  int sw = image->sw ? image->sw : p->w, sh = image->sh ? image->sh : p->h;
  if (image->sx < 0 || image->sy < 0 || sw <= 0 || sh <= 0 || sw > p->w - image->sx ||
      sh > p->h - image->sy) {
    return fail("source rectangle exceeds image resource", image->resource);
  }
  if (image->w <= 0 || image->h <= 0) {
    return 1;
  }
  ImagePlacement fit =
      image_placement(image, image->sx, image->sy, sw, sh, p->pixels->fragment != NULL);
  double left = fmax(fit.sx, p->part[0]), top = fmax(fit.sy, p->part[1]);
  double right = fmin(fit.sx + fit.sw, (double)p->part[0] + p->part[2]);
  double bottom = fmin(fit.sy + fit.sh, (double)p->part[1] + p->part[3]);
  if (right <= left || bottom <= top) {
    return 1;
  }
  if (store.scale != 1) {
    int across, down;
    gpu_builder_snap(b, fit.box, &across, &down);
  }
  double x = fit.box[0], y = fit.box[1], dx = fit.box[2] / fit.sw,
         dy = fit.box[3] / fit.sh;
  /* The scene has already culled rows outside the finger's travel. Keep
   * small pictures in that window without asking for any extra decodes. */
  const AppSlide *slide = gpu_builder_slide(b);
  if (slide && slide->follow.gesture && bytes_of(p) <= 4 * GPU_THUMBNAIL_PIXELS) {
    p->follows = 1;
  }
  p->used = 1;
  appear(b, p, image->fade);
  int ok = gpu_builder_image(
      b, p->pixels, (float)(x + (left - fit.sx) * dx), (float)(y + (top - fit.sy) * dy),
      (float)((right - left) * dx), (float)((bottom - top) * dy), image->radius,
      image_tint(image), (float)((left - p->part[0]) / p->part[2]),
      (float)((top - p->part[1]) / p->part[3]),
      (float)((right - p->part[0]) / p->part[2]),
      (float)((bottom - p->part[1]) / p->part[3]));
  gpu_builder_fade(b, 0, 0, 0);
  return ok;
}

int gpu_picture_capture(GpuBuilder *b, const AppImage *image) {
  if (!image->bytes || !image->length) {
    return 1;
  }
  int mask = way_to_show(image);
  AppImage shown = on_display(image, gpu_builder_scale(b));
  const Place place = place_of(b, image);
  const float near = fminf(place.now, place.soon);
  Picture *p = load(&shown, mask, &place);
  if (!resident(p) && near <= 0 && !store.ahead) {
    Job *job = job_for(image->resource, mask);
    if (job) {
      job->late = 1;
    }
  }
  if (!p) {
    return 1;
  }
  if (p->pass != store.pass) {
    p->follows = 0;
    p->distance = near;
  } else {
    p->distance = fminf(p->distance, near);
  }
  p->pass = store.pass;
  app_image_result(image, !p->failed);
  if (p->failed) {
    return (image->resource < 0 && !fragment_image(image)) ||
           fail("cannot decode image resource", image->resource);
  }
  if (!resident(p) || (place.now > 0 && !gpu_builder_moving(b))) {
    return 1;
  }
  return draw_picture(b, p, image);
}

void gpu_picture_gone(int resource) {
  Picture *p;
  while ((p = any_picture(resource))) {
    forget(p);
  }
  /* A worker keeps what it has begun until it is done. */
  for (Job *job = *job_bucket(resource), *next; job; job = next) {
    next = job->same_bucket;
    if (job->source.resource == resource) {
      job_cancel(job);
    }
  }
}

int gpu_picture_missing(GpuBuilder *b, const AppImage *image) {
  gpu_picture_gone(image->resource);
  const Place at = place_of(b, image);
  if (image->fade && !store.ahead && fminf(at.now, at.soon) <= 0) {
    Picture *p = insert(image->resource, way_to_show(image));
    if (!p) {
      return 0;
    }
    p->late = 1;
    p->pass = store.pass;
  }
  return 1;
}

/* Whether a scene has PICTURE. */
static int in_scene(const Picture *p) {
  return p->mounted && p->mounted == store.last;
}

static void prune_picture(Picture *p) {
  if (p->resource < 0 && p->mounted != store.pass) {
    forget(p);
    return;
  }
  /* A held scene can move after capture. Give its replacement a chance to
   * reuse a thumbnail, then evict it if that scene skipped the row. */
  if (p->follows && p->pass == store.last) {
    return;
  }
  if ((p->pass == store.last || p->follows) && p->distance > BEYOND && !p->paged) {
    drop_pixels(p);
  }
  p->follows = 0;
}

/* Both the color image and its mask stay mounted, even while decoding. */
static void mount_picture(int resource) {
  for (Picture *p = *bucket(resource); p; p = p->next) {
    if (p->resource == resource) {
      p->mounted = store.pass;
    }
  }
  for (Job *job = *job_bucket(resource); job; job = job->same_bucket) {
    if (job->source.resource == resource) {
      job->mounted = store.pass;
    }
  }
}

enum PruneJobs { UNMOUNTED, OUT_OF_REACH };

/* The scene thread owns the links and pass numbers. Take the worker lock
 * only when a job is obsolete, then detach the whole batch before freeing. */
static void prune_jobs(enum PruneJobs reason) {
  Job *discarded = NULL, **tail = &discarded;
  int locked = 0;
  for (Job *job = work.jobs, *next; job; job = next) {
    next = job->next;
    unsigned seen = reason == UNMOUNTED ? job->mounted : job->pass;
    if (job->prepared || seen == store.pass) {
      continue;
    }
    if (!locked) {
      pthread_mutex_lock(&work.lock);
      locked = 1;
    }
    if (job->state == Queued) {
      job_unlink_locked(job);
      *tail = job;
      tail = &job->next;
    }
  }
  if (locked) {
    pthread_mutex_unlock(&work.lock);
    *tail = NULL;
    free_jobs(discarded);
  }
}

void gpu_pictures_begin(const App *app, float scale, int shown) {
  store.scale = scale;
  store.ahead = !shown;
  store.pass++;
  store.error[0] = 0;
  if (!shown) {
    return;
  }
  store.capturing = 1;
  store.spent = store.spent_tiny = 0;
  store.glides = app->ahead;
  /* Rank finished decodes against the glide that requested them, before
   * replacing those curves with the new capture's coordinates. */
  store.scenes += store.scenes < 2;
  gpu_pictures_collect();
  double offset = app->ahead ? milliseconds() - app->ahead->time : 0;
  pthread_mutex_lock(&work.lock);
  for (int i = 0; i < WAYS; i++) {
    work.ways[i].count = 0;
    if (app->ahead && i < app->ahead->slides) {
      way_keep(&work.ways[i], &app->ahead->slide[i], offset);
    }
  }
  for (Job *job = work.jobs; job; job = job->next) {
    job->way = 0;
  }
  pthread_mutex_unlock(&work.lock);
  store.untold = 0;
  for (int i = 0; i < app->nimage; i++) {
    const AppImage *image = &app->image[i];
    if (!image->svg && !image->scene3d && (image->bytes || image->load)) {
      mount_picture(image->resource);
    }
  }
  each(prune_picture);
  prune_jobs(UNMOUNTED);
  store.last = store.pass;
}

static struct {
  size_t bytes;
  Picture *oldest;
} idle;

/* Pages that were prepared go before those someone has seen. */
static void find_idle(Picture *p) {
  if (p->resource < 0 || in_scene(p) || !p->pixels) {
    return;
  }
  idle.bytes += bytes_of(p);
  Picture *oldest = idle.oldest;
  if (!oldest || p->used < oldest->used ||
      (p->used == oldest->used && p->mounted < oldest->mounted)) {
    idle.oldest = p;
  }
}

static void limit_idle(size_t limit) {
  for (;;) {
    idle.bytes = 0;
    idle.oldest = NULL;
    each(find_idle);
    if (idle.bytes <= limit || !idle.oldest) {
      return;
    }
    forget(idle.oldest);
  }
}

void gpu_pictures_end(const App *app) {
  for (int i = 0; !store.ahead && i < app->nimage; i++) {
    const AppImage *image = &app->image[i];
    int mask = way_to_show(image);
    if (app_page_image(image) && !find(image->resource, mask)) {
      AppImage source = on_display(image, 1);
      later(&source, mask, 1, 0, 0, &(Place){0});
    }
  }
  if (!store.ahead) {
    clear_tiles();
    prune_jobs(OUT_OF_REACH);
  }
  store.capturing = 0;
  store.glides = NULL;
  wake();
  limit_idle(store.host.idle);
}

static struct {
  int scarce, hidden, pages;
} trim;

/* Icons stay while the window is there: few bytes that many controls use. */
enum { ICON = 1 << 20, ICONS = 4 << 20 };

static void trim_picture(Picture *p) {
  int icon = !p->paged && bytes_of(p) <= ICON;
  if (in_scene(p)) {
    /* A page beside the visible one would have to be there at the next touch. */
    if (trim.scarce && !p->paged && !(p->pass == store.last && p->distance <= 0)) {
      drop_pixels(p);
    }
  } else if ((!icon && (trim.scarce || !p->used)) || (trim.hidden && !p->used)) {
    trim.pages |= p->paged;
    forget(p);
  }
}

int gpu_pictures_trim(int scarce, int hidden) {
  clear_tiles();
  trim.scarce = scarce;
  trim.hidden = hidden;
  trim.pages = 0;
  for (Job *job = work.jobs, *next; job; job = next) {
    next = job->next;
    int page = job->prepared && job->paged;
    if ((page || (hidden && job->prepared)) && job_cancel(job)) {
      trim.pages |= page;
    }
  }
  each(trim_picture);
  limit_idle(scarce ? ICONS : store.host.idle / 3);
  return trim.pages;
}

void gpu_pictures_open(const GpuPictureHost *host) {
  store.host = *host;
}

void gpu_pictures_close(void) {
  clear_tiles();
  each(forget);
  pthread_mutex_lock(&work.lock);
  Job *jobs = work.jobs;
  work.jobs = NULL;
  work.passed = 0;
  pthread_mutex_unlock(&work.lock);
  free_jobs(jobs);
  memset(&store, 0, sizeof store);
}
