/* An engine that translates functions, without any that LLVM compiled ahead. */
#include <stdint.h>

typedef uint32_t (*Body)(void);
extern Body const zx_bodies[];
extern const uint32_t zx_body_count;
extern const uint8_t zx_frameless[];
extern const char zx_image_digest[];

typedef struct {
  uint32_t id;
  Body call;
} Leaf;

extern const Leaf zx_leaves[];
extern const uint32_t zx_leaf_count;
Body const zx_bodies[1] = {0};
const uint32_t zx_body_count = 0;
const uint8_t zx_frameless[1] = {0};
const Leaf zx_leaves[1] = {{0, 0}};
const uint32_t zx_leaf_count = 0;
const char zx_image_digest[1] = {0};
