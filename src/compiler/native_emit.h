#ifndef ZIRAN_NATIVE_EMIT_H
#define ZIRAN_NATIVE_EMIT_H
#include "../zx/encode.h"

void compiler_llvm_body(FILE *, const ZxFunction *, uint32_t id);

/* A bounded, owned guest snapshot. Function ordinals are local to this group;
 * runtime_ids and instruction operands retain the verified program identities.
 */
typedef struct {
  uint32_t module, slot, function;
} CompilerNativeBinding;

void compiler_llvm_guest(FILE *, const ZxFunction *, const uint32_t *runtime_ids,
                         uint32_t count, const CompilerNativeBinding *,
                         uint32_t binding_count, uint32_t context_size);
void compiler_llvm(FILE *, const ZxProgram *, CompilerImage, int functions_only,
                   const char *app_root, const signed char *heat, const char *profile);
#ifdef __linux__
signed char *compiler_aot_profile(const ZxProgram *, const char *digest,
                                  char profile_digest[65]);
#endif
unsigned char *compiler_native_selection(const ZxProgram *, const char *digest);
CompilerImage zx_read_stream(FILE *, const char *format);
FILE *zx_open_output(const char *input, const char *output);
void zx_finish_output(FILE *);

enum {
  COMPILER_UI_IMAGES = 1,
  COMPILER_UI_AVIF = 2,
  COMPILER_UI_SVG = 4,
  COMPILER_UI_3D = 8
};

int compiler_uses_native(const ZxProgram *, const char *);
unsigned compiler_ui_features(const ZxProgram *);
#endif
