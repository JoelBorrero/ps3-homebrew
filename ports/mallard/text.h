/* Letters (ticket 063, from ports/hydra/main.c), without the game: engine/src/font8x8.c with a dark edge, in two sizes, and the large one
 * twice as large. */
#ifndef MALLARD_TEXT_H
#define MALLARD_TEXT_H

/* 0 to 3 are the players' colours. */
enum { GOLD = 3, WHITE = 4, INKS };

void text_open(void);
int text_width(int big, const char *s);
void text(int x, int y, int big, int ink, const char *s);
void centred(int middle, int y, int big, int ink, const char *s);
void huge(int middle, int y, int ink, const char *s);

#endif
