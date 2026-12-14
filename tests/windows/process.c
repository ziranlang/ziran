/* Exercises the process host API. Without a mode argument this is the
   parent running every case against itself as the child; with a mode
   argument the test binary is the child process. POSIX builds exercise
   src/platform/posix/process.c natively; Windows builds exercise
   src/platform/windows/process.c under Wine. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#include <shellapi.h>
#else
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "platform/process.h"
#include "platform/files.h"

static int failures = 0;

#define CHECK(condition, name)                                                         \
  do {                                                                                 \
    if (condition) {                                                                   \
      printf("ok %s\n", name);                                                         \
    } else {                                                                           \
      printf("FAIL %s\n", name);                                                       \
      failures++;                                                                      \
    }                                                                                  \
  } while (0)

static const char *child_path;

/* Every parent case fills one argv array: the test binary itself, the child
   mode, then mode arguments, then NULL. */
static void child_argv(const char **argv, const char *mode) {
  argv[0] = child_path;
  argv[1] = mode;
}

/* Clears the redirection state so the next case starts from inheritance. */
static void finish(ZiranProcess *process, ZiranProcessResult *result) {
  free(result->output);
  process->capture_output = 0;
}

#ifdef _WIN32

static char *wide_utf8(const WCHAR *wide) {
  int size = WideCharToMultiByte(CP_UTF8, 0, wide, -1, NULL, 0, NULL, NULL);
  char *text = size ? malloc((size_t)size) : NULL;
  if (text && !WideCharToMultiByte(CP_UTF8, 0, wide, -1, text, size, NULL, NULL)) {
    free(text);
    return NULL;
  }
  return text;
}

static void print_utf8(const WCHAR *wide) {
  char *text = wide_utf8(wide);
  if (text) {
    fputs(text, stdout);
    free(text);
  }
}

/* The child prints wide command line arguments as UTF-8, which is exactly
   the round trip ziran_process_run performs for its UTF-8 argv. */
static int child_main(int argc, WCHAR **argv) {
  _setmode(_fileno(stdout), _O_BINARY);
  _setmode(_fileno(stdin), _O_BINARY);
  _setmode(_fileno(stderr), _O_BINARY);
  const WCHAR *mode = argc > 1 ? argv[1] : L"";
  if (!wcscmp(mode, L"argv")) {
    for (int i = 2; i < argc; i++) {
      print_utf8(argv[i]);
      fputc('\n', stdout);
    }
  } else if (!wcscmp(mode, L"env")) {
    for (int i = 2; i < argc; i++) {
      WCHAR *block = GetEnvironmentStringsW();
      size_t length = wcslen(argv[i]);
      const WCHAR *found = NULL;
      for (WCHAR *p = block; *p; p += wcslen(p) + 1) {
        if (!_wcsnicmp(p, argv[i], length) && p[length] == L'=') {
          found = p;
          break;
        }
      }
      fputs("env ", stdout);
      print_utf8(argv[i]);
      fputs("=", stdout);
      if (found) {
        print_utf8(found + length + 1);
      } else {
        fputs("<unset>", stdout);
      }
      fputc('\n', stdout);
      FreeEnvironmentStringsW(block);
    }
  } else if (!wcscmp(mode, L"stdin")) {
    char block[4096];
    DWORD read_length = 0;
    while (ReadFile(GetStdHandle(STD_INPUT_HANDLE), block, sizeof block, &read_length,
                    NULL) &&
           read_length) {
      fwrite(block, 1, read_length, stdout);
    }
  } else if (!wcscmp(mode, L"cwd")) {
    WCHAR wide[4096];
    DWORD length = GetCurrentDirectoryW(sizeof wide / sizeof *wide, wide);
    if (length && length < sizeof wide / sizeof *wide) {
      print_utf8(wide);
      fputc('\n', stdout);
    }
  } else if (!wcscmp(mode, L"fail")) {
    return 3;
  } else if (!wcscmp(mode, L"binary")) {
    for (int value = 0; value < 256; value++) {
      putchar(value);
    }
    putchar('X');
  } else if (!wcscmp(mode, L"big")) {
    char block[65536];
    memset(block, 'A', sizeof block);
    for (int i = 0; i < 48; i++) {
      fwrite(block, 1, sizeof block, stdout);
    }
  } else if (!wcscmp(mode, L"stderr")) {
    fputs("error text\n", stderr);
    fputs("stdout line\n", stdout);
  }
  return 0;
}

