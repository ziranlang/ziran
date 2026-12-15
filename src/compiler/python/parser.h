#ifndef ZIRAN_PYTHON_PARSER_H
#define ZIRAN_PYTHON_PARSER_H
#include "../source.h"
#ifdef __linux__
void python_parser_finish(Arena *);
void python_parser_wait(Arena *);
#endif
CompilerImage python_read_script(Source *);
void python_write_script(Source *, CompilerImage);
Node *python_parse(Source *source, int entry);
#endif
