#include "../../../src/ui/text_input.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Exercise Ziran's native editor, never the host browser's HTML implementation. */
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    TextInput input = {0};
    int pass = 0;
    if (!strcmp(argv[1], "maxlength-utf16")) {
        text_input_sync(&input, "a");
        text_input_select(&input, 1, 0);
        text_input_replace(&input, "😀b", 3);
        pass = !strcmp(input.value, "a😀");
    } else if (!strcmp(argv[1], "maxlength-replacement")) {
        text_input_sync(&input, "a😀z");
        text_input_select(&input, 1, 0);
        text_input_select(&input, 5, 1);
        text_input_replace(&input, "花x", 3);
        pass = !strcmp(input.value, "a花z");
    } else if (!strcmp(argv[1], "selection-replacement")) {
        text_input_sync(&input, "a花z");
        text_input_select(&input, 1, 0);
        text_input_select(&input, 4, 1);
        text_input_replace(&input, "x", SIZE_MAX);
        pass = !strcmp(input.value, "axz");
    } else if (!strcmp(argv[1], "selection-backward")) {
        text_input_sync(&input, "abc");
        text_input_select(&input, 3, 0);
        text_input_select(&input, 1, 1);
        text_input_replace(&input, "x", SIZE_MAX);
        pass = !strcmp(input.value, "ax");
    } else return 2;
    text_input_dispose(&input);
    puts(pass ? "true" : "false");
    return 0;
}
