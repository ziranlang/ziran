#ifndef ZIRAN_GPU_PICTURES_H
#define ZIRAN_GPU_PICTURES_H
#include "scene.h"

/* The pictures of an app, for hosts whose platform decodes them away from the thread
 * that builds the scenes. Each is kept once, as pixels on its way to the GPU and then
 * as a texture. It's decoded near the size it is shown in, only close to the visible
 * part, and shows as it is while a sharper one is on its way. */

typedef struct {
  /* Has SOURCE decoded for JOB: with NOW before it returns, otherwise elsewhere. SOURCE
   * and its bytes are only valid during the call. Returns 0 if it can't start. */
  int (*decode)(int job, const AppImage *source, int now);
  /* Unless it's NULL, pictures for later wait here, and this has a worker call
   * gpu_picture_next once. Returns 0 if it can't. */
  int (*wake)(void);
  size_t idle; /* bytes for packaged pictures that no scene shows any more */
  int waits;   /* DECODE only works later: no scene can have a picture at once */
  int late;    /* only the first scene waits for its packaged pictures */
  int spare; /* milliseconds that a scene may spend on small pictures in sight, so that
              * those a list jumps to are there with it */
  int prepare_tiles; /* the render thread can upload between frames */
  int fades;         /* the window draws a scene again while a picture in it appears */
} GpuPictureHost;

void gpu_pictures_open(const GpuPictureHost *);
void gpu_pictures_close(void);

/* Around the capture of a scene in SCALE. SHOWN is 0 for a page that nobody sees yet.
 */
void gpu_pictures_begin(const App *, float scale, int shown);
void gpu_pictures_end(const App *);
/* Draws a picture whose bytes are loaded. Returns 0 with an error. */
int gpu_picture_capture(GpuBuilder *, const AppImage *);
/* The program has no bytes for a picture of the scene, not yet or no longer. */
int gpu_picture_missing(GpuBuilder *, const AppImage *);
/* The program has released the picture that RESOURCE names. */
void gpu_picture_gone(int resource);
const char *gpu_pictures_error(void);
/* Takes finished pictures. Returns whether a scene waits for one of them. */
int gpu_pictures_collect(void);
/* Render thread only. Take one reference to a decoded list thumbnail until
 * the next capture is ready. Never waits for a worker or starts a decode. */
GpuImage *gpu_picture_ready_tile(void);

/* Decodes a packaged picture before a scene has it. */
int gpu_picture_known(int resource);
int gpu_picture_prepare(const AppImage *source);
/* Frees what the window doesn't show; the textures go with the next sweep of the
 * renderer. SCARCE also takes pages that were just left and pictures close by, HIDDEN
 * those prepared for the window. Returns whether prepared pages are gone. */
int gpu_pictures_trim(int scarce, int hidden);

/* For whoever decodes, on any thread. The first returns whether anyone still wants the
 * picture; if so, the last has to follow. The second returns how many pixels of a
 * picture of W by H to take together, across and down, or 0 if it can't be shown. */
int gpu_picture_wanted(int job);

/* Takes the waiting picture that is nearest to the visible part, or returns 0. The
 * caller clears and frees its BYTES and does the same as after gpu_picture_wanted. MIME
 * may be NULL. */
enum { GPU_PICTURE_MIME = 64 };

int gpu_picture_next(unsigned char **bytes, size_t *length,
                     char mime[GPU_PICTURE_MIME]);
void gpu_picture_bytes_free(unsigned char *bytes, size_t length);
int gpu_picture_reduce(int job, int w, int h);
/* Premultiplied RGBA, or NULL for a picture that can't be decoded. */
void gpu_picture_done(int job, const GpuPixels *);
/* The same for pixels from malloc without gaps, which then belong to the picture. */
void gpu_picture_take(int job, unsigned char *rgba, int w, int h);
#endif
