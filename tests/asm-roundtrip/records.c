#include "records.h"

Pair transform(Pair point, unsigned seed) {
  float old = point.x;
  point.x = point.y * 1.5f - seed;
  point.y = old + seed * 0.25f;
  return point;
}

Packet adjust(Packet packet, Pair point) {
  packet.weight = packet.weight + point.x - 2.0f * point.y;
  packet.count = packet.count * 3 + packet.tag;
  packet.tag ^= 0xa5;
  return packet;
}

Packed merge(Packed bytes, Packet other) {
  bytes.tag += other.tag;
  bytes.weight += other.weight * 0.25f;
  bytes.count += other.count;
  return bytes;
}
