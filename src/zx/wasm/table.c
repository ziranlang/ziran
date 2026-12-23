/* The first object of an engine that is cut to its program (tools/web/parts.ts). The
   first function whose address is taken gets the first place in the function table. As
   nothing calls this one, a number that is the beginning of the table can only come
   from position-independent code, which adds the place of a function to it. */
__attribute__((used)) void *zx_table_first(void) {
  return (void *)zx_table_first;
}
