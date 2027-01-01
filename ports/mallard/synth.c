/* Makes the game's three tunes and nine sounds (ticket 063), written for this project. The instruments, the drums and the files are
 * Hydra Harmonics' (ports/hydra/synth.c), included as they are; the tune and the sounds are Mallard's. It runs on the machine that
 * builds: make-files.sh. It works with whole numbers only, so that every machine makes the same bytes.
 *   synth <folder>: writes <name>.wav, 22,050 Hz, mono, 16 bits, little-endian */
#define main hydra_synth_main
#include "../hydra/synth.c"
#undef main

/* ---- the tune: 24 bars in G, four beats each. A waddle (8), the same with another end (8), a middle part (8) */

typedef struct { uint8_t pitch, halves; } Note;     /* 0: a rest. Its length in half beats */
static const Note song[] = {
    {67, 2}, {0, 1}, {67, 1}, {71, 2}, {74, 2},
    {76, 3}, {74, 1}, {72, 2}, {0, 2},
    {69, 2}, {0, 1}, {69, 1}, {72, 2}, {74, 2},
    {71, 3}, {69, 1}, {67, 2}, {0, 2},
    {76, 2}, {79, 1}, {76, 1}, {71, 2}, {76, 2},
    {72, 1}, {76, 1}, {79, 2}, {76, 2}, {72, 2},
    {69, 1}, {72, 1}, {76, 2}, {74, 1}, {72, 1}, {69, 2},
    {74, 3}, {0, 1}, {62, 2}, {66, 2},

    {67, 2}, {0, 1}, {67, 1}, {71, 2}, {74, 2},
    {76, 3}, {74, 1}, {72, 2}, {0, 2},
    {69, 2}, {0, 1}, {72, 1}, {78, 2}, {74, 2},
    {79, 3}, {78, 1}, {74, 2}, {0, 2},
    {76, 1}, {79, 1}, {83, 2}, {81, 1}, {79, 1}, {76, 2},
    {72, 2}, {76, 1}, {79, 1}, {76, 2}, {72, 2},
    {69, 1}, {72, 1}, {74, 2}, {78, 1}, {76, 1}, {74, 2},
    {67, 2}, {71, 1}, {74, 1}, {79, 2}, {0, 2},

    {64, 2}, {67, 2}, {71, 3}, {67, 1},
    {66, 2}, {71, 2}, {74, 3}, {71, 1},
    {72, 2}, {76, 1}, {74, 1}, {72, 1}, {71, 1}, {69, 2},
    {74, 2}, {0, 1}, {69, 1}, {74, 2}, {78, 2},
    {79, 3}, {78, 1}, {76, 2}, {71, 2},
    {72, 2}, {69, 2}, {76, 2}, {72, 2},
    {74, 1}, {0, 1}, {74, 1}, {0, 1}, {76, 1}, {78, 1}, {79, 1}, {81, 1},
    {78, 2}, {74, 2}, {69, 2}, {0, 2}};

/* A bar's chord: its lowest note, and 0 minor, 1 major, 2 with a seventh. */
static const Chord bars[24] = {
    {43, 1}, {48, 1}, {50, 2}, {43, 1}, {40, 0}, {48, 1}, {45, 0}, {50, 2},
    {43, 1}, {48, 1}, {50, 2}, {43, 1}, {40, 0}, {48, 1}, {50, 2}, {43, 1},
    {40, 0}, {47, 0}, {45, 0}, {50, 2}, {40, 0}, {45, 0}, {50, 2}, {50, 2}};

#define IN_BAR 4                /* in a bar */
#define HALVES (2 * IN_BAR)
#define QUICK 10000             /* samples of a beat: a shorter one gets more drums */

/* A way to play it. */
typedef struct {
    const char *name;
    int beat;                   /* samples */
    int up;                     /* half tones */
    bool menu;                  /* softly, and without drums */
    int from, to;               /* bars */
} Way;

/* The sample at which this half beat of the song starts. */
static uint32_t place(const Way *w, int half)
{
    return (uint32_t)(half - HALVES * w->from) * (uint32_t)w->beat / 2;
}

static void play_melody(const Way *w)
{
    int at = 0;
    for (size_t i = 0; i < sizeof song / sizeof *song; at += song[i++].halves) {
        if (!song[i].pitch || at < HALVES * w->from || at >= HALVES * w->to)
            continue;
        const uint32_t n = (uint32_t)w->beat / 2 * song[i].halves;
        const int pitch = song[i].pitch + w->up;
        if (w->menu) {
            tone(place(w, at), n - n / 8, pitch, &soft_chord, 60, 90, 200, 1);
        } else {
            tone(place(w, at), n - n / 8, pitch, &reed, 52, 44, 200, 1);
            tone(place(w, at), 5000, pitch + 12, &bell, 16, 300, 20, 0);
        }
    }
}

