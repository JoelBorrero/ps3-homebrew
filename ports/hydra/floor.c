/* The floor's boards (ticket 060): the one use upstream's ui.c makes of rdpq_triangle, and all that this one can do. A triangle has
 * its tip at v1, far above the floor, and a level lower side from v2 to v3; the hills hide all of it but the rows from FLOOR_TOP on.
 * Its texture is a soft change of colour from row to row, so each row is drawn in one colour. */
#include "port.h"

#define FLOOR_TOP 210

void rdpq_triangle(const int *format, const float *v1, const float *v2, const float *v3)
{
    (void)format;
    const sprite_t *texture = n64_tile_sprite(TILE2);
    SDL_SetRenderDrawBlendMode(n64_renderer, SDL_BLENDMODE_NONE);
    for (int y = FLOOR_TOP; y < (int)v2[1]; y++) {
        const float part = ((float)y - v1[1]) / (v2[1] - v1[1]);
        const int left = (int)floorf(v1[0] + (v2[0] - v1[0]) * part), right = (int)floorf(v1[0] + (v3[0] - v1[0]) * part);
        const int x0 = left < 0 ? 0 : left, x1 = right > display_get_width() ? display_get_width() : right;
        const SDL_Rect row = {x0, y, x1 - x0, 1};
        const int texel = (int)(v1[3] + (v2[3] - v1[3]) * part);
        const uint8_t *c = texture->data + 8 + 4 * texture->width * (texel < 0 ? 0 : texel % texture->height);
        SDL_SetRenderDrawColor(n64_renderer, c[0], c[1], c[2], 255);
        if (x1 > x0)
            SDL_RenderFillRect(n64_renderer, &row);
    }
}
