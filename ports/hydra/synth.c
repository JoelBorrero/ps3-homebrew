/* Makes the game's two tunes and its sounds (ticket 060), written for this project: the round's tune and the menus' from score.h, the
 * sounds from the few lines at the end. It runs on the machine that builds: make-files.sh. It works with whole numbers only, so
 * that every machine makes the same bytes.
 *   synth <folder>: writes <name>.wav, 22,050 Hz, mono, 16 bits, little-endian */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "score.h"

#define LONGEST (SCORE_RATE * 90)
#define HZ 194783u              /* what a wave of 1 Hz moves in a sample: 2^32 / 22050 */

static int32_t mix[LONGEST];
static uint32_t dice = 60;
static const char *folder;

/* The sine of p, where 2^32 is a whole turn, times 32767: Bhaskara's fraction, 16 u / (5 - 4 u) with u = x (1 - x) for half a turn x. */
static int32_t sine(uint32_t p)
{
    const int64_t half = 65536, x = (p >> 1 & 0x3fffffff) >> 14, u = x * (half - x);
    const int32_t v = (int32_t)(16 * u * 32767 / (5 * half * half - 4 * u));
    return p >> 31 ? -v : v;
}

static int32_t noise(void)
{
    dice = dice * 1664525u + 1013904223u;
    return (int32_t)(dice >> 16) - 32768;
}

/* What a wave of this pitch moves in a sample. The table is for 60 to 71, in 1000. */
static uint32_t speed_of(int pitch)
{
    static const uint32_t octave[12] = {50960, 53990, 57201, 60602, 64206, 68024, 72068, 76354, 80894, 85704, 90800, 96200};
    const uint64_t v = (uint64_t)octave[pitch % 12] * 1000;
    const int up = pitch / 12 - 5;
    return (uint32_t)(up >= 0 ? v << up : v >> -up);
}

/* An instrument: its overtones in percent. */
typedef struct { int overtones, percent[9]; } Voice;
static const Voice reed = {9, {100, 12, 55, 6, 30, 3, 14, 0, 6}}, bell = {6, {100, 0, 0, 34, 0, 9}}, chime = {6, {100, 20, 40, 34, 0, 9}},
                   bass = {5, {100, 50, 22, 10, 4}}, soft_chord = {4, {100, 30, 12, 6}}, whistle = {3, {100, 20, 8}};

static int64_t wave(const Voice *v, uint32_t phase)
{
    int64_t s = 0;
    for (int k = 0; k < v->overtones; k++)
        if (v->percent[k])
            s += (int64_t)sine(phase * (uint32_t)(k + 1)) * v->percent[k] / 100;
    return s;
}

/* A tone of n samples from sample `at` on: its loudness of 256, how fast it fades, the samples until it is at its loudest. */
static void tone(uint32_t at, uint32_t n, int pitch, const Voice *voice, int level, int decay, int attack, int tremble)
{
    const uint32_t speed = speed_of(pitch);
    uint32_t phase = 0;
    int64_t loud = 1 << 20;
    for (uint32_t i = 0; i < n && at + i < LONGEST; i++) {
        if (i % 32 == 0)
            loud -= loud * decay / 65536;
        int64_t s = wave(voice, phase) * level / 256 * (loud >> 8) / 4096;
        if (i < (uint32_t)attack)
            s = s * i / attack;
        if (n - i < 200)
            s = s * (n - i) / 200;
        mix[at + i] += (int32_t)s;
        phase += speed;
        if (tremble && i > 4000)
            phase += (uint32_t)(int32_t)((int64_t)speed * sine(i * 1071000u) / 32768 / 160);
    }
}

typedef enum { KICK, SNARE, HAT } Drum;

static void drum(uint32_t at, Drum kind, int level)
{
    static const uint32_t length[3] = {3600, 3000, 1100};
    static const int fade[3] = {28, 20, 7};
    uint32_t phase = 0;
    int32_t last = 0, loud = 65536;
    for (uint32_t i = 0, n = length[kind]; i < n && at + i < LONGEST; i++) {
        const int32_t r = noise();
        int32_t s;
        if (kind == KICK) {
            phase += (48 + 110u * 500 / (500 + i)) * HZ;
            s = sine(phase);
        } else if (kind == SNARE) {
            last += (r - last) / 2;
            s = last / 2 + sine(phase) / 5;
            phase += 200 * HZ;
        } else {
            s = (r - last) / 2;
            last = r;
        }
        if (i % 32 == 0)
            loud -= loud / fade[kind];
        s = (int32_t)((int64_t)s * loud / 65536) * level / 256;
        if (n - i < 100)
            s = s * (int32_t)(n - i) / 100;
        mix[at + i] += s;
    }
}

