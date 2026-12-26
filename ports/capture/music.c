/* Makes a tune's file for Capture the Flag (ticket 056): plays a tracker module once with libxm (third_party/capture,
 * WTFPL), 22,050 Hz, both sides mixed to one, its loudest sample at 0.9 of the largest number, in adpcm.h's form. It runs on
 * the machine that builds; make-music.sh compiles it, with the options that decide the bytes.
 *   music <in.xm> <beats a minute, or 0 for the tune's own> <out.adp> */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "adpcm.h"
#include "xm.h"

#define RATE 22050
#define LONGEST (RATE * 600u)
#define XM_BPM 78               /* where a module's file has its beats a minute, 16 bits, little-endian */

static char module[1 << 20];
static float sound[LONGEST];

static int stop(const char *what, const char *name)
{
    fprintf(stderr, "music: %s %s\n", what, name);
    return 1;
}

int main(int argc, char **argv)
{
    if (argc != 4)
        return stop("usage:", "music <in.xm> <beats a minute, or 0> <out.adp>");
    FILE *f = fopen(argv[1], "rb");
    size_t size = f ? fread(module, 1, sizeof module, f) : 0;
    if (f)
        fclose(f);
    if (size <= XM_BPM + 1 || size == sizeof module)
        return stop("cannot read", argv[1]);
    int bpm = atoi(argv[2]);
    if (bpm) {
        module[XM_BPM] = (char)(bpm & 255);
        module[XM_BPM + 1] = (char)(bpm >> 8);
    }
    xm_prescan_data_t *scan = malloc(XM_PRESCAN_DATA_SIZE);
    if (!scan || !xm_prescan_module(module, (uint32_t)size, scan))
        return stop("not a module:", argv[1]);
    char *room = malloc(xm_size_for_context(scan));
    if (!room)
        return stop("no memory for", argv[1]);
    xm_context_t *xm = xm_create_context(room, scan, module, (uint32_t)size);
    xm_set_sample_rate(xm, RATE);

    uint32_t count = 0;
    float peak = 0;
    for (;;) {
        float lr[2];
        xm_generate_samples(xm, lr, 1);
        if (xm_get_loop_count(xm))      /* that sample is the first of the second time */
            break;
        if (count == LONGEST)
            return stop("longer than 10 minutes:", argv[1]);
        float v = (lr[0] + lr[1]) * .5f;
        if (fabsf(v) > peak)
            peak = fabsf(v);
        sound[count++] = v;
    }
    count &= ~1u;                       /* two samples in a byte */
    if (!count || peak == 0)
        return stop("no sound in", argv[1]);

    uint8_t *codes = calloc(1, count / 2);
    if (!codes)
        return stop("no memory for", argv[3]);
    const float gain = 32767 * .9f / peak;
    Adpcm a = {0};
    for (uint32_t i = 0; i < count; i++) {
        int d = (int16_t)(sound[i] * gain) - a.value, code = d < 0 ? 8 : 0, step = adpcm_step(a.index);
        d = abs(d);
        for (int bit = 4; bit; bit >>= 1, step >>= 1)
            if (d >= step) {
                code |= bit;
                d -= step;
            }
        codes[i / 2] |= (uint8_t)(code << (i & 1) * 4);
        adpcm_decode(&a, code);
    }
    const uint8_t head[ADPCM_HEAD] = {'M', 'U', 'S', 'C', (uint8_t)count, (uint8_t)(count >> 8), (uint8_t)(count >> 16),
                                      (uint8_t)(count >> 24)};
    f = fopen(argv[3], "wb");
    if (!f || fwrite(head, 1, sizeof head, f) != sizeof head || fwrite(codes, 1, count / 2, f) != count / 2 || fclose(f))
        return stop("cannot write", argv[3]);
    return 0;
}
