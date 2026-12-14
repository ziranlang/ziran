#include "../files.h"
#include "host.h"
#include <aclapi.h>
#include <bcrypt.h>
#include <errno.h>
#include <fcntl.h>
#include <io.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static int failure(DWORD error) {
  switch (error) {
  case ERROR_FILE_NOT_FOUND:
  case ERROR_PATH_NOT_FOUND:
  case ERROR_INVALID_DRIVE:
    errno = ENOENT;
    break;
  case ERROR_FILE_EXISTS:
  case ERROR_ALREADY_EXISTS:
    errno = EEXIST;
    break;
  case ERROR_DIRECTORY:
    errno = ENOTDIR;
    break;
  case ERROR_DIR_NOT_EMPTY:
    errno = ENOTEMPTY;
    break;
  case ERROR_ACCESS_DENIED:
  case ERROR_SHARING_VIOLATION:
  case ERROR_LOCK_VIOLATION:
    errno = EACCES;
    break;
  case ERROR_INVALID_NAME:
  case ERROR_INVALID_PARAMETER:
    errno = EINVAL;
    break;
  case ERROR_NOT_SAME_DEVICE:
    errno = EXDEV;
    break;
  case ERROR_DISK_FULL:
    errno = ENOSPC;
    break;
  case ERROR_NOT_ENOUGH_MEMORY:
    errno = ENOMEM;
    break;
  default:
    errno = EIO;
  }
  return -1;
}

void host_normalize(char *path) {
  for (char *p = path; *p; p++) {
    if (*p == '\\') {
      *p = '/';
    }
  }
}

static int separator(char c) {
  return c == '/' || c == '\\';
}

size_t host_root_length(const char *path) {
  if (((path[0] >= 'A' && path[0] <= 'Z') || (path[0] >= 'a' && path[0] <= 'z')) &&
      path[1] == ':' && separator(path[2])) {
    return 3;
  }
  if (!separator(path[0])) {
    return 0;
  }
  if (!separator(path[1])) {
    return 1;
  }
  /* Keep both the server and share when walking up a UNC path. */
  size_t end = 2 + strcspn(path + 2, "/\\");
  if (path[end]) {
    end++;
    end += strcspn(path + end, "/\\");
  }
  return end + (path[end] != 0);
}

static WCHAR *wide_path(const char *path) {
  WCHAR *wide = zx_windows_path(path);
  if (!wide) {
    failure(GetLastError());
  }
  return wide;
}

static HANDLE open_path(const char *path, DWORD access, DWORD creation, DWORD flags) {
  WCHAR *wide = wide_path(path);
  if (!wide) {
    return INVALID_HANDLE_VALUE;
  }
  HANDLE file =
      CreateFileW(wide, access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                  NULL, creation, flags, NULL);
  DWORD error = GetLastError();
  free(wide);
  if (file == INVALID_HANDLE_VALUE) {
    failure(error);
  }
  return file;
}

char *host_realpath(const char *path) {
  HANDLE file = open_path(path, 0, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS);
  if (file == INVALID_HANDLE_VALUE) {
    return NULL;
  }
  char *result = zx_windows_handle_path(file);
  if (!result) {
    failure(GetLastError());
  }
  CloseHandle(file);
  return result;
}

char *host_find_program(const char *command) {
  WCHAR *wide = zx_windows_wide(command);
  if (!wide) {
    return NULL;
  }
  DWORD size = SearchPathW(NULL, wide, L".exe", 0, NULL, NULL);
  WCHAR *file = size ? malloc((size_t)size * sizeof *file) : NULL;
  DWORD n = file ? SearchPathW(NULL, wide, L".exe", size, file, NULL) : 0;
  char *path = n && n < size ? zx_windows_utf8(file) : NULL;
  free(file);
  free(wide);
  char *resolved = path ? host_realpath(path) : NULL;
  free(path);
  return resolved;
}

