/* Binary16 conversion goes directly from the double precision ZX Number
 * through the shared IEEE-754 core, so it never rounds twice. */
#include "../../modules/bytes/ieee754.h"

static uint16_t encode_half(double number) {
  uint8_t bytes[2];
  ziran_pack_float(bytes, number, 2);
  return (uint16_t)(bytes[0] | bytes[1] << 8);
}

static double decode_half(uint16_t bits) {
  const uint8_t bytes[2] = {(uint8_t)bits, (uint8_t)(bits >> 8)};
  return ziran_unpack_float(bytes, 2);
}
