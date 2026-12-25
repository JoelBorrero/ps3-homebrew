/* The tunes' form (ticket 056; docs/capture.md, "Music"): IMA ADPCM, 4 bits a sample, 22,050 Hz, mono. A file is "MUSC", how
 * many samples there are (32 bits, little-endian, even), then the codes, two in a byte, the low half first. main.c plays them,
 * music.c makes them with the same step, and tests/host/capture_music_test.c tests it. */
#ifndef CAPTURE_ADPCM_H
#define CAPTURE_ADPCM_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define ADPCM_HEAD 8

typedef struct {
    const uint8_t *codes;
    uint32_t count, at;         /* samples, and the next one */
    int value, index;           /* the last sample, and the place in the table of steps; both 0 before the first one */
} Adpcm;

/* The size of the step that a code changes the sample by. */
static inline int adpcm_step(int index)
{
    static const int16_t steps[89] = {
        7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,    28,
        31,    34,    37,    41,    45,    50,    55,    60,    66,    73,    80,    88,    97,    107,   118,
        130,   143,   157,   173,   190,   209,   230,   253,   279,   307,   337,   371,   408,   449,   494,
        544,   598,   658,   724,   796,   876,   963,   1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,
        2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,
        9493,  10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
    return steps[index];
}

/* Takes one code, 0 to 15, and returns the sample. */
static inline int adpcm_decode(Adpcm *a, int code)
{
    static const int8_t change[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
    int step = adpcm_step(a->index), d = step >> 3;
    if (code & 4)
        d += step;
    if (code & 2)
        d += step >> 1;
    if (code & 1)
        d += step >> 2;
    int v = code & 8 ? a->value - d : a->value + d, i = a->index + change[code & 7];
    a->value = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
    a->index = i < 0 ? 0 : i > 88 ? 88 : i;
    return a->value;
}

/* Reads a tune's head. Returns whether the file is one, and whole. The codes stay where they are. */
static inline int adpcm_open(Adpcm *a, const uint8_t *file, size_t size)
{
    *a = (Adpcm){0};
    if (size < ADPCM_HEAD || memcmp(file, "MUSC", 4))
        return 0;
    a->codes = file + ADPCM_HEAD;
    a->count = file[4] | (uint32_t)file[5] << 8 | (uint32_t)file[6] << 16 | (uint32_t)file[7] << 24;
    return a->count && a->count % 2 == 0 && size == ADPCM_HEAD + (size_t)a->count / 2;
}

/* To the first sample. */
static inline void adpcm_rewind(Adpcm *a)
{
    a->at = 0;
    a->value = a->index = 0;
}

/* The next sample; after the last one comes the first again. */
static inline int adpcm_next(Adpcm *a)
{
    if (a->at == a->count)
        adpcm_rewind(a);
    int code = a->codes[a->at / 2] >> (a->at & 1) * 4 & 15;
    a->at++;
    return adpcm_decode(a, code);
}

#endif