static char *user_directory(const WCHAR *name) {
  const WCHAR *value = _wgetenv(name);
  char *path = value && *value ? zx_windows_utf8(value) : NULL;
  if (!path || !host_absolute(path)) {
    free(path);
    errno = EINVAL;
    return NULL;
  }
  host_normalize(path);
  return path;
}

char *host_home(void) {
  return user_directory(L"USERPROFILE");
}

char *host_cache_home(void) {
  return user_directory(L"LOCALAPPDATA");
}

char *host_config_home(void) {
  return user_directory(L"APPDATA");
}

int host_stat(const char *path, int follow, HostFileInfo *info) {
  DWORD flags = FILE_FLAG_BACKUP_SEMANTICS;
  if (!follow) {
    flags |= FILE_FLAG_OPEN_REPARSE_POINT;
  }
  HANDLE file = open_path(path, FILE_READ_ATTRIBUTES, OPEN_EXISTING, flags);
  if (file == INVALID_HANDLE_VALUE) {
    return -1;
  }
  FILE_BASIC_INFO basic;
  FILE_STANDARD_INFO standard;
  if (!GetFileInformationByHandleEx(file, FileBasicInfo, &basic, sizeof basic) ||
      !GetFileInformationByHandleEx(file, FileStandardInfo, &standard,
                                    sizeof standard)) {
    DWORD error = GetLastError();
    CloseHandle(file);
    return failure(error);
  }
  info->kind = (basic.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ? HOST_LINK
               : standard.Directory                                  ? HOST_DIRECTORY
               : GetFileType(file) == FILE_TYPE_DISK                 ? HOST_FILE
                                                                     : HOST_OTHER;
  info->size = standard.EndOfFile.QuadPart;
  /* Windows records 100ns ticks since 1601. Use change time, not last write. */
  info->changed_ns =
      (int64_t)(((uint64_t)basic.ChangeTime.QuadPart - 116444736000000000ULL) * 100);
  CloseHandle(file);
  return 0;
}

static int identity(const char *path, BY_HANDLE_FILE_INFORMATION *info) {
  HANDLE file = open_path(path, 0, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS);
  if (file == INVALID_HANDLE_VALUE) {
    return -1;
  }
  BOOL ok = GetFileInformationByHandle(file, info);
  DWORD error = GetLastError();
  CloseHandle(file);
  return ok ? 0 : failure(error);
}

int host_same_file(const char *left, const char *right) {
  BY_HANDLE_FILE_INFORMATION a, b;
  if (identity(left, &a) || identity(right, &b)) {
    return errno == ENOENT ? 0 : -1;
  }
  return a.dwVolumeSerialNumber == b.dwVolumeSerialNumber &&
         a.nFileIndexHigh == b.nFileIndexHigh && a.nFileIndexLow == b.nFileIndexLow;
}

int host_same_mount(const char *left, const char *right) {
  BY_HANDLE_FILE_INFORMATION a, b;
  return !identity(left, &a) && !identity(right, &b) &&
         a.dwVolumeSerialNumber == b.dwVolumeSerialNumber;
}

static int can_open(const char *path, DWORD access) {
  HANDLE file = open_path(path, access, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS);
  if (file == INVALID_HANDLE_VALUE) {
    return 0;
  }
  CloseHandle(file);
  return 1;
}

int host_readable(const char *path) {
  return can_open(path, GENERIC_READ);
}

int host_writable_directory(const char *path) {
  return can_open(path, FILE_ADD_SUBDIRECTORY | FILE_TRAVERSE);
}

static FILE *stream(HANDLE file, int flags, const char *mode) {
  if (file == INVALID_HANDLE_VALUE) {
    return NULL;
  }
  int fd = _open_osfhandle((intptr_t)file, flags | _O_NOINHERIT);
  if (fd < 0) {
    CloseHandle(file);
    return NULL;
  }
  FILE *result = _fdopen(fd, mode);
  if (!result) {
    _close(fd);
  }
  return result;
}

FILE *host_fopen(const char *path, const char *mode) {
  WCHAR *wide = wide_path(path);
  if (!wide) {
    return NULL;
  }
  FILE *result = NULL;
  if (strchr(mode, 'x')) {
    HANDLE file = CreateFileW(wide, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
      failure(GetLastError());
    } else {
      result = stream(file, _O_WRONLY | _O_BINARY, "wb");
    }
  } else {
    WCHAR *format = zx_windows_wide(mode);
    if (format) {
      result = _wfopen(wide, format);
      free(format);
    }
  }
  free(wide);
  return result;
}

static int regular(HANDLE file) {
  BY_HANDLE_FILE_INFORMATION info;
  return GetFileType(file) == FILE_TYPE_DISK &&
         GetFileInformationByHandle(file, &info) &&
         !(info.dwFileAttributes &
           (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT));
}

const char *host_map_regular(const char *path, size_t *length) {
  HANDLE file =
      open_path(path, GENERIC_READ, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT);
  if (file == INVALID_HANDLE_VALUE) {
    return NULL;
  }
  LARGE_INTEGER size;
  if (!regular(file) || !GetFileSizeEx(file, &size) || size.QuadPart < 0 ||
      (uint64_t)size.QuadPart >= SIZE_MAX) {
    CloseHandle(file);
    errno = EINVAL;
    return NULL;
  }
  *length = (size_t)size.QuadPart;
  if (!*length) {
    CloseHandle(file);
    return "";
  }
  HANDLE mapping = CreateFileMappingW(file, NULL, PAGE_READONLY, 0, 0, NULL);
  const char *bytes =
      mapping ? MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, *length) : NULL;
  DWORD error = GetLastError();
  if (mapping) {
    CloseHandle(mapping);
  }
  CloseHandle(file);
  if (!bytes) {
    failure(error);
  }
  return bytes;
}

