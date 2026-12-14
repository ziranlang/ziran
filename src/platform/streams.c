#include "streams.h"
#include "files.h"
#include <errno.h>
#include <stdlib.h>

FILE *host_stream_input(const void *bytes, size_t length) {
  FILE *file = host_tmpfile();
  if (!file) {
    return NULL;
  }
  if ((length && fwrite(bytes, 1, length, file) != length) || fflush(file) ||
      fseek(file, 0, SEEK_SET)) {
    int error = errno;
    fclose(file);
    errno = error;
    return NULL;
  }
  return file;
}

int host_stream_finish(FILE *file, char **bytes, size_t *length) {
  char *data = NULL;
  size_t size = 0, capacity = 0;
  int error = 0;
  if (ferror(file) || fflush(file) || fseek(file, 0, SEEK_SET)) {
    error = errno ? errno : EIO;
  }
  while (!error) {
    if (capacity - size < 4096) {
      if (capacity > (size_t)-1 / 2 - 4096) {
        error = EOVERFLOW;
        break;
      }
      size_t next = capacity ? capacity * 2 : 4096;
      char *grown = realloc(data, next);
      if (!grown) {
        error = ENOMEM;
        break;
      }
      data = grown;
      capacity = next;
    }
    size_t n = fread(data + size, 1, capacity - size - 1, file);
    size += n;
    if (ferror(file)) {
      error = errno ? errno : EIO;
      break;
    }
    if (feof(file)) {
      break;
    }
  }
  if (fclose(file) && !error) {
    error = errno ? errno : EIO;
  }
  if (error) {
    free(data);
    errno = error;
    return -1;
  }
  data[size] = 0;
  *bytes = data;
  *length = size;
  return 0;
}