static void parent_main(void) {
  ZiranProcessResult result;
  ZiranProcess process;
  const char *argv[64];
  char block[65536];

  /* Plain capture. */
  memset(&process, 0, sizeof process);
  child_argv(argv, "argv");
  argv[2] = "hello";
  argv[3] = NULL;
  process.argv = argv;
  process.capture_output = 1;
  int status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.status == 0, "capture status");
  CHECK(result.output && !strcmp(result.output, "hello\n"), "capture text");
  CHECK(result.length == 6, "capture length");
  finish(&process, &result);

  /* Binary capture keeps every byte plus the terminator. */
  child_argv(argv, "binary");
  argv[2] = NULL;
  process.argv = argv;
  process.capture_output = 1;
  status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.length == 257, "binary length");
  CHECK(result.output && !result.output[0] &&
            (unsigned char)result.output[255] == 255 && result.output[256] == 'X' &&
            !result.output[257],
        "binary bytes and terminator");
  finish(&process, &result);

  /* A large capture cannot deadlock on the pipe buffer. */
  child_argv(argv, "big");
  argv[2] = NULL;
  process.argv = argv;
  process.capture_output = 1;
  status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.length == 48 * 65536, "large capture");
  finish(&process, &result);

  /* Arguments round trip through the CRT quoting rules. */
  child_argv(argv, "argv");
  argv[2] = "two words";
  argv[3] = "a\"quote";
  argv[4] = "back\\slash";
  argv[5] = "trailing\\";
  argv[6] = "C:\\path\\file";
  argv[7] = "*?[glob]";
  argv[8] = "$HOME";
  argv[9] = "h\xc3\xa9llo";
  argv[10] = "";
  argv[11] = NULL;
  process.argv = argv;
  process.capture_output = 1;
  status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.output &&
            !strcmp(result.output, "two words\na\"quote\nback\\slash\ntrailing\\\n"
                                   "C:\\path\\file\n*?[glob]\n$HOME\nh\xc3\xa9llo\n\n"),
        "verbatim arguments");
  finish(&process, &result);

  /* Empty captures still yield a terminated buffer. */
  child_argv(argv, "argv");
  argv[2] = NULL;
  process.argv = argv;
  process.capture_output = 1;
  status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.output && !result.output[0] && !result.length,
        "empty capture");
  finish(&process, &result);

  /* Exit codes surface in status. */
  child_argv(argv, "fail");
  argv[2] = NULL;
  process.argv = argv;
  status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.status == 3, "exit code");

  /* Launch failures report errno instead of running anything. */
  argv[0] = "ziran-no-such-program-xyz";
  argv[1] = NULL;
  process.argv = argv;
  errno = 0;
  status = ziran_process_run(&process, &result);
  CHECK(status == -1 && errno == ENOENT, "missing program");

  /* A file that exists but cannot execute keeps its real error. */
  FILE *bad = fopen("badprog.txt", "wb");
  fputs("not an executable format\n", bad);
  fclose(bad);
  argv[0] = "badprog.txt";
  argv[1] = NULL;
  process.argv = argv;
  errno = 0;
  status = ziran_process_run(&process, &result);
  CHECK(status == -1 && errno == ENOEXEC, "bad executable");

  /* A file redirection truncates and writes exactly the child output. */
  child_argv(argv, "big");
  argv[2] = NULL;
  process.argv = argv;
  process.output_path = "out.bin";
  status = ziran_process_run(&process, &result);
  FILE *file = fopen("out.bin", "rb");
  size_t read_length = file ? fread(block, 1, sizeof block, file) : 0;
  CHECK(status == 0 && read_length == 65536 && block[0] == 'A', "output path write");
  if (file) {
    fclose(file);
  }
  process.output_path = NULL;

  /* stderr redirection while stdout is captured. */
  child_argv(argv, "stderr");
  argv[2] = NULL;
  process.argv = argv;
  process.error_path = "err.txt";
  process.capture_output = 1;
  status = ziran_process_run(&process, &result);
  file = fopen("err.txt", "rb");
  read_length = file ? fread(block, 1, sizeof block, file) : 0;
  CHECK(status == 0 && result.output && !strcmp(result.output, "stdout line\n") &&
            read_length == 11 && !memcmp(block, "error text\n", 11),
        "error path with capture");
  finish(&process, &result);
  process.error_path = NULL;
  process.capture_output = 0;

  /* stdin flows from the given stream at its current position. */
  file = fopen("in.txt", "wb");
  fwrite("pipe-stand-in\n", 1, 14, file);
  fclose(file);
  file = fopen("in.txt", "rb");
  child_argv(argv, "stdin");
  argv[2] = NULL;
  process.argv = argv;
  process.input = file;
  process.capture_output = 1;
  status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.output && !strcmp(result.output, "pipe-stand-in\n"),
        "stdin stream");
  finish(&process, &result);
  fclose(file);
  process.input = NULL;
  process.capture_output = 0;

  /* The child runs in the requested directory. */
  _mkdir("sub");
  WCHAR wide[4096];
  GetCurrentDirectoryW(sizeof wide / sizeof *wide, wide);
  size_t length = wcslen(wide);
  wide[length] = L'\\';
  wide[length + 1] = 0;
  wcscat(wide, L"sub");
  char *directory = wide_utf8(wide);
  child_argv(argv, "cwd");
  argv[2] = NULL;
  process.argv = argv;
  process.directory = directory;
  process.capture_output = 1;
  status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.output &&
            strlen(result.output) == strlen(directory) + 1 &&
            !strncmp(result.output, directory, strlen(directory)),
        "working directory");
  finish(&process, &result);

  /* A failing working directory reports errno. */
  process.directory = "Z:\\no-such-directory-xyz";
  status = ziran_process_run(&process, &result);
  CHECK(status == -1, "missing directory");
  free(directory);
  process.directory = NULL;
  process.capture_output = 0;

  /* Environment overlays replace by name and keep the rest. */
  _putenv_s("OVER", "first");
  child_argv(argv, "env");
  argv[2] = "OVER";
  argv[3] = "SystemRoot";
  argv[4] = NULL;
  process.argv = argv;
  static const char *overlay[] = {"OVER=second", NULL};
  process.environment = overlay;
  process.capture_output = 1;
  status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.output && strstr(result.output, "env OVER=second\n") &&
            strstr(result.output, "env SystemRoot="),
        "environment overlay keeps inherited");
  finish(&process, &result);
  process.environment = NULL;

  /* Unset names disappear in the child only, after the overlay, and match
     case-insensitively. */
  _putenv_s("TESTUNSET", "parent-keeps");
  child_argv(argv, "env");
  argv[2] = "testunset";
  argv[3] = "OVER";
  argv[4] = NULL;
  process.argv = argv;
  static const char *overlay2[] = {"OVER=kept", NULL};
  static const char *unsets[] = {"TestUnset", "OVER", NULL};
  process.environment = overlay2;
  process.unset_environment = unsets;
  process.capture_output = 1;
  status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.output &&
            !strcmp(result.output, "env testunset=<unset>\nenv OVER=<unset>\n"),
        "unset after overlay");
  finish(&process, &result);
  const char *kept = getenv("TESTUNSET");
  CHECK(kept && !_stricmp(kept, "parent-keeps"), "parent environment untouched");
  _putenv_s("TESTUNSET", "");
  _putenv_s("OVER", "");
  process.unset_environment = NULL;
  process.environment = NULL;
  process.capture_output = 0;

  /* A closed parent stdout still leaves room for the redirection handles. */
  int saved_stdout = _dup(1);
  _close(1);
  child_argv(argv, "big");
  argv[2] = NULL;
  process.argv = argv;
  process.capture_output = 1;
  status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.length == 48 * 65536, "closed stdout capture");
  finish(&process, &result);
  _dup2(saved_stdout, 1);
  _close(saved_stdout);
  process.capture_output = 0;

  printf(failures ? "FAILURES: %d\n" : "ALL WINDOWS PROCESS TESTS PASSED\n", failures);
}

