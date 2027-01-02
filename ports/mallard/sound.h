/* Tunes and sounds (ticket 063, from ports/hydra/main.c), without the game. A sound is its number in the list that sound_open got. */
#ifndef MALLARD_SOUND_H
#define MALLARD_SOUND_H

#include <stdbool.h>
#include <stdint.h>

#define SOUND_RATE 22050        /* of the files */
#define SOUND_NONE (-1)

typedef struct {
    const char *name;           /* romfs:/audio/<name>.wav */
    uint8_t volume;             /* of 256 */
} sound_file_t;

extern bool sound_quiet;        /* MUSIC OFF: a tune counts, and nothing of it is heard */

/* Reads n files and opens the device. Without one the game goes on. MUSIC OFF is kept as the file <quiet_file>. */
void sound_open(const sound_file_t *files, int n, const char *quiet_file);
void sound_close(void);

void sound_play(int sound);
/* A tune from its beginning; one that already plays and goes round goes on. SOUND_NONE: silence. */
void sound_tune(int tune, bool round);
void sound_last_time(void);     /* the tune does not start again at its end */
void sound_stop(bool on);       /* holds the tune in a pause. The sounds go on */
void sound_turn_music(void);    /* MUSIC ON, MUSIC OFF. When that cannot be written it is forgotten after the game */

#endif