static void play_band(const Way *w)
{
    static const int third[3] = {3, 4, 4}, fifth[3] = {7, 7, 10};
    const uint32_t half = (uint32_t)w->beat / 2;
    const bool fast = w->beat < QUICK;
    for (int b = IN_BAR * w->from; b < IN_BAR * w->to; b++) {
        const Chord *c = &bars[b / IN_BAR];
        const bool second = b & 1;
        const uint32_t on = place(w, 2 * b), off = on + half;
        int low = c->root - (second ? 5 : 0) + w->up;
        if (low < 33)
            low += 12;
        if (!second || fast)
            tone(on, half * 3 / 2, low, &bass, w->menu ? 56 : 84, 150, 60, 0);
        const int chord[3] = {c->root + 12, c->root + 12 + third[c->kind], c->root + 12 + fifth[c->kind]};
        for (int k = 0; k < 3; k++)
            tone(off, half * 3 / 5, chord[k] + w->up, &soft_chord, w->menu ? 12 : 17, 180, 100, 0);
        if (w->menu) {
            drum(off, HAT, 10);
            continue;
        }
        drum(on, second ? SNARE : KICK, second ? 40 : 90);
        drum(off, HAT, 30);
        if (fast) {
            drum(on, HAT, 26);
            drum(off, SNARE, 18);
        }
        if (b % 16 == 15) {
            drum(off, SNARE, 40);
            drum(off + half / 2, SNARE, 46);
        }
    }
}

static void make_tune(const Way *w)
{
    play_melody(w);
    play_band(w);
    write_wav(w->name, place(w, HALVES * w->to), 29000, w->menu ? 0 : 17000);
}

/* ---- the sounds */

/* A reed that rattles, from one height to another, in Hz. */
static void quack(uint32_t at, uint32_t n, int from, int to, int level)
{
    uint32_t phase = 0;
    for (uint32_t i = 0; i < n; i++) {
        const int hz = from + (int)((int64_t)(to - from) * i / n);
        int64_t s = (wave(&reed, phase) + wave(&reed, phase * 3) / 2) * level / 256;
        s = s * (160 + 96 * (i / 180 & 1)) / 256;
        if (i < 120)
            s = s * i / 120;
        if (n - i < 700)
            s = s * (n - i) / 700;
        mix[at + i] += (int32_t)s;
        phase += (uint32_t)hz * HZ;
    }
}

/* Noise that grows and fades. */
static void breath(uint32_t n)
{
    for (uint32_t i = 0; i < n; i++)
        mix[i] += (int32_t)((int64_t)noise() * (i < n / 2 ? i : n - i) / n);
}

static void make_sounds(void)
{
    breath(1800);
    write_wav("swing", 1800, 6000, 0);

    drum(0, KICK, 200);
    drum(0, SNARE, 120);
    write_wav("hit", 3600, 15000, 0);

    drum(0, SNARE, 200);
    glide(600, 2600, 700, 180, 200, 0);
    tone(1500, 5000, 79, &chime, 70, 160, 40, 0);
    tone(3200, 7000, 84, &chime, 70, 160, 40, 0);
    write_wav("down", 10500, 17000, 0);

    quack(0, 2600, 430, 300, 200);
    quack(3200, 3600, 400, 250, 220);
    write_wav("quack", 6900, 15000, 0);

    tone(0, 5000, 67, &chime, 100, 130, 40, 0);
    write_wav("count", 5000, 15000, 0);

    tone(0, 11000, 79, &chime, 100, 90, 40, 0);
    tone(0, 11000, 74, &chime, 60, 90, 40, 0);
    write_wav("go", 11000, 17000, 0);

    quack(0, 9000, 300, 290, 200);
    quack(0, 9000, 380, 366, 160);
    write_wav("stop", 9000, 17000, 0);

    static const int win[6] = {67, 71, 74, 79, 78, 79};
    for (int i = 0; i < 6; i++) {
        const uint32_t at = (uint32_t)(i * 2700 + (i > 3 ? 1400 : 0)), n = i == 5 ? 15000 : 4600;
        tone(at, n, win[i], &chime, 60, 110, 60, 0);
        tone(at, n, win[i] - (i == 5 ? 8 : 12), &chime, 60, 110, 60, 0);
    }
    write_wav("win", 32000, 20000, 0);

    glide(0, 900, 700, 900, 200, 0);
    write_wav("tick", 900, 9000, 0);
}

int main(int argc, char **argv)
{
    static const Way ways[3] = {
        {"round", 11484, 0, false, 0, 24},      /* 115 beats a minute, 50.0 s: main.c starts it at GO */
        {"last", 9187, 2, false, 16, 22},       /* 144 beats, a tone higher, 10.0 s: the round's end */
        {"menu", 14700, -5, true, 0, 16}};      /* 90 beats, 42.7 s */
    if (argc != 2) {
        fputs("usage: synth <folder>\n", stderr);
        return 2;
    }
    folder = argv[1];
    for (int i = 0; i < 3; i++)
        make_tune(&ways[i]);
    make_sounds();
    return 0;
}
