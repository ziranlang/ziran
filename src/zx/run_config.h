#ifndef ZIRAN_RUN_CONFIG_H
#define ZIRAN_RUN_CONFIG_H

/* Launch configuration through a descriptor: the compiler CLI hands the
 * runner a memfd with {root, libraries, imageFd} and, where it can compile the
 * busiest functions of a running program, hotCode: {digest, library, compiler}. */
#define ZIRAN_RUN_CONFIG_FD "ZIRAN_RUN_CONFIG_FD"

/* Launch configuration through a file: packaged hosts point the runner at
 * {root, image, libraries} on disk with paths relative to the file. */
#define ZIRAN_RUN_CONFIG "ZIRAN_RUN_CONFIG"

/* Set by zx_embed_start or the --embed-parent runner option: the runner
 * opens undecorated, reparents into this X11 window, fills it and exits
 * when the window is destroyed. */
#define ZIRAN_EMBED_PARENT "ZIRAN_EMBED_PARENT"

#endif
