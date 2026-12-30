#include "host.h"
#include "../../zx/runtime.h"

#include <bcrypt.h>
#include <errno.h>
#include <fcntl.h>
#include <io.h>
#include <limits.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <winioctl.h>
#include <winternl.h>

WCHAR *zx_windows_wide(const char *text) {
  int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, NULL, 0);
  if (!size) {
    return NULL;
  }
  WCHAR *wide = malloc((size_t)size * sizeof *wide);
  if (wide &&
      !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, wide, size)) {
    free(wide);
    return NULL;
  }
  return wide;
}

char *zx_windows_utf8(const WCHAR *text) {
  int size =
      WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, -1, NULL, 0, NULL, NULL);
  if (!size) {
    return NULL;
  }
  char *utf8 = malloc((size_t)size);
  if (utf8 && !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, -1, utf8, size,
                                   NULL, NULL)) {
    free(utf8);
    return NULL;
  }
  return utf8;
}

char *zx_windows_appdata(void) {
  const WCHAR *value = _wgetenv(L"APPDATA");
  char *path = value && *value ? zx_windows_utf8(value) : NULL;
  for (char *p = path; p && *p; p++) {
    if (*p == '\\') {
      *p = '/';
    }
  }
  return path;
}

int zx_windows_prefers_dark(const WCHAR *key) {
  static const WCHAR personalize[] =
      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
  DWORD light = 1, size = sizeof light;
  if (RegGetValueW(HKEY_CURRENT_USER, key ? key : personalize, L"AppsUseLightTheme",
                   RRF_RT_REG_DWORD, NULL, &light, &size) != ERROR_SUCCESS) {
    return 0;
  }
  return light == 0;
}

int zx_windows_prefers_reduced_motion(void) {
  BOOL animate = TRUE;
  return SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0) && !animate;
}

/* Resolve before adding the extended-length prefix: that namespace does not
   interpret relative components or forward slashes. */
WCHAR *zx_windows_path(const char *path) {
  if (!path || !*path) {
    SetLastError(ERROR_PATH_NOT_FOUND);
    return NULL;
  }
  WCHAR *input = zx_windows_wide(path);
  if (!input) {
    SetLastError(ERROR_INVALID_NAME);
    return NULL;
  }
  for (WCHAR *p = input; *p; p++) {
    if (*p == L'/') {
      *p = L'\\';
    }
  }
  if (!wcsncmp(input, L"\\\\?\\", 4)) {
    return input;
  }
  DWORD size = GetFullPathNameW(input, 0, NULL, NULL);
  WCHAR *result = size ? malloc(((size_t)size + 8) * sizeof *result) : NULL;
  if (!result) {
    DWORD error = size ? ERROR_NOT_ENOUGH_MEMORY : GetLastError();
    free(input);
    SetLastError(error);
    return NULL;
  }
  DWORD n = GetFullPathNameW(input, size, result + 6, NULL);
  DWORD error = GetLastError();
  free(input);
  if (!n || n >= size) {
    free(result);
    SetLastError(error);
    return NULL;
  }
  if (!wcsncmp(result + 6, L"\\\\", 2)) {
    memcpy(result, L"\\\\?\\UNC\\", 8 * sizeof *result);
  } else {
    memmove(result + 4, result + 6, ((size_t)n + 1) * sizeof *result);
    memcpy(result, L"\\\\?\\", 4 * sizeof *result);
  }
  return result;
}

static HANDLE open_path(const char *path, DWORD access, DWORD flags) {
  WCHAR *wide = zx_windows_path(path);
  if (!wide) {
    return INVALID_HANDLE_VALUE;
  }
  HANDLE file =
      CreateFileW(wide, access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                  NULL, OPEN_EXISTING, flags, NULL);
  DWORD error = GetLastError();
  free(wide);
  SetLastError(error);
  return file;
}

static WCHAR *resolved_name(HANDLE file) {
  DWORD size = GetFinalPathNameByHandleW(file, NULL, 0, FILE_NAME_NORMALIZED);
  WCHAR *wide = size ? malloc((size_t)size * sizeof *wide) : NULL;
  DWORD length =
      wide ? GetFinalPathNameByHandleW(file, wide, size, FILE_NAME_NORMALIZED) : 0;
  if (!length || length >= size) {
    free(wide);
    return NULL;
  }
  return wide;
}

