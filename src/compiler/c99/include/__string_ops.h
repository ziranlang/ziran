/* Instantiate once per character width. The C locale collates in code order. */
static inline __unit *__str(cpy)(__unit *dst, const __unit *src) {
  size_t n = 0;
  do {
    dst[n] = src[n];
  } while (src[n++]);
  return dst;
}

static inline __unit *__str(ncpy)(__unit *dst, const __unit *src, size_t n) {
  size_t i = 0;
  while (i < n && src[i]) {
    dst[i] = src[i];
    i++;
  }
  while (i < n) {
    dst[i++] = 0;
  }
  return dst;
}

static inline __unit *__str(cat)(__unit *dst, const __unit *src) {
  __str(cpy)(dst + __str(len)(dst), src);
  return dst;
}

static inline __unit *__str(ncat)(__unit *dst, const __unit *src, size_t n) {
  __unit *end = dst + __str(len)(dst);
  while (n && *src) {
    *end++ = *src++;
    n--;
  }
  *end = 0;
  return dst;
}

static inline int __str(coll)(const __unit *a, const __unit *b) {
  return __str(cmp)(a, b);
}

static inline size_t __str(xfrm)(__unit *dst, const __unit *src, size_t n) {
  size_t len = __str(len)(src);
  if (n) {
    __str(ncpy)(dst, src, n <= len ? n : len + 1);
  }
  return len;
}

static inline size_t __str(spn)(const __unit *s, const __unit *set) {
  size_t i = 0;
  while (s[i] && __str(chr)(set, s[i])) {
    i++;
  }
  return i;
}

static inline size_t __str(cspn)(const __unit *s, const __unit *set) {
  size_t i = 0;
  while (s[i] && !__str(chr)(set, s[i])) {
    i++;
  }
  return i;
}

static inline __unit *__str(pbrk)(const __unit *s, const __unit *set) {
  s += __str(cspn)(s, set);
  return *s ? (__unit *)s : NULL;
}

static inline __unit *__str(rchr)(const __unit *s, __search value) {
  const __unit *last = NULL;
  do {
    if (*s == (__unit)value) {
      last = s;
    }
  } while (*s++);
  return (__unit *)last;
}

static inline __unit *__str(str)(const __unit *s, const __unit *needle) {
  size_t n = __str(len)(needle);
  if (!n) {
    return (__unit *)s;
  }
  while (*s) {
    if (!__str(ncmp)(s, needle, n)) {
      return (__unit *)s;
    }
    s++;
  }
  return NULL;
}

static inline __unit *__str(_split)(__unit *s, const __unit *sep, __unit **state) {
  if (!s) {
    s = *state;
  }
  if (!s) {
    return NULL;
  }
  s += __str(spn)(s, sep);
  if (!*s) {
    *state = NULL;
    return NULL;
  }
  __unit *end = s + __str(cspn)(s, sep);
  if (*end) {
    *end = 0;
    *state = end + 1;
  } else {
    *state = NULL;
  }
  return s;
}

#undef __search
#undef __str
#undef __unit
