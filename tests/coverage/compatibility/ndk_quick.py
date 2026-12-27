"""Observe quick-exit handlers and _exit through the process status and exact stdout."""

SUITES = ()
LIBRARIES = {}


def groups():
    return {
        'at_quick_exit': ['register repeated handlers and run them in reverse order'],
        'quick_exit': ['dispatch the quick stack without the normal exit handler'],
        '_exit': ['override status and skip older handlers and pending stdout'],
    }


def program():
    # Write the markers directly to the descriptor. Normal stream flushing
    # would leak the buffered string and invalidate the observation.
    return r'''#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
static char buffer[128];
static void mark(char byte) {
  if (write(STDOUT_FILENO, &byte, 1) != 1) _Exit(80);
}
static void forbidden(void) { mark('!'); }
static void first(void) { mark('A'); }
static void second(void) { mark('B'); }
static void stop(void) {
  mark('.');
  _exit(0);
}
int main(void) {
  if (setvbuf(stdout, buffer, _IOFBF, sizeof buffer) || fputs("pending", stdout) < 0) return 81;
  if (atexit(forbidden) || at_quick_exit(forbidden) || at_quick_exit(stop) ||
      at_quick_exit(first) || at_quick_exit(second) || at_quick_exit(second)) return 82;
  mark('>');
  quick_exit(83);
  return 84;
}
'''


def parse(text):
    # The launcher also requires a zero status from every process.
    if text != '>BBA.':
        raise ValueError(f'Unexpected quick exit order or output: {text!r}')
    return {name: [1] for name in groups()}
