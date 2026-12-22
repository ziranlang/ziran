#ifndef ZIRAN_PLATFORM_PROCESS_H
#define ZIRAN_PLATFORM_PROCESS_H

#include <stddef.h>
#include <stdio.h>

/* Launch a child process without a shell. Arguments, environment entries and
   paths are UTF-8. ziran_process_run returns 0 once the child was launched and
   waited for, and -1 with errno when any launch, capture or wait step fails;
   on failure the caller's result is left cleared. No fallback replaces a
   failed launch. */
typedef struct {
  /* NUL-terminated argument list. argv[0] is the program, resolved through
     the child environment's PATH on POSIX (a bare name is not found when the
     child has no PATH; there is no default search path) and through the
     CreateProcess search on Windows. */
  const char *const *argv;
  /* Child working directory, or NULL to inherit the parent's. */
  const char *directory;
  /* Child stdin, or NULL to inherit the parent's. Pass the stream at the
     position and with the buffered content the child should see; flush it
     first. */
  FILE *input;
  /* Child stdout and stderr redirection files, created and truncated with
     0644 permissions on POSIX, or NULL to inherit the parent's streams. */
  const char *output_path, *error_path;
  /* Capture stdout into a malloc'd, NUL-terminated buffer with result.length
     bytes before the terminator. Empty captures still yield a non-NULL
     buffer. The caller frees result.output. Capture and output_path are
     mutually exclusive. The pipe is drained while the child runs, so large
     outputs cannot deadlock. */
  int capture_output;
  /* NULL-terminated "NAME=VALUE" entries overlaid onto the inherited
     environment: each replaces the inherited variable of the same name and
     the others are added. NULL inherits the environment unchanged. Names
     match case-insensitively on Windows. */
  const char *const *environment;
  /* NULL-terminated variable names removed from the child environment only,
     applied after the overlay; the parent environment is never modified. */
  const char *const *unset_environment;
  /* POSIX process group the child joins before it starts the program, or 0 to
     stay in the parent's group. Ignored on Windows. */
  int group;
} ZiranProcess;

typedef struct {
  /* Exit code, or 128 plus the signal number when POSIX killed the child. */
  int status;
  /* Captured stdout when capture_output was set; NULL otherwise. */
  char *output;
  /* Captured byte count, excluding the terminator. */
  size_t length;
} ZiranProcessResult;

int ziran_process_run(const ZiranProcess *process, ZiranProcessResult *result);

#ifdef __linux__
/* A child bound to a single compilation. Each complete request must precede
   its reply. Close the stream after the last reply, then reap the child
   before publishing the compilation result. */
typedef struct ZiranChannel {
  FILE *reader;
  int pid;
} ZiranChannel;

int ziran_channel_open(ZiranChannel *, const char *const *argv);
int ziran_channel_send(ZiranChannel *, const void *, size_t);
int ziran_channel_receive(ZiranChannel *, char **, size_t *);
int ziran_channel_finish(ZiranChannel *);
int ziran_channel_wait(ZiranChannel *);
#endif

#endif