void host_unmap(const char *bytes, size_t length) {
  if (length) {
    UnmapViewOfFile(bytes);
  }
}

/* LockFileEx requires a regular file. Use the volume and directory identity
   so different spellings of one checkout contend without modifying it. */
static char *directory_lock_path(const char *directory) {
  BY_HANDLE_FILE_INFORMATION info;
  if (identity(directory, &info)) {
    return NULL;
  }
  if (!(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
    errno = ENOTDIR;
    return NULL;
  }
  char *cache = host_cache_home();
  if (!cache) {
    return NULL;
  }
  size_t size = strlen(cache) + 64;
  char *path = malloc(size);
  if (path) {
    int n = snprintf(path, size, "%s/ziran/locks", cache);
    if (host_mkdirs(path)) {
      free(path);
      path = NULL;
    } else {
      snprintf(path + n, size - n, "/%08lx-%08lx%08lx.lock", info.dwVolumeSerialNumber,
               info.nFileIndexHigh, info.nFileIndexLow);
    }
  }
  free(cache);
  return path;
}

struct HostLock {
  HANDLE file;
  OVERLAPPED range;
};

HostLock *host_lock(const char *path, int directory, int exclusive) {
  char *name = directory ? directory_lock_path(path) : NULL;
  if (directory && !name) {
    return NULL;
  }
  HostLock *lock = calloc(1, sizeof *lock);
  if (!lock) {
    free(name);
    return NULL;
  }
  WCHAR *wide = wide_path(directory ? name : path);
  free(name);
  if (!wide) {
    free(lock);
    return NULL;
  }
  lock->file = CreateFileW(wide, GENERIC_READ | GENERIC_WRITE,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS,
                           FILE_FLAG_OPEN_REPARSE_POINT, NULL);
  DWORD error = GetLastError();
  free(wide);
  if (lock->file == INVALID_HANDLE_VALUE) {
    failure(error);
    free(lock);
    return NULL;
  }
  if (!regular(lock->file) ||
      !LockFileEx(lock->file, exclusive ? LOCKFILE_EXCLUSIVE_LOCK : 0, 0, 1, 0,
                  &lock->range)) {
    failure(GetLastError());
    CloseHandle(lock->file);
    free(lock);
    return NULL;
  }
  return lock;
}

void host_unlock(HostLock *lock) {
  if (lock) {
    UnlockFileEx(lock->file, 0, 1, 0, &lock->range);
    CloseHandle(lock->file);
    free(lock);
  }
}

static TOKEN_USER *current_user(void) {
  HANDLE token;
  if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
    return NULL;
  }
  DWORD size = 0;
  GetTokenInformation(token, TokenUser, NULL, 0, &size);
  TOKEN_USER *user = size ? malloc(size) : NULL;
  if (user && !GetTokenInformation(token, TokenUser, user, size, &size)) {
    free(user);
    user = NULL;
  }
  CloseHandle(token);
  return user;
}

