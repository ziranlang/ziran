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

Pair transform(Pair point, unsigned seed);
Packet adjust(Packet packet, Pair point);
#endif
