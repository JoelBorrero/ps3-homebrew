/* See text.h. */
#include "text.h"

#include <stdlib.h>
#include <string.h>

#include "main.h"

extern const uint8_t font8x8[95][8];    /* engine/src/font8x8.c, from the space on */

static const uint8_t inks[INKS][3] = {{255, 90, 90}, {120, 230, 90}, {110, 170, 255}, {255, 205, 70}, {255, 255, 255}};
static SDL_Texture *fonts[2];           /* small, and twice as large; a letter with its dark edge under the other */

#define EDGED(big) (8 * ((big) + 1) + 2)
#define ADVANCE(big) (7 * ((big) + 1))

static bool dot(int letter, int x, int y, int scale)
{
    return x >= 0 && y >= 0 && x < 8 * scale && y < 8 * scale && font8x8[letter][y / scale] >> (7 - x / scale) & 1;
}

static void make_font(int big)
{
    const int side = EDGED(big);
    uint8_t *px = calloc((size_t)(95 * side * side), 4);
    if (!px)
        fail("no memory for", "the font");
    for (int c = 0; c < 95; c++)
        for (int y = 0; y < side; y++)
            for (int x = 0; x < side; x++) {
                uint8_t *p = px + 4 * ((c * side + y) * side + x);
                if (dot(c, x - 1, y - 1, big + 1))
                    p[0] = p[1] = p[2] = 255;
                for (int i = 0; i < 9; i++)
                    if (dot(c, x - 2 + i % 3, y - 2 + i / 3, big + 1))
                        p[3] = 255;
            }
    fonts[big] = texture(SDL_TEXTUREACCESS_STATIC, side, 95 * side, SDL_BLENDMODE_BLEND);
    SDL_UpdateTexture(fonts[big], NULL, px, side * 4);
    free(px);
}

void text_open(void)
{
    make_font(0);
    make_font(1);
}

int text_width(int big, const char *s)
{
    return (int)strlen(s) * ADVANCE(big);
}

static void letters(int x, int y, int big, int scale, int ink, const char *s)
{
    const int side = EDGED(big);
    SDL_SetTextureColorMod(fonts[big], inks[ink][0], inks[ink][1], inks[ink][2]);
    for (; *s; s++, x += ADVANCE(big) * scale)
        if (*s != ' ')
            SDL_RenderCopy(ren, fonts[big], &(SDL_Rect){0, (*s - ' ') * side, side, side},
                           &(SDL_Rect){x - scale, y - scale, side * scale, side * scale});
}

void text(int x, int y, int big, int ink, const char *s)
{
    letters(x, y, big, 1, ink, s);
}

void centred(int middle, int y, int big, int ink, const char *s)
{
    letters(middle - text_width(big, s) / 2, y, big, 1, ink, s);
}

void huge(int middle, int y, int ink, const char *s)
{
    letters(middle - text_width(1, s), y, 1, 2, ink, s);
}
