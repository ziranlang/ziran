#ifndef ZX2C_EMIT_H
#define ZX2C_EMIT_H
#include "../zx/encode.h"

/* compiled marks the functions to emit as C; NULL compiles every function. */
void compiler_emit_native(FILE *, const ZxProgram *, int functions_only,
                          const unsigned char *compiled, CompilerImage image,
                          const char *digest);
void compiler_emit_group(FILE *, const ZxProgram *, uint32_t first, uint32_t end,
                         const signed char *heat);
#ifdef __linux__
signed char *compiler_aot_profile(const ZxProgram *, const char *digest,
                                  char profile_digest[65]);
#endif
unsigned char *compiler_native_selection(const ZxProgram *, const char *digest);
void compiler_emit_native_counts(FILE *, const ZxProgram *, const char *digest);

void zx2c_emit_host(FILE *, const ZxProgram *, unsigned features, CompilerImage image);
CompilerImage zx_read_stream(FILE *, const char *format);
FILE *zx_open_output(const char *input, const char *output);
void zx_finish_output(FILE *);
void zx2c_write(const ZxProgram *, FILE *source, int functions_only,
                CompilerImage image);

enum {
  COMPILER_UI_IMAGES = 1,
  COMPILER_UI_AVIF = 2,
  COMPILER_UI_SVG = 4,
  COMPILER_UI_3D = 8
};

int compiler_uses_native(const ZxProgram *, const char *);
unsigned compiler_ui_features(const ZxProgram *);
#endif
