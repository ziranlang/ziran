#include <raylib.h>

double sample(double step) {
  Color start = GetColor(0x153967ff), end = GetColor(0x64efbaff);
  return (unsigned int)ColorToInt(ColorLerp(start, end, step / 8.0));
}