#else

static int child_main(int argc, char **argv) {
  const char *mode = argc > 1 ? argv[1] : "";
  if (!strcmp(mode, "argv")) {
    for (int i = 2; i < argc; i++) {
      printf("%s\n", argv[i]);
    }
  } else if (!strcmp(mode, "env")) {
    for (int i = 2; i < argc; i++) {
      const char *value = getenv(argv[i]);
      printf("env %s=%s\n", argv[i], value ? value : "<unset>");
    }
  } else if (!strcmp(mode, "stdin")) {
    char block[4096];
    size_t read_length;
    while ((read_length = fread(block, 1, sizeof block, stdin)) > 0) {
      fwrite(block, 1, read_length, stdout);
    }
  } else if (!strcmp(mode, "cwd")) {
    char cwd[4096];
    printf("%s\n", getcwd(cwd, sizeof cwd) ? cwd : "?");
  } else if (!strcmp(mode, "fail")) {
    return 3;
  } else if (!strcmp(mode, "signal")) {
    kill(getpid(), SIGTERM);
  } else if (!strcmp(mode, "binary")) {
    for (int value = 0; value < 256; value++) {
      putchar(value);
    }
    putchar('X');
  } else if (!strcmp(mode, "big")) {
    char block[65536];
    memset(block, 'A', sizeof block);
    for (int i = 0; i < 48; i++) {
      fwrite(block, 1, sizeof block, stdout);
    }
  } else if (!strcmp(mode, "stderr")) {
    fputs("error text\n", stderr);
    fputs("stdout line\n", stdout);
  }
  return 0;
}