char *zx_windows_handle_path(HANDLE file) {
  WCHAR *wide = resolved_name(file);
  char *result = NULL;
  if (wide) {
    const WCHAR *name = wide;
    if (!wcsncmp(wide, L"\\\\?\\UNC\\", 8)) {
      wide[6] = L'\\';
      name = wide + 6;
    } else if (!wcsncmp(wide, L"\\\\?\\", 4)) {
      name = wide + 4;
    }
    result = zx_windows_utf8(name);
    for (char *c = result; c && *c; c++) {
      if (*c == '\\') {
        *c = '/';
      }
    }
  }
  free(wide);
  return result;
}

char *zx_windows_canonical_path(const char *path) {
  HANDLE file = open_path(path, 0, FILE_FLAG_BACKUP_SEMANTICS);
  if (file == INVALID_HANDLE_VALUE) {
    return NULL;
  }
  char *result = zx_windows_handle_path(file);
  CloseHandle(file);
  return result;
}

int zx_windows_executable(char *path, size_t size) {
  WCHAR wide[32768];
  DWORD length = GetModuleFileNameW(NULL, wide, sizeof wide / sizeof *wide);
  if (!length || length >= sizeof wide / sizeof *wide || size > INT_MAX ||
      !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1, path, (int)size,
                           NULL, NULL)) {
    return 0;
  }
  for (char *c = path; *c; c++) {
    if (*c == '\\') {
      *c = '/';
    }
  }
  return 1;
}

static WCHAR error_log[32768 + 16];

static int logging_errors;

static void remove_empty_error_log(void) {
  if (logging_errors && !ftell(stderr)) {
    fclose(stderr);
    _wremove(error_log);
  }
}

/* A program without a console has nowhere to show an error. It writes to
 * NAME-errors.log beside itself, and leaves no file if nothing went wrong. */
void zx_windows_error_log(void) {
  if (_fileno(stderr) >= 0) {
    return;
  }
  DWORD length = GetModuleFileNameW(NULL, error_log, 32768);
  if (!length || length >= 32768) {
    return;
  }
  WCHAR *name = wcsrchr(error_log, L'\\');
  WCHAR *extension = wcsrchr(name ? name : error_log, L'.');
  wcscpy(extension ? extension : error_log + length, L"-errors.log");
  if (_wfreopen(error_log, L"w", stderr)) {
    setvbuf(stderr, NULL, _IONBF, 0);
    logging_errors = 1;
    atexit(remove_empty_error_log);
  }
}

/* ziran-runw.exe is ziran-run.exe marked for the GUI subsystem, so Windows
 * gives it no console. Opened without standard streams, as by a double click,
 * it is detached: nobody sees what it writes. A pipe or file from the caller
 * keeps the program's output, so only the double click is detached. */
static int is_detached(void) {
  static int detached = -1;
  if (detached >= 0) {
    return detached;
  }
  detached = 0;
  const char *base = (const char *)GetModuleHandleW(NULL);
  const IMAGE_NT_HEADERS *headers =
      (const IMAGE_NT_HEADERS *)(base + ((const IMAGE_DOS_HEADER *)base)->e_lfanew);
  if (headers->OptionalHeader.Subsystem != IMAGE_SUBSYSTEM_WINDOWS_GUI) {
    return 0;
  }
  static const DWORD streams[] = {STD_INPUT_HANDLE, STD_OUTPUT_HANDLE,
                                  STD_ERROR_HANDLE};
  for (size_t i = 0; i < sizeof streams / sizeof *streams; i++) {
    HANDLE handle = GetStdHandle(streams[i]);
    if (handle && handle != INVALID_HANDLE_VALUE) {
      return 0;
    }
  }
  detached = 1;
  return 1;
}

/* Set while a failure ends with a message box; see zx_windows_error_box. */
static int error_box_armed;

/* The first lines of the error log and its path, in a box. A detached runner
 * has no console to print to, so without this a failed start looks like
 * nothing happening. The runner sets it as zx_before_exit, which zx_exit calls
 * with the status of a fatal error. */
