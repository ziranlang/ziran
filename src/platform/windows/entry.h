/* Include after defining ziran_main. Link MinGW tools with -municode. */
#ifdef _WIN32
#include "host.h"
#include <fcntl.h>
#include <io.h>
#include <stdlib.h>

int wmain(int argc, WCHAR **wide) {
#ifdef ZIRAN_CONFIGURABLE_RUNNER
  if (zx_windows_runner_begin()) {
    zx_before_exit = zx_windows_error_box;
  }
#endif
  char **argv = calloc((size_t)argc + 1, sizeof *argv);
  if (!argv) {
    return 1;
  }
  int converted = 0;
  for (; converted < argc; converted++) {
    argv[converted] = zx_windows_utf8(wide[converted]);
    if (!argv[converted]) {
      break;
    }
  }
  int status = 1;
  if (converted == argc) {
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
    status = ziran_main(argc, argv);
  }
  for (int i = 0; i < converted; i++) {
    free(argv[i]);
  }
  free(argv);
  return status;
}
#endif
