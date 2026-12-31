#ifndef RECORDS_H
#define RECORDS_H

typedef struct {
  float x, y;
} Pair;

typedef struct {
  unsigned char tag, guard;
  unsigned short count;
  float weight;
} Packet;

typedef struct __attribute__((packed)) {
  unsigned char tag;
  float weight;
  unsigned short count;
} Packed;

Packed merge(Packed bytes, Packet other);
Pair transform(Pair point, unsigned seed);
Packet adjust(Packet packet, Pair point);
#endif