/* A whistle from one height to another, in Hz, that wobbles by so many Hz. */
static void glide(uint32_t at, uint32_t n, int from, int to, int level, int wobble)
{
    uint32_t phase = 0;
    for (uint32_t i = 0; i < n; i++) {
        int hz = from + (int)((int64_t)(to - from) * i / n);
        hz += (int)((int64_t)wobble * sine(i * 1600000u) / 32768);
        int64_t s = wave(&whistle, phase) * level / 256;
        if (i < 150)
            s = s * i / 150;
        if (n - i < 900)
            s = s * (n - i) / 900;
        mix[at + i] += (int32_t)s;
        phase += (uint32_t)hz * HZ;
    }
}

static void put(FILE *f, uint32_t v, int bytes)
{
    for (int i = 0; i < bytes; i++)
        fputc((int)(v >> 8 * i & 255), f);
}

/* Writes the first n samples of the mix with this peak, and empties it. Of what is louder than `knee` before that, a fifth counts. */
static void write_wav(const char *name, uint32_t n, int32_t peak, int32_t knee)
{
    int32_t top = 1;
    for (uint32_t i = 0; i < n; i++) {
        int32_t a = abs(mix[i]);
        if (knee && a > knee)
            a = knee + (a - knee) / 5;
        mix[i] = mix[i] < 0 ? -a : a;
        top = a > top ? a : top;
    }
    char path[1000];
    snprintf(path, sizeof path, "%s/%s.wav", folder, name);
    FILE *f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "synth: cannot write %s\n", path);
        exit(1);
    }
    const uint32_t size = 2 * n;
    fputs("RIFF", f), put(f, 36 + size, 4), fputs("WAVEfmt ", f), put(f, 16, 4), put(f, 1, 2), put(f, 1, 2);
    put(f, SCORE_RATE, 4), put(f, 2 * SCORE_RATE, 4), put(f, 2, 2), put(f, 16, 2), fputs("data", f), put(f, size, 4);
    for (uint32_t i = 0; i < n; i++)
        put(f, (uint32_t)(int32_t)((int64_t)mix[i] * peak / top), 2);
    if (fclose(f)) {
        fprintf(stderr, "synth: cannot write %s\n", path);
        exit(1);
    }
    memset(mix, 0, sizeof mix);
}

/* The first sample of a half beat, counted from beat `from`. The second half of a beat comes a little late: that swings. */
static uint32_t sample_of(int half, int from)
{
    uint32_t s = 0;
    for (int b = from; b < half / 2; b++)
        s += beat_samples(b);
    return s + (half & 1 ? beat_samples(half / 2) * 27 / 50 : 0);
}

/* What goes with beat b: bass, chords and drums. */
static void accompany(int b, int from, bool menu)
{
    static const int third[3] = {3, 4, 4}, fifth[3] = {7, 7, 10};
    const Chord *c = &chords[b / 2];
    const uint32_t a = sample_of(2 * b, from), half = sample_of(2 * b + 1, from), n = beat_samples(b);
    const int s = b - LEAD_IN;
    const bool fast = s >= CALM + RUSH, rush = s >= CALM && !fast;
    int low = c->root - 12 + (b & 1 ? 7 : 0);
    if (low < 31)
        low += 12;
    tone(a, n * 3 / 4, low, &bass, 80, 130, 60, 0);
    if (fast && b % 2)
        tone(half, n / 3, c->root - (c->root > 45 ? 12 : 0), &bass, 60, 200, 60, 0);
    const int chord[3] = {c->root + 12, c->root + 12 + third[c->kind], c->root + 12 + fifth[c->kind]};
    for (int k = 0; k < 3; k++) {
        tone(half, n * 2 / 5, chord[k], &soft_chord, menu ? 13 : 17, 170, 120, 0);
        if (fast && !(b & 1))
            tone(a, n / 4, chord[k], &soft_chord, 11, 240, 120, 0);
    }
    if (menu) {
        drum(half, HAT, 12);
    } else if (rush) {
        const int hits = s - CALM < 4 ? 2 : 4;
        drum(a, KICK, 90);
        for (int k = 0; k < hits; k++)
            drum(a + n * (uint32_t)k / (uint32_t)hits, SNARE, 26 + 8 * (s - CALM));
    } else if (fast) {
        drum(a, b & 1 ? SNARE : KICK, b & 1 ? 70 : 110);
        drum(a, HAT, 22);
        drum(half, HAT, 34);
        if (b % 8 == 7)
            drum(half, SNARE, 45);
    } else {
        if (!(b & 1))
            drum(a, KICK, 60);
        drum(half, HAT, 24);
        if (b & 1)
            drum(a, HAT, 34);
    }
}

