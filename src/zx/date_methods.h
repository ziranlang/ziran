/* The native receiver and the checker share the Date method signatures. */
typedef struct {
  const char *name;
  int required, arity, result;
} DateMethod;

#define DATE_PART(name, arity)                                                         \
  {"get" name, 0, 0, ZX_NUMBER}, {"getUTC" name, 0, 0, ZX_NUMBER},                     \
      {"set" name, 1, arity, ZX_NUMBER}, {                                             \
    "setUTC" name, 1, arity, ZX_NUMBER                                                 \
  }
static const DateMethod date_methods[] = {DATE_PART("FullYear", 3),
                                          DATE_PART("Month", 2),
                                          DATE_PART("Date", 1),
                                          DATE_PART("Hours", 4),
                                          DATE_PART("Minutes", 3),
                                          DATE_PART("Seconds", 2),
                                          DATE_PART("Milliseconds", 1),
                                          {"getDay", 0, 0, ZX_NUMBER},
                                          {"getUTCDay", 0, 0, ZX_NUMBER},
                                          {"getTime", 0, 0, ZX_NUMBER},
                                          {"setTime", 1, 1, ZX_NUMBER},
                                          {"getTimezoneOffset", 0, 0, ZX_NUMBER},
                                          {"valueOf", 0, 0, ZX_NUMBER},
                                          {"toString", 0, 0, ZX_STRING},
                                          {"toDateString", 0, 0, ZX_STRING},
                                          {"toTimeString", 0, 0, ZX_STRING},
                                          {"toJSON", 0, 1, ZX_STRING},
                                          {"toTemporalInstant", 0, 0, ZX_OBJECT},
                                          {"toISOString", 0, 0, ZX_STRING},
                                          {"toUTCString", 0, 0, ZX_STRING},
                                          {"toLocaleDateString", 0, 2, ZX_STRING},
                                          {"toLocaleTimeString", 0, 2, ZX_STRING},
                                          {"toLocaleString", 0, 2, ZX_STRING}};
#undef DATE_PART