/* Reject reparse points and writable grants outside the owner and system
   administrators before using a native module cache. */
static int trusted_directory(PSID owner, PACL acl, PSID user) {
  if (!owner || !acl || !EqualSid(owner, user)) {
    return 0;
  }
  for (DWORD i = 0; i < acl->AceCount; i++) {
    ACCESS_ALLOWED_ACE *ace;
    if (!GetAce(acl, i, (void **)&ace)) {
      return 0;
    }
    if (ace->Header.AceFlags & INHERIT_ONLY_ACE ||
        ace->Header.AceType == ACCESS_DENIED_ACE_TYPE) {
      continue;
    }
    if (ace->Header.AceType != ACCESS_ALLOWED_ACE_TYPE) {
      return 0;
    }
    PSID sid = &ace->SidStart;
    if ((ace->Mask &
         (GENERIC_ALL | GENERIC_WRITE | FILE_ADD_FILE | FILE_ADD_SUBDIRECTORY |
          FILE_DELETE_CHILD | WRITE_DAC | WRITE_OWNER | DELETE)) &&
        !EqualSid(sid, owner) && !IsWellKnownSid(sid, WinLocalSystemSid) &&
        !IsWellKnownSid(sid, WinBuiltinAdministratorsSid)) {
      return 0;
    }
  }
  return 1;
}

