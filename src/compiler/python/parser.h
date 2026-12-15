#ifndef ZIRAN_PYTHON_PARSER_H
#define ZIRAN_PYTHON_PARSER_H
#include "../source.h"
CompilerImage python_read_script(Source *);
void python_write_script(Source *, CompilerImage);
Node *python_parse(Source *source, int entry);
#endif
