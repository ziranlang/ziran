#include "../../../modules/graphics/shader.h"
#include <stdio.h>

int main(int argc, char **argv) {
  char error[256];
  if (argc != 4) {
    return 2;
  }
  int valid = zs_validate(argv[1], argv[3], argv[2], "main", error, sizeof error);
  if (valid == (error[0] != 0)) {
    return 3;
  }
  puts(valid ? "accept" : "reject");
  return 0;
}
