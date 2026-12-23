#ifndef ZIRAN_BIDI_H
#define ZIRAN_BIDI_H
#include <stddef.h>
#include <stdint.h>

/* The Unicode Bidirectional Algorithm, UAX #9 revision 51. */
typedef enum {
  BIDI_L,
  BIDI_R,
  BIDI_AL,
  BIDI_EN,
  BIDI_ES,
  BIDI_ET,
  BIDI_AN,
  BIDI_CS,
  BIDI_NSM,
  BIDI_BN,
  BIDI_B,
  BIDI_S,
  BIDI_WS,
  BIDI_ON,
  BIDI_LRE,
  BIDI_LRO,
  BIDI_RLE,
  BIDI_RLO,
  BIDI_PDF,
  BIDI_LRI,
  BIDI_RLI,
  BIDI_FSI,
  BIDI_PDI
} BidiType;

enum { BIDI_AUTO = -1, BIDI_LTR, BIDI_RTL };

/* The level of a character that rule X9 removes. */
enum { BIDI_REMOVED = 255 };

typedef struct {
  uint32_t point;
  unsigned char type, level;
} BidiCharacter;

BidiType bidi_type(uint32_t point);
/* Whether letters connect across a cut between two characters, as Arabic ones do. */
int bidi_connects(uint32_t before, uint32_t after);
/* A mark that letters connect across. */
int bidi_transparent(uint32_t point);
/* The character that shows for a bracket or quotation mark from right to left. */
uint32_t bidi_mirrored(uint32_t point);
/* The direction of the first letter outside isolates, or BIDI_AUTO without one. */
int bidi_first_strong(const BidiCharacter *, size_t count);
/* Finds the levels of one paragraph from its types, and returns that of the paragraph.
 * DIRECTION is BIDI_AUTO to go by the first letter. */
int bidi_resolve(BidiCharacter *, size_t count, int direction);

#endif
