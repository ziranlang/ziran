/* Runs a command, then prints its peak resident memory as one JSON line.
 *
 * Linux keeps the high-water mark of the process that forked a child, so a
 * workload started directly by the Python harness would report at least the
 * harness's own size. Started from this small program it reports its own. */
#include <stdio.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: peak COMMAND [ARGUMENT...]\n");
    return 2;
  }
  pid_t child = fork();
  if (child < 0) {
    perror("fork");
    return 2;
  }
  if (!child) {
    execvp(argv[1], argv + 1);
    perror(argv[1]);
    _exit(127);
  }
  int status = 0;
  struct rusage usage;
  if (wait4(child, &status, 0, &usage) != child) {
    perror("wait4");
    return 2;
  }
  /* The child has exited, so its output is already complete in the shared file. */
  printf("{\"peak_rss_kib\": %ld}\n", usage.ru_maxrss);
  return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}
