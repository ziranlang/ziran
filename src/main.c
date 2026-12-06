#include <stdio.h>

#include "bundle.h"

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "usage: %s file.tao\n", argv[0]);
        return 1;
    }
    return bundle_run(argv[1]);
}
