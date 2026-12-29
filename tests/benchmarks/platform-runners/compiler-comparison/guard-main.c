#include <stdio.h>
extern volatile unsigned values[2];
unsigned bump(void) { return ++values[0]; }
int main(void) {
  unsigned total = 0;
  for(unsigned i=0;i<3000000;i++) total += bump();
  printf("%u %u\n", total, values[0]);
  return values[0] != 3000007;
}
