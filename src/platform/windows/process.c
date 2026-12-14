#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include "../process.h"
#include "../windows/host.h"

#include <errno.h>
#include <io.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Map the last Windows error onto errno for the caller. */
static void map_error(void) {
  switch (GetLastError()) {
  case ERROR_FILE_NOT_FOUND:
  case ERROR_PATH_NOT_FOUND:
  case ERROR_INVALID_DRIVE:
    errno = ENOENT;
    break;
  case ERROR_ACCESS_DENIED:
    errno = EACCES;
    break;
  case ERROR_NOT_ENOUGH_MEMORY:
  case ERROR_OUTOFMEMORY:
    errno = ENOMEM;
    break;
  case ERROR_INVALID_PARAMETER:
  case ERROR_INVALID_NAME:
  case ERROR_BAD_ARGUMENTS:
    errno = EINVAL;
    break;
  case ERROR_BAD_EXE_FORMAT:
  case ERROR_EXE_MACHINE_TYPE_MISMATCH:
    errno = ENOEXEC;
    break;
  case ERROR_BROKEN_PIPE:
  case ERROR_NO_DATA:
    errno = EPIPE;
    break;
  default:
    errno = EIO;
    break;
  }
}

static void clear(ZiranProcessResult *result) {
  result->status = 0;
  result->output = NULL;
  result->length = 0;
}

static size_t list_length(const char *const *list) {
  size_t length = 0;
  if (list) {
    while (list[length]) {
      length++;
    }
  }
  return length;
}

static int ensure_line(WCHAR **line, size_t *capacity, size_t needed) {
  if (*capacity >= needed) {
    return 1;
  }
  size_t next = *capacity ? *capacity : 256;
  while (next < needed) {
    next *= 2;
  }
  WCHAR *grown = realloc(*line, next * sizeof *grown);
  if (!grown) {
    errno = ENOMEM;
    return 0;
  }
  *line = grown;
  *capacity = next;
  return 1;
}

/* Append one argument quoted exactly the way the Microsoft CRT parses it,
   so the child's argv matches this argv. Backslash runs double before a
   quote or the closing quote, and embedded quotes become \". */
static int append_argument(WCHAR **line, size_t *capacity, size_t *used,
                           const WCHAR *arg) {
  size_t length = wcslen(arg);
  int quote = !length || wcspbrk(arg, L" \t\"") != NULL;
  if (!ensure_line(line, capacity, *used + 2 * length + 4)) {
    return 0;
  }
  WCHAR *out = *line;
  size_t at = *used, backslashes = 0;
  if (quote) {
    out[at++] = L'"';
  }
  for (size_t i = 0; i < length; i++) {
    if (arg[i] == L'\\') {
      backslashes++;
      continue;
    }
    if (arg[i] == L'"') {
      /* Only a quote doubles the run before it. */
      for (size_t b = 0; b < backslashes * 2; b++) {
        out[at++] = L'\\';
      }
      out[at++] = L'\\';
      out[at++] = L'"';
    } else {
      for (size_t b = 0; b < backslashes; b++) {
        out[at++] = L'\\';
      }
      out[at++] = arg[i];
    }
    backslashes = 0;
  }
  for (size_t b = 0; b < backslashes * (quote ? 2 : 1); b++) {
    out[at++] = L'\\';
  }
  if (quote) {
    out[at++] = L'"';
  }
  out[at++] = L' ';
  *used = at;
  return 1;
}

/* The command line holds every UTF-8 argument, quoted for the CRT. */
static WCHAR *build_command_line(const ZiranProcess *process) {
  WCHAR *line = NULL;
  size_t capacity = 0, used = 0;
  for (size_t i = 0; process->argv[i]; i++) {
    WCHAR *arg = zx_windows_wide(process->argv[i]);
    if (!arg) {
      free(line);
      errno = EINVAL;
      return NULL;
    }
    int appended = append_argument(&line, &capacity, &used, arg);
    free(arg);
    if (!appended) {
      free(line);
      return NULL;
    }
  }
  if (!ensure_line(&line, &capacity, used + 1)) {
    free(line);
    return NULL;
  }
  line[used ? used - 1 : 0] = 0;
  return line;
}

