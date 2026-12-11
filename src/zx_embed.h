#ifndef ZIRAN_ZX_EMBED_H
#define ZIRAN_ZX_EMBED_H

/* Compact process-host API for embedding a compiled ZX UI inside an
 * existing native X11 window. The host keeps its own event loop and calls
 * zx_embed_tick from it; this library never takes the event loop over.
 *
 * The child is the ZX runner started from argv, launched with the embed
 * parent in its environment (ZIRAN_EMBED_PARENT). The runner opens an
 * undecorated window, reparents itself into the parent window, fills it,
 * publishes its window as the _ZIRAN_EMBED_WINDOW property on the parent
 * and exits when the parent window is destroyed. For images with declared
 * native providers, pass the normal launch command so providers load; the
 * packaged form is one runner process exec'd directly with a launch config
 * file (see docs/embedding.md). */

#include <X11/Xlib.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ZxEmbed ZxEmbed;

typedef enum {
  ZX_EMBED_PENDING = 0, /* child is starting; handshake not complete yet. */
  ZX_EMBED_READY,       /* the runner window now lives inside the parent. */
  ZX_EMBED_EXITED,      /* the child process ended; see zx_embed_exit_status. */
  ZX_EMBED_FAILED       /* the child ended with an error; see zx_embed_error. */
} ZxEmbedState;

typedef struct {
  /* Full child command line, NULL-terminated. The first entry is the
   * program; remaining entries are the image path and its arguments. */
  const char *const *argv;
  /* Optional NULL-terminated environment; NULL inherits the host
   * environment. ZIRAN_EMBED_PARENT is always added for the child. */
  char *const *environment;
  /* The host's own X11 connection; shared with the host event loop and
   * never opened or closed by this library. */
  Display *display;
  /* The window the runner must occupy. The runner fills it; callers move
   * or resize it through zx_embed_rect afterwards. */
  Window parent;
} ZxEmbedConfig;

/* Start the child. Returns NULL and fills error when the child could not
 * be started. */
ZxEmbed *zx_embed_start(const ZxEmbedConfig *config, char *error,
                        size_t error_capacity);

/* Pump child state: reap the process, drain its captured standard error
 * and read the handshake property. Call this from the host event loop. */
void zx_embed_tick(ZxEmbed *embed);

ZxEmbedState zx_embed_state(const ZxEmbed *embed);

/* The runner's window inside the parent, or None until it is ready. */
Window zx_embed_window(const ZxEmbed *embed);

/* The raw waitpid status of the ended child process. */
int zx_embed_exit_status(const ZxEmbed *embed);

/* The tail of the child's standard error, or an empty string. */
const char *zx_embed_error(const ZxEmbed *embed);

/* Move and resize the runner window inside the parent window. */
void zx_embed_rect(ZxEmbed *embed, int x, int y, int width, int height);

/* Map or unmap the runner window without touching the child process. */
void zx_embed_show(ZxEmbed *embed);
void zx_embed_hide(ZxEmbed *embed);

/* Give the runner window the keyboard focus. */
void zx_embed_focus(ZxEmbed *embed);

/* Ask the child to stop politely; the next ticks escalate to SIGKILL. */
void zx_embed_stop(ZxEmbed *embed);

/* Stop a living child, release resources and free the handle. */
void zx_embed_free(ZxEmbed *embed);

#ifdef __cplusplus
}
#endif

#endif
