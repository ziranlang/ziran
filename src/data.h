#ifndef DATA_H
#define DATA_H

#include <stddef.h>

typedef struct DataStore DataStore;

enum { STATE_INT = 0, STATE_STR = 1 };

typedef struct {
  const char *key;
  int kind;
  int value;
  const char *text;
} DataValue;

DataStore *data_open(const char *root, const char *app_id);
int data_get(DataStore *, const char *instance, const char *key, DataValue *value);
int data_put(DataStore *, const char *instance, const DataValue *, size_t count);
void data_close(DataStore *);

#endif
