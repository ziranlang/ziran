__attribute__((import_module("env"), import_name("putchar"))) extern int putchar(int c);

void hello(void) {
  const char *text = "Hello, world!\n";
  for (unsigned i = 0; text[i]; i++) {
    putchar((unsigned char)text[i]);
  }
}
