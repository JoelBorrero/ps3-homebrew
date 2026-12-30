/* The sounds by the names that upstream's files use (ticket 060). Upstream's own audio.h is not here: its sounds are not ours. */
#ifndef HYDRA_AUDIO_H
#define HYDRA_AUDIO_H

/* The first three have one for each head. */
typedef enum {
    SFX_GULP_MIN,
    SFX_AAH_MIN = 4,
    SFX_EWW_MIN = 8,
    SFX_SLIDE_WHISTLE_DOWN = 12,
    SFX_SLIDE_WHISTLE_UP,
    SFX_OW,
    SFX_ROLL,
    SFX_WIN,
    SFX_TICK,
} audio_sfx_t;

void audio_sfx_play(int sound);

#endif