int host_private_directory(const char *path) {
  HANDLE file = open_path(path, FILE_READ_ATTRIBUTES | READ_CONTROL, OPEN_EXISTING,
                          FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS);
  if (file == INVALID_HANDLE_VALUE) {
    return 0;
  }
  BY_HANDLE_FILE_INFORMATION info;
  PSECURITY_DESCRIPTOR descriptor = NULL;
  PSID owner;
  PACL acl;
  TOKEN_USER *user = current_user();
  int valid = user && GetFileInformationByHandle(file, &info) &&
              (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
              !(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
              GetSecurityInfo(file, SE_FILE_OBJECT,
                              OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
                              &owner, NULL, &acl, NULL, &descriptor) == ERROR_SUCCESS &&
              trusted_directory(owner, acl, user->User.Sid);
  LocalFree(descriptor);
  free(user);
  CloseHandle(file);
  return valid;
}

static BOOL private_directory(const WCHAR *path) {
  TOKEN_USER *user = current_user();
  if (!user) {
    return FALSE;
  }
  SECURITY_DESCRIPTOR descriptor;
  SECURITY_ATTRIBUTES attributes = {sizeof attributes, &descriptor, FALSE};
  BYTE storage[sizeof(ACL) + sizeof(ACCESS_ALLOWED_ACE) + SECURITY_MAX_SID_SIZE];
  PACL acl = (PACL)storage;
  BOOL ok =
      InitializeAcl(acl, sizeof storage, ACL_REVISION) &&
      AddAccessAllowedAceEx(acl, ACL_REVISION,
                            CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE, FILE_ALL_ACCESS,
                            user->User.Sid) &&
      InitializeSecurityDescriptor(&descriptor, SECURITY_DESCRIPTOR_REVISION) &&
      SetSecurityDescriptorOwner(&descriptor, user->User.Sid, FALSE) &&
      SetSecurityDescriptorDacl(&descriptor, TRUE, acl, FALSE) &&
      SetSecurityDescriptorControl(&descriptor, SE_DACL_PROTECTED, SE_DACL_PROTECTED) &&
      CreateDirectoryW(path, &attributes);
  DWORD error = GetLastError();
  free(user);
  SetLastError(error);
  return ok;
}

int host_mkdir(const char *path, int mode) {
  WCHAR *wide = wide_path(path);
  if (!wide) {
    return -1;
  }
  BOOL ok = mode & 0077 ? CreateDirectoryW(wide, NULL) : private_directory(wide);
  DWORD error = GetLastError();
  free(wide);
  return ok ? 0 : failure(error);
}

static int random_suffix(char *pattern) {
  size_t n = strlen(pattern);
  if (n < 6) {
    errno = EINVAL;
    return -1;
  }
  static const char alphabet[] = "abcdefghijklmnopqrstuvwxyz0123456789";
  unsigned char bytes[6];
  if (BCryptGenRandom(NULL, bytes, sizeof bytes, BCRYPT_USE_SYSTEM_PREFERRED_RNG)) {
    errno = EIO;
    return -1;
  }
  for (size_t i = 0; i < 6; i++) {
    pattern[n - 6 + i] = alphabet[bytes[i] % (sizeof alphabet - 1)];
  }
  return 0;
}

int host_temp_dir(char *pattern) {
  for (int i = 0; i < 128; i++) {
    if (random_suffix(pattern)) {
      return -1;
    }
    if (!host_mkdir(pattern, 0700)) {
      return 0;
    }
    if (errno != EEXIST) {
      break;
    }
  }
  return -1;
}

static FILE *create_temp(char *pattern, int anonymous) {
  for (int i = 0; i < 128; i++) {
    if (random_suffix(pattern)) {
      return NULL;
    }
    WCHAR *wide = wide_path(pattern);
    if (!wide) {
      return NULL;
    }
    DWORD flags = anonymous ? FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE
                            : FILE_ATTRIBUTE_NORMAL;
    HANDLE file = CreateFileW(wide, GENERIC_READ | GENERIC_WRITE, 0, NULL, CREATE_NEW,
                              flags, NULL);
    DWORD error = GetLastError();
    free(wide);
    if (file != INVALID_HANDLE_VALUE) {
      FILE *out = stream(file, _O_RDWR | _O_BINARY, "wb+");
      if (!out && !anonymous) {
        host_unlink(pattern);
      }
      return out;
    }
    if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS) {
      failure(error);
      return NULL;
    }
  }
  errno = EEXIST;
  return NULL;
}

FILE *host_temp_file(char *pattern) {
  return create_temp(pattern, 0);
}

FILE *host_tmpfile(void) {
  DWORD size = GetTempPathW(0, NULL);
  WCHAR *wide = size ? malloc((size_t)size * sizeof *wide) : NULL;
  DWORD n = wide ? GetTempPathW(size, wide) : 0;
  char *dir = n && n < size ? zx_windows_utf8(wide) : NULL;
  free(wide);
  if (!dir) {
    return NULL;
  }
  size_t length = strlen(dir) + sizeof "ziran-XXXXXX";
  char *path = malloc(length);
  FILE *file = NULL;
  if (path) {
    snprintf(path, length, "%sziran-XXXXXX", dir);
    file = create_temp(path, 1);
    free(path);
  }
  free(dir);
  return file;
}

char *host_executable_path(void) {
  size_t capacity = 32768 * 3 + 1;
  char *path = malloc(capacity);
  char *result =
      path && zx_windows_executable(path, capacity) ? host_realpath(path) : NULL;
  free(path);
  return result;
}

int host_mode(const char *path, int mode) {
  WCHAR *wide = wide_path(path);
  if (!wide) {
    return -1;
  }
  DWORD attributes = GetFileAttributesW(wide);
  BOOL ok =
      attributes != INVALID_FILE_ATTRIBUTES &&
      SetFileAttributesW(wide, mode & 0222 ? attributes & ~FILE_ATTRIBUTE_READONLY
                                           : attributes | FILE_ATTRIBUTE_READONLY);
  DWORD error = GetLastError();
  free(wide);
  return ok ? 0 : failure(error);
}

int host_executable(const char *path) {
  /* Windows checks execute access at launch, independent of file attributes. */
  return can_open(path, FILE_EXECUTE) ? 0 : -1;
}

int host_rename(const char *from, const char *to) {
  WCHAR *source = wide_path(from), *destination = wide_path(to);
  int result = -1;
  if (source && destination) {
    result = MoveFileExW(source, destination, MOVEFILE_REPLACE_EXISTING)
                 ? 0
                 : failure(GetLastError());
  }
  free(source);
  free(destination);
  return result;
}

int host_copy(const char *from, const char *to, int preserve_mode) {
  int same = host_same_file(from, to);
  if (same) {
    if (same > 0) {
      errno = EINVAL;
    }
    return -1;
  }
  WCHAR *source = wide_path(from), *destination = wide_path(to);
  int result = -1;
  if (source && destination) {
    if (CopyFileW(source, destination, FALSE)) {
      result = preserve_mode ? 0 : host_mode(to, 0644);
    } else {
      failure(GetLastError());
    }
  }
  free(source);
  free(destination);
  return result;
}

int host_unlink(const char *path) {
  WCHAR *wide = wide_path(path);
  if (!wide) {
    return -1;
  }
  DWORD attributes = GetFileAttributesW(wide);
  BOOL ok = FALSE;
  if (attributes != INVALID_FILE_ATTRIBUTES) {
    if ((attributes & FILE_ATTRIBUTE_DIRECTORY) &&
        (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
      ok = RemoveDirectoryW(wide);
    } else {
      ok = DeleteFileW(wide);
    }
  }
  DWORD error = GetLastError();
  free(wide);
  return ok ? 0 : failure(error);
}

int host_rmdir(const char *path) {
  WCHAR *wide = wide_path(path);
  if (!wide) {
    return -1;
  }
  BOOL ok = RemoveDirectoryW(wide);
  DWORD error = GetLastError();
  free(wide);
  return ok ? 0 : failure(error);
}

static int compare_name(const void *left, const void *right) {
  return strcmp(*(char *const *)left, *(char *const *)right);
}

int host_list(const char *path, char ***names) {
  size_t length = strlen(path);
  char *pattern = malloc(length + 3);
  if (!pattern) {
    return -1;
  }
  snprintf(pattern, length + 3, "%s%s*", path,
           length && separator(path[length - 1]) ? "" : "/");
  WCHAR *wide = wide_path(pattern);
  free(pattern);
  if (!wide) {
    return -1;
  }
  WIN32_FIND_DATAW data;
  HANDLE search = FindFirstFileW(wide, &data);
  DWORD error = GetLastError();
  free(wide);
  if (search == INVALID_HANDLE_VALUE) {
    if (error == ERROR_FILE_NOT_FOUND) {
      *names = NULL;
      return 0;
    }
    return failure(error);
  }
  size_t count = 0, capacity = 0;
  char **out = NULL;
  int failed = 0;
  do {
    if (!wcscmp(data.cFileName, L".") || !wcscmp(data.cFileName, L"..")) {
      continue;
    }
    if (count == capacity) {
      capacity = capacity ? capacity * 2 : 16;
      if (capacity > INT_MAX || capacity > SIZE_MAX / sizeof *out) {
        failed = EOVERFLOW;
        break;
      }
      char **next = realloc(out, capacity * sizeof *out);
      if (!next) {
        failed = ENOMEM;
        break;
      }
      out = next;
    }
    out[count] = zx_windows_utf8(data.cFileName);
    if (!out[count]) {
      failed = EILSEQ;
      break;
    }
    count++;
  } while (FindNextFileW(search, &data));
  error = GetLastError();
  FindClose(search);
  if (failed || error != ERROR_NO_MORE_FILES) {
    while (count) {
      free(out[--count]);
    }
    free(out);
    if (failed) {
      errno = failed;
      return -1;
    }
    return failure(error);
  }
  if (count > 1) {
    qsort(out, count, sizeof *out, compare_name);
  }
  *names = out;
  return (int)count;
}
