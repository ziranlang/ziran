#ifndef ZIRAN_PYTHON_PARSER_H
#define ZIRAN_PYTHON_PARSER_H
#include "../source.h"
int python_operator_guard(const char *name, size_t length, int compare);
#ifdef __linux__
void python_parser_finish(Arena *);
void python_parser_wait(Arena *);
#endif
typedef struct PythonScript {
  Source source;
  const char *compiler_root;
  char *inputs;
  size_t length;
} PythonScript;

int python_script_inputs(Frontend *, PythonScript *);
CompilerImage python_read_script(PythonScript *);
void python_write_script(PythonScript *, CompilerImage);
Node *python_parse(const char *compiler_root, Source *source, int entry);
#endif
