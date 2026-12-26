#include <stdio.h>
#include <time.h>

int main(void) {
  long long s;
  while (scanf("%lld", &s) == 1) {
    time_t t = s;
    struct tm *d = gmtime(&t);
    char date[32];
    if (!d || !strftime(date, sizeof date, "%Y%m%d %j %G%V%u", d)) {
      return 1;
    }
    puts(date);
  }
  return ferror(stdin);
}
