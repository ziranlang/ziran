#ifndef DATA_H
#define DATA_H

#include <stddef.h>

typedef struct DataStore DataStore;
typedef struct { const char *key; int value; } DataValue;
typedef struct DataOps {
    DataStore *(*open)(const char *, const char *);
    int (*get)(DataStore *, const char *, const char *, int *);
    int (*put)(DataStore *, const char *, const DataValue *, size_t);
    void (*close)(DataStore *);
} DataOps;

extern const DataOps data_posix;

DataStore *data_open(const char *root, const char *app_id);
int data_get(DataStore *, const char *instance, const char *key, int *value);
int data_put(DataStore *, const char *instance, const DataValue *, size_t count);
void data_close(DataStore *);

#endif