static int removed_wide(const WCHAR *entry, WCHAR **names, size_t count) {
  for (size_t i = 0; i < count; i++) {
    size_t length = wcslen(names[i]);
    if (!_wcsnicmp(entry, names[i], length) && entry[length] == L'=') {
      return 1;
    }
  }
  return 0;
}

/* Copy one "NAME=VALUE" entry plus its terminator into the block. */
static int append_entry(WCHAR **block, size_t *capacity, size_t *used,
                        const WCHAR *entry) {
  size_t length = wcslen(entry);
  if (!ensure_line(block, capacity, *used + length + 2)) {
    return 0;
  }
  memcpy(*block + *used, entry, (length + 1) * sizeof **block);
  *used += length + 1;
  return 1;
}

/* Whether an inherited entry is replaced by an overlay entry with the same
   name, compared the way Windows matches environment variables:
   case-insensitively. Hidden "=C:=" style entries are never overlaid. */
static int entry_replaced_wide(const WCHAR *entry, WCHAR **overlay, size_t count) {
  const WCHAR *equals = wcschr(entry, L'=');
  size_t length = equals ? (size_t)(equals - entry) : wcslen(entry);
  if (!length) {
    return 0;
  }
  for (size_t i = 0; i < count; i++) {
    if (overlay[i] && !_wcsnicmp(overlay[i], entry, length) &&
        overlay[i][length] == L'=') {
      return 1;
    }
  }
  return 0;
}

/* The UTF-16 environment block: inherited variables overlaid with the given
   "NAME=VALUE" replacements, minus removed names, terminated with an empty
   entry. Overlay and removal names match case-insensitively. */
static WCHAR *build_environment_block(const ZiranProcess *process) {
  size_t overlay_count = list_length(process->environment);
  size_t count = list_length(process->unset_environment);
  WCHAR **overlay = NULL, **names = NULL, *block = NULL;
  size_t capacity = 0, used = 0;
  int ok = 1;
  if (overlay_count) {
    overlay = malloc(overlay_count * sizeof *overlay);
    if (!overlay) {
      errno = ENOMEM;
      return NULL;
    }
    for (size_t i = 0; i < overlay_count; i++) {
      overlay[i] = zx_windows_wide(process->environment[i]);
      if (!overlay[i]) {
        while (i--) {
          free(overlay[i]);
        }
        free(overlay);
        errno = EINVAL;
        return NULL;
      }
    }
  }
  if (count) {
    names = malloc(count * sizeof *names);
    if (!names) {
      errno = ENOMEM;
      return NULL;
    }
    for (size_t i = 0; i < count; i++) {
      names[i] = zx_windows_wide(process->unset_environment[i]);
      if (!names[i]) {
        while (i--) {
          free(names[i]);
        }
        free(names);
        errno = EINVAL;
        return NULL;
      }
    }
  }
  WCHAR *current = GetEnvironmentStringsW();
  if (!current) {
    map_error();
    ok = 0;
  } else {
    for (WCHAR *p = current; ok && *p;) {
      if (!entry_replaced_wide(p, overlay, overlay_count) &&
          !removed_wide(p, names, count)) {
        ok = append_entry(&block, &capacity, &used, p);
      }
      p += wcslen(p) + 1;
    }
    if (!FreeEnvironmentStringsW(current) && ok) {
      map_error();
      ok = 0;
    }
  }
  for (size_t i = 0; ok && i < overlay_count; i++) {
    if (!removed_wide(overlay[i], names, count)) {
      ok = append_entry(&block, &capacity, &used, overlay[i]);
    }
  }
  if (ok) {
    ok = ensure_line(&block, &capacity, used + 1);
  }
  if (ok) {
    block[used] = 0;
  } else {
    free(block);
    block = NULL;
  }
  for (size_t i = 0; i < overlay_count; i++) {
    free(overlay[i]);
  }
  free(overlay);
  for (size_t i = 0; i < count; i++) {
    free(names[i]);
  }
  free(names);
  return block;
}

/* An inheritable duplicate keeps the caller's own handle unshared. */
static HANDLE inheritable(HANDLE source) {
  HANDLE duplicate;
  if (!source || source == INVALID_HANDLE_VALUE) {
    return NULL;
  }
  if (!DuplicateHandle(GetCurrentProcess(), source, GetCurrentProcess(), &duplicate, 0,
                       TRUE, DUPLICATE_SAME_ACCESS)) {
    map_error();
    return INVALID_HANDLE_VALUE;
  }
  return duplicate;
}

