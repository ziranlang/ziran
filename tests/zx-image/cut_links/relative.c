/* Compiled position-independent, as some libraries are: the address of a function is
   its place in the table, added to where that begins. The finished code still does the
   addition, as in OpenSSL's EVP_MD_fetch, unless it moves into a caller. */
typedef int (*Function)(int);

int all(Function a, Function b, Function c, int x);

static int plus(int x) {
  return x + 1000;
}

static int minus(int x) {
  return x - 1;
}

static int negative(int x) {
  return -x;
}

__attribute__((export_name("relative"))) int relative(int x) {
  return all(plus, minus, negative, x);
}