void zx_windows_error_box(int status) {
  if (!status || !error_box_armed) {
    return;
  }
  error_box_armed = 0;
  fflush(stderr);
  char lines[1536];
  size_t length = 0;
  FILE *log = _wfopen(error_log, L"rb");
  if (log) {
    length = fread(lines, 1, sizeof lines - 1, log);
    fclose(log);
  }
  size_t used = 0;
  int count = 0;
  for (size_t i = 0; i < length && count < 6; i++) {
    if (lines[i] == '\n') {
      count++;
    }
    if (lines[i] != '\r') {
      lines[used++] = lines[i];
    }
  }
  while (used && (lines[used - 1] == '\n' || lines[used - 1] == ' ')) {
    used--;
  }
  lines[used] = 0;
  if (!used) {
    return; /* The program chose its exit status; nothing went wrong. */
  }
  static const WCHAR where[] = L"\n\nThe full error log is at\n";
  size_t capacity = sizeof lines + wcslen(error_log) + 128;
  WCHAR *text = malloc(capacity * sizeof *text);
  if (!text) {
    return;
  }
  int wide = MultiByteToWideChar(CP_UTF8, 0, lines, (int)used, text, (int)sizeof lines);
  if (wide <= 0) {
    free(text);
    return;
  }
  text[wide] = 0;
  wcscat(text, where);
  wcscat(text, error_log);
  MessageBoxW(NULL, text, L"Ziran", MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
  free(text);
}

/* First thing a Windows runner does. A detached runner starts its error log
 * now, so that a failure to load the program is kept too. Returns 1 when a
 * fatal error should end in zx_windows_error_box. ZIRAN_NO_ERROR_BOX=1 keeps
 * the log and drops the box, for tests and unattended runs. A caller that
 * gives the runner a pipe or file never gets a box. */
int zx_windows_runner_begin(void) {
  if (!is_detached()) {
    return 0;
  }
  zx_windows_error_log();
  const char *quiet = getenv("ZIRAN_NO_ERROR_BOX");
  if (logging_errors && !(quiet && *quiet && strcmp(quiet, "0"))) {
    error_box_armed = 1;
  }
  return error_box_armed;
}

/* Once the program is loaded, a program without a window gets the console
 * ziran-run.exe would have had, and one with a window keeps the error log of
 * a windowed executable. */
void zx_windows_runner_streams(int window) {
  if (!is_detached()) {
    return;
  }
  if (window) {
    zx_windows_error_log();
  } else if (AllocConsole() && _wfreopen(L"CONIN$", L"r", stdin) &&
             _wfreopen(L"CONOUT$", L"w", stdout) &&
             _wfreopen(L"CONOUT$", L"w", stderr)) {
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
    setvbuf(stderr, NULL, _IONBF, 0);
    /* Errors go to the console now; the log begun at startup is not needed. */
    error_box_armed = 0;
    if (logging_errors) {
      logging_errors = 0;
      _wremove(error_log);
    }
  }
}

const void *zx_windows_map_file(const char *path, size_t *size) {
  HANDLE file = open_path(path, GENERIC_READ, FILE_ATTRIBUTE_NORMAL);
  if (file == INVALID_HANDLE_VALUE) {
    return NULL;
  }
  LARGE_INTEGER length;
  HANDLE mapping = GetFileSizeEx(file, &length) && length.QuadPart > 0 &&
                           (uint64_t)length.QuadPart <= SIZE_MAX
                       ? CreateFileMappingW(file, NULL, PAGE_READONLY, 0, 0, NULL)
                       : NULL;
  CloseHandle(file);
  if (!mapping) {
    return NULL;
  }
  const void *bytes = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
  CloseHandle(mapping);
  if (bytes) {
    *size = (size_t)length.QuadPart;
  }
  return bytes;
}

/* Windows charges a process for the memory it commits, used or not. */
void *zx_windows_reserve(size_t size) {
  return VirtualAlloc(NULL, size, MEM_RESERVE, PAGE_NOACCESS);
}

/* Commits every page that holds a byte of the range; fresh pages read as zero. */
int zx_windows_commit(void *from, void *to) {
  return from >= to || VirtualAlloc(from, (size_t)((char *)to - (char *)from),
                                    MEM_COMMIT, PAGE_READWRITE) != NULL;
}

void zx_windows_release(void *span) {
  if (span) {
    VirtualFree(span, 0, MEM_RELEASE);
  }
}

static int file_descriptor(HANDLE file) {
  int fd = _open_osfhandle((intptr_t)file, _O_RDONLY | _O_BINARY | _O_NOINHERIT);
  if (fd == -1) {
    CloseHandle(file);
  }
  return fd;
}

static FILE *regular_stream(HANDLE file) {
  int fd = file_descriptor(file);
  if (fd == -1) {
    return NULL;
  }
  FILE *result = _fdopen(fd, "rb");
  if (!result) {
    _close(fd);
  }
  return result;
}

FILE *zx_windows_open_regular(const char *path) {
  HANDLE file = open_path(path, GENERIC_READ, FILE_FLAG_OPEN_REPARSE_POINT);
  if (file == INVALID_HANDLE_VALUE) {
    return NULL;
  }
  BY_HANDLE_FILE_INFORMATION info;
  if (GetFileType(file) != FILE_TYPE_DISK || !GetFileInformationByHandle(file, &info) ||
      (info.dwFileAttributes &
       (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) {
    CloseHandle(file);
    return NULL;
  }
  return regular_stream(file);
}

static int component(const char *name) {
  size_t length = strlen(name);
  return length && !strpbrk(name, "\\/:") && name[length - 1] != ' ' &&
         name[length - 1] != '.';
}

static int plain_disk(HANDLE file, int directory) {
  BY_HANDLE_FILE_INFORMATION info;
  return GetFileType(file) == FILE_TYPE_DISK &&
         GetFileInformationByHandle(file, &info) &&
         !(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
         ((info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) == directory;
}

HANDLE zx_windows_open_directory(const char *path) {
  HANDLE directory = open_path(
      path, FILE_LIST_DIRECTORY | FILE_TRAVERSE | FILE_READ_ATTRIBUTES | READ_CONTROL,
      FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS);
  if (directory != INVALID_HANDLE_VALUE && !plain_disk(directory, 1)) {
    CloseHandle(directory);
    SetLastError(ERROR_ACCESS_DENIED);
    return INVALID_HANDLE_VALUE;
  }
  return directory;
}

/* A host filesystem can resolve a link without reporting a reparse point
   (for example a Unix symlink under Wine). Verify both still-open handles
   describe the requested parent and single component before handing it out. */
static int direct_child(HANDLE parent, HANDLE child, const WCHAR *name) {
  WCHAR *base = resolved_name(parent);
  WCHAR *path = resolved_name(child);
  int ok = 0;
  if (base && path) {
    size_t n = wcslen(base);
    while (n && base[n - 1] == L'\\') {
      n--;
    }
    ok = n && wcslen(path) > n && path[n] == L'\\' &&
         CompareStringOrdinal(base, (int)n, path, (int)n, FALSE) == CSTR_EQUAL &&
         CompareStringOrdinal(path + n + 1, -1, name, -1, TRUE) == CSTR_EQUAL;
  }
  free(path);
  free(base);
  return ok;
}

HANDLE zx_windows_open_child(HANDLE directory, const char *name, int subfolder,
                             DWORD access, DWORD creation) {
  typedef NTSTATUS(NTAPI * CreateFileFn)(PHANDLE, ACCESS_MASK, POBJECT_ATTRIBUTES,
                                         PIO_STATUS_BLOCK, PLARGE_INTEGER, ULONG, ULONG,
                                         ULONG, ULONG, PVOID, ULONG);
  HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
  CreateFileFn create =
      (CreateFileFn)(void (*)(void))GetProcAddress(ntdll, "NtCreateFile");
  if (!component(name) || !create) {
    SetLastError(ERROR_INVALID_NAME);
    return INVALID_HANDLE_VALUE;
  }
  WCHAR *wide = zx_windows_wide(name);
  HANDLE file = INVALID_HANDLE_VALUE;
  DWORD error = ERROR_INVALID_NAME;
  if (wide) {
    size_t bytes = wcslen(wide) * sizeof *wide;
    if (bytes && bytes <= USHRT_MAX - sizeof *wide) {
      UNICODE_STRING path = {(USHORT)bytes, (USHORT)(bytes + sizeof *wide), wide};
      OBJECT_ATTRIBUTES attributes;
      InitializeObjectAttributes(&attributes, &path, OBJ_CASE_INSENSITIVE, directory,
                                 NULL);
      IO_STATUS_BLOCK io;
      ULONG flags = FILE_OPEN_REPARSE_POINT | FILE_SYNCHRONOUS_IO_NONALERT |
                    (subfolder ? FILE_DIRECTORY_FILE : FILE_NON_DIRECTORY_FILE);
      ULONG disposition = creation == CREATE_NEW    ? FILE_CREATE
                          : creation == OPEN_ALWAYS ? FILE_OPEN_IF
                                                    : FILE_OPEN;
      HANDLE found;
      NTSTATUS status = create(&found, access | SYNCHRONIZE, &attributes, &io, NULL,
                               FILE_ATTRIBUTE_NORMAL,
                               FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               disposition, flags, NULL, 0);
      if (status >= 0) {
        if (plain_disk(found, subfolder) && direct_child(directory, found, wide)) {
          file = found;
          error = ERROR_SUCCESS;
        } else {
          CloseHandle(found);
          error = ERROR_ACCESS_DENIED;
        }
      } else {
        typedef ULONG(WINAPI * ErrorFn)(NTSTATUS);
        ErrorFn translate =
            (ErrorFn)(void (*)(void))GetProcAddress(ntdll, "RtlNtStatusToDosError");
        error = translate ? translate(status) : ERROR_ACCESS_DENIED;
      }
    }
  }
  free(wide);
  SetLastError(error);
  return file;
}

int zx_windows_remove_handle(HANDLE file) {
  FILE_DISPOSITION_INFO disposition = {.DeleteFile = TRUE};
  return SetFileInformationByHandle(file, FileDispositionInfo, &disposition,
                                    sizeof disposition) != 0;
}

static int rename_child(HANDLE file, HANDLE directory, const char *name, BOOL replace) {
  typedef NTSTATUS(NTAPI * SetInfoFn)(HANDLE, PIO_STATUS_BLOCK, PVOID, ULONG,
                                      FILE_INFORMATION_CLASS);
  HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
  SetInfoFn set_information =
      (SetInfoFn)(void (*)(void))GetProcAddress(ntdll, "NtSetInformationFile");
  if (!set_information) {
    return 0;
  }
  WCHAR *wide = component(name) ? zx_windows_wide(name) : NULL;
  if (!wide) {
    return 0;
  }
  size_t length = wcslen(wide) * sizeof *wide;
  size_t size = offsetof(FILE_RENAME_INFO, FileName) + length + sizeof *wide;
  FILE_RENAME_INFO *rename = calloc(1, size);
  int ok = 0;
  if (rename) {
    rename->ReplaceIfExists = replace;
    rename->RootDirectory = directory;
    rename->FileNameLength = (DWORD)length;
    memcpy(rename->FileName, wide, length);
    IO_STATUS_BLOCK io;
    ok = set_information(file, &io, rename, (ULONG)size, FileRenameInformation) >= 0;
  }
  free(rename);
  free(wide);
  return ok;
}

int zx_windows_rename_handle(HANDLE file, HANDLE directory, const char *name) {
  return rename_child(file, directory, name, TRUE);
}

int zx_windows_publish_handle(HANDLE file, HANDLE directory, const char *name) {
  return rename_child(file, directory, name, FALSE);
}

int zx_windows_file_directory(FILE *file) {
  HANDLE image = (HANDLE)_get_osfhandle(_fileno(file));
  char *path = zx_windows_handle_path(image);
  char *name = path ? strrchr(path, '/') : NULL;
  if (!name) {
    free(path);
    return -1;
  }
  char drive[] = {path[0], ':', '/', 0};
  const char *parent = path;
  if (name == path + 2 && path[1] == ':') {
    parent = drive;
  } else {
    *name = 0;
  }
  HANDLE directory = open_path(
      parent, GENERIC_READ, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT);
  if (directory != INVALID_HANDLE_VALUE) {
    BY_HANDLE_FILE_INFORMATION root, current, opened;
    HANDLE entry =
        GetFileInformationByHandle(directory, &root) &&
                !(root.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
            ? zx_windows_open_child(directory, name + 1, 0, GENERIC_READ, OPEN_EXISTING)
            : INVALID_HANDLE_VALUE;
    int match = entry != INVALID_HANDLE_VALUE &&
                GetFileInformationByHandle(entry, &current) &&
                GetFileInformationByHandle(image, &opened) &&
                current.dwVolumeSerialNumber == opened.dwVolumeSerialNumber &&
                current.nFileIndexHigh == opened.nFileIndexHigh &&
                current.nFileIndexLow == opened.nFileIndexLow;
    if (entry != INVALID_HANDLE_VALUE) {
      CloseHandle(entry);
    }
    if (!match) {
      CloseHandle(directory);
      directory = INVALID_HANDLE_VALUE;
    }
  }
  free(path);
  return directory == INVALID_HANDLE_VALUE ? -1 : file_descriptor(directory);
}

FILE *zx_windows_open_beneath(int directory, const char *path) {
  HANDLE root = (HANDLE)_get_osfhandle(directory), at = root;
  if (root == INVALID_HANDLE_VALUE || strpbrk(path, "\\:")) {
    return NULL;
  }
  for (;;) {
    const char *slash = strchr(path, '/');
    size_t length = slash ? (size_t)(slash - path) : strlen(path);
    char name[1024];
    if (!length || length >= sizeof name || path[length - 1] == '.' ||
        path[length - 1] == ' ') {
      break;
    }
    memcpy(name, path, length);
    name[length] = 0;
    HANDLE next =
        zx_windows_open_child(at, name, slash != NULL, GENERIC_READ, OPEN_EXISTING);
    if (at != root) {
      CloseHandle(at);
    }
    if (next == INVALID_HANDLE_VALUE) {
      return NULL;
    }
    if (!slash) {
      return regular_stream(next);
    }
    at = next;
    path = slash + 1;
  }
  if (at != root) {
    CloseHandle(at);
  }
  return NULL;
}

int zx_windows_relative_link(const char *path, char *target, size_t size) {
  HANDLE file =
      open_path(path, 0, FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS);
  if (file == INVALID_HANDLE_VALUE) {
    DWORD error = GetLastError();
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? 0 : -1;
  }

  /* The relative substitute name is the symlink target Windows actually uses. */
  struct {
    DWORD tag;
    WORD size, reserved, offset, length, label_offset, label_length;
    DWORD flags;
    WCHAR target[MAXIMUM_REPARSE_DATA_BUFFER_SIZE / sizeof(WCHAR)];
  } link;

  enum { LINK_PREFIX = offsetof(typeof(link), target), RELATIVE_LINK = 1 };

  DWORD received = 0;
  int ok = DeviceIoControl(file, FSCTL_GET_REPARSE_POINT, NULL, 0, &link,
                           MAXIMUM_REPARSE_DATA_BUFFER_SIZE, &received, NULL);
  CloseHandle(file);
  if (!ok || received < LINK_PREFIX || link.tag != IO_REPARSE_TAG_SYMLINK ||
      link.flags != RELATIVE_LINK || !link.length ||
      (link.offset | link.length) % sizeof(WCHAR) ||
      (size_t)link.offset + link.length > received - LINK_PREFIX || size < 2 ||
      size > INT_MAX) {
    return -1;
  }
  const WCHAR *name = link.target + link.offset / sizeof(WCHAR);
  int length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, name,
                                   link.length / sizeof(WCHAR), target, (int)size - 1,
                                   NULL, NULL);
  if (!length || memchr(target, 0, (size_t)length)) {
    return -1;
  }
  for (int i = 0; i < length; i++) {
    if (target[i] == '\\') {
      target[i] = '/';
    }
  }
  target[length] = 0;
  return 1;
}

static int random_bytes(void *host, unsigned char *bytes, size_t length) {
  (void)host;
  while (length) {
    ULONG chunk = length > ULONG_MAX ? ULONG_MAX : (ULONG)length;
    if (BCryptGenRandom(NULL, bytes, chunk, BCRYPT_USE_SYSTEM_PREFERRED_RNG)) {
      return 0;
    }
    bytes += chunk;
    length -= chunk;
  }
  return 1;
}

void zx_host_prepare(ZxRuntime *r) {
  r->random_bytes = random_bytes;
}