static HANDLE redirect_file(const char *path) {
  HANDLE file = INVALID_HANDLE_VALUE;
  WCHAR *wide = zx_windows_wide(path);
  if (wide) {
    SECURITY_ATTRIBUTES inherit = {sizeof inherit, NULL, TRUE};
    file = CreateFileW(wide, GENERIC_WRITE,
                       FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, &inherit,
                       CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
      map_error();
    }
    free(wide);
  } else {
    errno = EINVAL;
  }
  return file;
}

int ziran_process_run(const ZiranProcess *process, ZiranProcessResult *result) {
  if (!result) {
    errno = EINVAL;
    return -1;
  }
  clear(result);
  if (!process || !process->argv || !process->argv[0] ||
      (process->capture_output && process->output_path)) {
    errno = EINVAL;
    return -1;
  }
  int input_fd = process->input ? _fileno(process->input) : -1;
  if (process->input && input_fd < 0) {
    errno = EBADF;
    return -1;
  }

  WCHAR *line = NULL, *directory = NULL, *block = NULL;
  HANDLE stdin_handle = NULL, stdout_handle = NULL, stderr_handle = NULL;
  HANDLE pipe_read = NULL, pipe_write = NULL;
  LPPROC_THREAD_ATTRIBUTE_LIST attributes = NULL;
  PROCESS_INFORMATION child;
  memset(&child, 0, sizeof child);
  int saved = 0, failed = 0, attributes_ready = 0;

  if (!(line = build_command_line(process))) {
    return -1;
  }
  if (process->directory && !(directory = zx_windows_wide(process->directory))) {
    errno = EINVAL;
    goto fail;
  }
  if ((process->environment || process->unset_environment) &&
      !(block = build_environment_block(process))) {
    goto fail;
  }

  /* stdin, stdout and stderr become explicit inheritable duplicates, so no
     other handle reaches the child. */
  HANDLE source;
  source = process->input ? (HANDLE)_get_osfhandle(input_fd)
                          : GetStdHandle(STD_INPUT_HANDLE);
  if (process->input) {
    stdin_handle = inheritable(source);
  } else if (source && source != INVALID_HANDLE_VALUE) {
    stdin_handle = inheritable(source);
  }
  if (stdin_handle == INVALID_HANDLE_VALUE) {
    goto fail;
  }
  if (process->capture_output) {
    SECURITY_ATTRIBUTES inherit = {sizeof inherit, NULL, TRUE};
    if (!CreatePipe(&pipe_read, &pipe_write, &inherit, 0) ||
        !SetHandleInformation(pipe_read, HANDLE_FLAG_INHERIT, 0)) {
      map_error();
      goto fail;
    }
    stdout_handle = pipe_write;
  } else if (process->output_path) {
    stdout_handle = redirect_file(process->output_path);
    if (stdout_handle == INVALID_HANDLE_VALUE) {
      goto fail;
    }
  } else {
    source = GetStdHandle(STD_OUTPUT_HANDLE);
    if (source && source != INVALID_HANDLE_VALUE) {
      stdout_handle = inheritable(source);
      if (stdout_handle == INVALID_HANDLE_VALUE) {
        goto fail;
      }
    }
  }
  if (process->error_path) {
    stderr_handle = redirect_file(process->error_path);
    if (stderr_handle == INVALID_HANDLE_VALUE) {
      goto fail;
    }
  } else {
    source = GetStdHandle(STD_ERROR_HANDLE);
    if (source && source != INVALID_HANDLE_VALUE) {
      stderr_handle = inheritable(source);
      if (stderr_handle == INVALID_HANDLE_VALUE) {
        goto fail;
      }
    }
  }

  STARTUPINFOEXW startup;
  memset(&startup, 0, sizeof startup);
  startup.StartupInfo.cb = sizeof startup;
  startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  startup.StartupInfo.hStdInput = stdin_handle;
  startup.StartupInfo.hStdOutput = stdout_handle;
  startup.StartupInfo.hStdError = stderr_handle;
  HANDLE inherited[3];
  size_t inherited_count = 0;
  HANDLE *streams[] = {&stdin_handle, &stdout_handle, &stderr_handle};
  for (size_t i = 0; i < 3; i++) {
    if (*streams[i]) {
      inherited[inherited_count++] = *streams[i];
    }
  }
  if (inherited_count) {
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(NULL, 1, 0, &size);
    attributes = malloc(size);
    if (!attributes) {
      errno = ENOMEM;
      goto fail;
    }
    if (!InitializeProcThreadAttributeList(attributes, 1, 0, &size)) {
      map_error();
      goto fail;
    }
    attributes_ready = 1;
    if (!UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                   inherited, inherited_count * sizeof(HANDLE), NULL,
                                   NULL)) {
      map_error();
      goto fail;
    }
    attributes_ready = 1;
  }

  startup.lpAttributeList = attributes;
  DWORD flags = EXTENDED_STARTUPINFO_PRESENT;
  if (block) {
    flags |= CREATE_UNICODE_ENVIRONMENT;
  }
  if (!CreateProcessW(NULL, line, NULL, NULL, TRUE, flags, block, directory,
                      &startup.StartupInfo, &child)) {
    map_error();
    goto fail;
  }

  /* The parent copies of the redirections close now; the capture write end
     must close or reads never reach the end. */
  CloseHandle(child.hThread);
  if (stdin_handle) {
    CloseHandle(stdin_handle);
  }
  if (stdout_handle && stdout_handle != pipe_write) {
    CloseHandle(stdout_handle);
  }
  if (stderr_handle) {
    CloseHandle(stderr_handle);
  }
  if (pipe_write) {
    CloseHandle(pipe_write);
  }

  char *captured = NULL;
  size_t length = 0, capacity = 0;
  if (pipe_read) {
    char buffer[4096];
    for (;;) {
      DWORD read_length = 0;
      if (!ReadFile(pipe_read, buffer, sizeof buffer, &read_length, NULL)) {
        DWORD error = GetLastError();
        if (error != ERROR_BROKEN_PIPE) {
          SetLastError(error);
          map_error();
          saved = errno;
          failed = 1;
        }
        break;
      }
      if (!read_length) {
        break;
      }
      if (length + read_length + 1 > capacity) {
        size_t needed = length + (size_t)read_length + 1;
        size_t next = capacity ? capacity * 2 : 8192;
        while (next < needed) {
          if (next > SIZE_MAX / 2) {
            next = needed;
            break;
          }
          next *= 2;
        }
        char *grown = realloc(captured, next);
        if (!grown) {
          saved = ENOMEM;
          failed = 1;
          break;
        }
        captured = grown;
        capacity = next;
      }
      memcpy(captured + length, buffer, read_length);
      length += read_length;
    }
    CloseHandle(pipe_read);
  }

  if (WaitForSingleObject(child.hProcess, INFINITE) == WAIT_FAILED && !failed) {
    map_error();
    saved = errno;
    failed = 1;
  }
  DWORD code = 0;
  if (!GetExitCodeProcess(child.hProcess, &code) && !failed) {
    map_error();
    saved = errno;
    failed = 1;
  }
  CloseHandle(child.hProcess);
  if (attributes_ready) {
    DeleteProcThreadAttributeList(attributes);
  }
  if (attributes) {
    free(attributes);
  }
  free(line);
  free(directory);
  free(block);
  if (failed) {
    free(captured);
    errno = saved;
    return -1;
  }
  result->status = (int)code;
  if (pipe_read) {
    if (!captured && !(captured = malloc(1))) {
      errno = ENOMEM;
      return -1;
    }
    captured[length] = 0;
    result->output = captured;
    result->length = length;
  }
  return 0;

fail:
  if (stdin_handle && stdin_handle != INVALID_HANDLE_VALUE) {
    CloseHandle(stdin_handle);
  }
  if (stdout_handle && stdout_handle != pipe_write &&
      stdout_handle != INVALID_HANDLE_VALUE) {
    CloseHandle(stdout_handle);
  }
  if (stderr_handle && stderr_handle != INVALID_HANDLE_VALUE) {
    CloseHandle(stderr_handle);
  }
  if (pipe_read) {
    CloseHandle(pipe_read);
  }
  if (pipe_write) {
    CloseHandle(pipe_write);
  }
  if (attributes_ready) {
    DeleteProcThreadAttributeList(attributes);
  }
  if (attributes) {
    free(attributes);
  }
  free(line);
  free(directory);
  free(block);
  return -1;
}