static void parent_main(void) {
  ZiranProcessResult result;
  ZiranProcess process;
  const char *argv[64];
  char block[65536];

  /* Plain capture. */
  memset(&process, 0, sizeof process);
  child_argv(argv, "argv");
  argv[2] = "hello";
  argv[3] = NULL;
  process.argv = argv;
  process.capture_output = 1;
  int status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.status == 0, "capture status");
  CHECK(result.output && !strcmp(result.output, "hello\n"), "capture text");
  CHECK(result.length == 6, "capture length");
  finish(&process, &result);

  /* Binary capture keeps every byte plus the terminator. */
  child_argv(argv, "binary");
  argv[2] = NULL;
  process.argv = argv;
  process.capture_output = 1;
  status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.length == 257, "binary length");
  CHECK(result.output && !result.output[0] &&
            (unsigned char)result.output[255] == 255 && result.output[256] == 'X' &&
            !result.output[257],
        "binary bytes and terminator");
  finish(&process, &result);

  /* A large capture cannot deadlock on the pipe buffer. */
  child_argv(argv, "big");
  argv[2] = NULL;
  process.argv = argv;
  process.capture_output = 1;
  status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.length == 48 * 65536, "large capture");
  finish(&process, &result);

  /* Arguments pass through verbatim without a shell. */
  child_argv(argv, "argv");
  argv[2] = "two words";
  argv[3] = "a\"quote";
  argv[4] = "back\\slash";
  argv[5] = "trailing\\";
  argv[6] = "*?[glob]";
  argv[7] = "$HOME";
  argv[8] = "h\xc3\xa9llo";
  argv[9] = "";
  argv[10] = NULL;
  process.argv = argv;
  process.capture_output = 1;
  status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.output &&
            !strcmp(result.output, "two words\na\"quote\nback\\slash\ntrailing\\\n"
                                   "*?[glob]\n$HOME\nh\xc3\xa9llo\n\n"),
        "verbatim arguments");
  finish(&process, &result);

  /* Empty captures still yield a terminated buffer. */
  child_argv(argv, "argv");
  argv[2] = NULL;
  process.argv = argv;
  process.capture_output = 1;
  status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.output && !result.output[0] && !result.length,
        "empty capture");
  finish(&process, &result);

  /* Exit codes and signals surface in status. */
  child_argv(argv, "fail");
  argv[2] = NULL;
  process.argv = argv;
  status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.status == 3, "exit code");
  child_argv(argv, "signal");
  process.argv = argv;
  status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.status == 128 + 15, "signal status");

  /* Launch failures report errno instead of running anything. */
  argv[0] = "ziran-no-such-program-xyz";
  argv[1] = NULL;
  process.argv = argv;
  errno = 0;
  status = ziran_process_run(&process, &result);
  CHECK(status == -1 && errno == ENOENT, "missing program");

  /* A file that exists but cannot execute keeps its real error. */
  FILE *bad = fopen("badprog", "wb");
  fputs("not an executable format\n", bad);
  fclose(bad);
  chmod("badprog", 0755);
  argv[0] = "./badprog";
  argv[1] = NULL;
  process.argv = argv;
  errno = 0;
  status = ziran_process_run(&process, &result);
  CHECK(status == -1 && errno == ENOEXEC, "bad executable");

  /* The PATH search reports the found file's real error, not ENOENT. */
  char search_directory[4096];
  if (!getcwd(search_directory, sizeof search_directory)) {
    search_directory[0] = 0;
  }
  char search_path[4200];
  snprintf(search_path, sizeof search_path, "PATH=%s", search_directory);
  const char *search_environment[2] = {search_path, NULL};
  argv[0] = "badprog";
  argv[1] = NULL;
  process.argv = argv;
  process.environment = search_environment;
  errno = 0;
  status = ziran_process_run(&process, &result);
  CHECK(status == -1 && errno == ENOEXEC, "search keeps real error");
  process.environment = NULL;

  /* A file redirection truncates and writes exactly the child output. */
  child_argv(argv, "big");
  argv[2] = NULL;
  process.argv = argv;
  process.output_path = "out.bin";
  status = ziran_process_run(&process, &result);
  FILE *file = fopen("out.bin", "rb");
  size_t read_length = file ? fread(block, 1, sizeof block, file) : 0;
  CHECK(status == 0 && read_length == 65536 && block[0] == 'A', "output path write");
  if (file) {
    fclose(file);
  }
  process.output_path = NULL;

  /* stderr redirection while stdout is captured. */
  child_argv(argv, "stderr");
  argv[2] = NULL;
  process.argv = argv;
  process.error_path = "err.txt";
  process.capture_output = 1;
  status = ziran_process_run(&process, &result);
  file = fopen("err.txt", "rb");
  read_length = file ? fread(block, 1, sizeof block, file) : 0;
  CHECK(status == 0 && result.output && !strcmp(result.output, "stdout line\n") &&
            read_length == 11 && !memcmp(block, "error text\n", 11),
        "error path with capture");
  finish(&process, &result);
  process.error_path = NULL;
  process.capture_output = 0;

  /* stdin flows from the given stream at its current position. */
  file = fopen("in.txt", "wb");
  fwrite("pipe-stand-in\n", 1, 14, file);
  fclose(file);
  file = fopen("in.txt", "rb");
  child_argv(argv, "stdin");
  argv[2] = NULL;
  process.argv = argv;
  process.input = file;
  process.capture_output = 1;
  status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.output && !strcmp(result.output, "pipe-stand-in\n"),
        "stdin stream");
  finish(&process, &result);
  fclose(file);
  process.input = NULL;
  process.capture_output = 0;

  /* The child runs in the requested directory. */
  mkdir("sub", 0755);
  char directory[4096];
  snprintf(directory, sizeof directory, "%s/sub",
           getcwd(block, sizeof block) ? block : ".");
  child_argv(argv, "cwd");
  argv[2] = NULL;
  process.argv = argv;
  process.directory = directory;
  process.capture_output = 1;
  status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.output &&
            strlen(result.output) == strlen(directory) + 1 &&
            !strncmp(result.output, directory, strlen(directory)),
        "working directory");
  finish(&process, &result);

  /* A failing working directory reports errno instead of a status. */
  process.directory = "/no-such-directory-xyz";
  status = ziran_process_run(&process, &result);
  CHECK(status == -1 && errno == ENOENT, "missing directory");
  process.directory = NULL;
  process.capture_output = 0;

  /* Environment overlays replace by name and keep the rest. */
  setenv("OVER", "first", 1);
  child_argv(argv, "env");
  argv[2] = "OVER";
  argv[3] = "PATH";
  argv[4] = NULL;
  process.argv = argv;
  static const char *overlay[] = {"OVER=second", NULL};
  process.environment = overlay;
  process.capture_output = 1;
  status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.output && strstr(result.output, "env OVER=second\n") &&
            strstr(result.output, "env PATH="),
        "environment overlay keeps inherited");
  finish(&process, &result);
  process.environment = NULL;

  /* Unset names disappear in the child only, after the overlay. */
  setenv("TESTUNSET", "parent-keeps", 1);
  child_argv(argv, "env");
  argv[2] = "TESTUNSET";
  argv[3] = "OVER";
  argv[4] = NULL;
  process.argv = argv;
  static const char *overlay2[] = {"OVER=kept", NULL};
  static const char *unsets[] = {"TESTUNSET", "OVER", NULL};
  process.environment = overlay2;
  process.unset_environment = unsets;
  process.capture_output = 1;
  status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.output &&
            !strcmp(result.output, "env TESTUNSET=<unset>\nenv OVER=<unset>\n"),
        "unset after overlay");
  finish(&process, &result);
  const char *kept = getenv("TESTUNSET");
  CHECK(kept && !strcmp(kept, "parent-keeps"), "parent environment untouched");
  unsetenv("TESTUNSET");
  unsetenv("OVER");
  process.unset_environment = NULL;
  process.environment = NULL;
  process.capture_output = 0;

  /* Closed standard streams leave no descriptor for the child to clobber. */
  int saved_stdout = fcntl(STDOUT_FILENO, F_DUPFD, 10);
  int saved_stdin = fcntl(STDIN_FILENO, F_DUPFD, 10);
  close(STDOUT_FILENO);
  close(STDIN_FILENO);
  child_argv(argv, "big");
  argv[2] = NULL;
  process.argv = argv;
  process.capture_output = 1;
  status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.length == 48 * 65536, "closed stdio capture");
  finish(&process, &result);
  dup2(saved_stdout, STDOUT_FILENO);
  dup2(saved_stdin, STDIN_FILENO);
  close(saved_stdout);
  close(saved_stdin);
  process.capture_output = 0;

  printf(failures ? "FAILURES: %d\n" : "ALL POSIX PROCESS TESTS PASSED\n", failures);
}

#endif

int main(int argc, char **argv) {
  (void)argc;
  (void)argv;
#ifdef _WIN32
  child_path = host_executable_path();
  int wide_argc = 0;
  WCHAR **wide_argv = CommandLineToArgvW(GetCommandLineW(), &wide_argc);
  if (wide_argc > 1) {
    int code = child_main(wide_argc, wide_argv);
    LocalFree(wide_argv);
    return code;
  }
  LocalFree(wide_argv);
#else
  child_path = argv[0];
  /* An absolute program path survives the child's working directory change. */
  char resolved[4096];
  if (realpath(argv[0], resolved)) {
    child_path = resolved;
  }
  if (argc > 1) {
    return child_main(argc, argv);
  }
#endif
  parent_main();
  return failures ? 1 : 0;
}
