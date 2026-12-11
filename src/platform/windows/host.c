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

static HANDLE open_path(const char *path, DWORD access, DWORD flags) {
  WCHAR *wide = zx_windows_wide(path);
  if (!wide) {
    SetLastError(ERROR_INVALID_NAME);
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

char *zx_windows_canonical_path(const char *path) {
  HANDLE file = open_path(path, 0, FILE_FLAG_BACKUP_SEMANTICS);
  if (file == INVALID_HANDLE_VALUE) {
    return NULL;
  }
  DWORD size = GetFinalPathNameByHandleW(file, NULL, 0, FILE_NAME_NORMALIZED);
  WCHAR *wide = size ? malloc((size_t)size * sizeof *wide) : NULL;
  DWORD length =
      wide ? GetFinalPathNameByHandleW(file, wide, size, FILE_NAME_NORMALIZED) : 0;
  CloseHandle(file);
  char *result = NULL;
  if (length && length < size) {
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
  int fd = _open_osfhandle((intptr_t)file, _O_RDONLY | _O_BINARY | _O_NOINHERIT);
  if (fd == -1) {
    CloseHandle(file);
    return NULL;
  }
  FILE *result = _fdopen(fd, "rb");
  if (!result) {
    _close(fd);
  }
  return result;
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
