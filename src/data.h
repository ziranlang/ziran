#ifndef DATA_H
#define DATA_H

#include <stddef.h>

typedef struct DataStore DataStore;
typedef struct {
    const char *key;
    int kind;        /* STATE_INT or STATE_STR, from bundle_format.h */
    int value;
    const char *text;
} DataValue;
typedef struct DataOps {
    DataStore *(*open)(const char *, const char *);
    int (*get)(DataStore *, const char *, const char *, DataValue *);
    int (*put)(DataStore *, const char *, const DataValue *, size_t);
    void (*close)(DataStore *);
} DataOps;

extern const DataOps data_posix;

DataStore *data_open(const char *root, const char *app_id);
int data_get(DataStore *, const char *instance, const char *key, DataValue *value);
int data_put(DataStore *, const char *instance, const DataValue *, size_t count);
void data_close(DataStore *);

#endif