/* The beats from `from` to before `to`. The menus' has no drums but a soft one, and no bells on the notes. */
static void tune(const char *name, int from, int to, bool menu)
{
    int at = 0;
    for (unsigned i = 0; i < sizeof melody / sizeof *melody; at += melody[i++].steps) {
        const Tone *t = &melody[i];
        if (!t->pitch || at < from * 2 || at >= to * 2)
            continue;
        const uint32_t a = sample_of(at, from), n = sample_of(at + t->steps, from) - a;
        tone(a, n - n / 10, t->pitch, &reed, menu ? 34 : 60, menu ? 60 : 34, 260, 1);
        if (t->seen && !menu)
            tone(a, 9000, t->pitch + 12, &bell, at / 2 >= LEAD_IN + CALM + RUSH ? 30 : 38, 260, 20, 0);
    }
    for (int b = from; b < to && b < BEATS - 3; b++)
        accompany(b, from, menu);
    if (to == BEATS) {
        static const int last[4] = {38, 50, 65, 69};
        const uint32_t a = sample_of(2 * (BEATS - 4), from);
        for (int k = 0; k < 4; k++)
            tone(a, 26000, last[k], &bass, 60, 60, 40, 0);
        drum(a, KICK, 80);
        drum(a, SNARE, 40);
    }
    write_wav(name, sample_of(2 * to, from), 29000, menu ? 0 : 17000);
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: synth <folder>\n");
        return 2;
    }
    folder = argv[1];
    tune("round", 0, BEATS, false);
    tune("menu", LEAD_IN, LEAD_IN + CALM, true);

    glide(0, 1800, 260, 520, 200, 0);
    drum(0, HAT, 60);
    write_wav("bite", 1800, 15000, 0);
    glide(0, 1500, 520, 180, 200, 0);
    glide(1500, 1900, 160, 420, 200, 0);
    write_wav("gulp", 3400, 20000, 0);
    glide(0, 9000, 330, 150, 200, 40);
    glide(0, 9000, 349, 159, 160, 40);
    write_wav("eww", 9000, 17000, 0);
    glide(0, 1600, 500, 1100, 200, 0);
    glide(1600, 5200, 1100, 420, 200, 60);
    write_wav("ow", 6800, 17000, 0);
    glide(0, 9000, 1500, 420, 200, 12);
    write_wav("down", 9000, 12000, 0);
    glide(0, 7000, 420, 1500, 200, 12);
    write_wav("up", 7000, 12000, 0);
    for (int i = 0; i < 40; i++)
        drum((uint32_t)i * 900, SNARE, 60 + i);
    write_wav("roll", 39 * 900 + 3000, 15000, 0);       /* to the end of the last stroke */
    static const int win[7] = {62, 65, 69, 74, 72, 74, 77};
    for (int i = 0; i < 7; i++) {
        const uint32_t a = (uint32_t)(i * 2600 + (i > 4 ? 1500 : 0)), n = i == 6 ? 16000 : 4500;
        tone(a, n, win[i], &chime, 60, 110, 60, 0);
        tone(a, n, win[i] + (i == 6 ? 7 : 12), &chime, 60, 110, 60, 0);
    }
    write_wav("win", 34000, 20000, 0);
    glide(0, 900, 700, 900, 200, 0);
    write_wav("tick", 900, 9000, 0);
    return 0;
}
