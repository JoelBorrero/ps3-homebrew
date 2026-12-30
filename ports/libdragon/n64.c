/* See libdragon.h. */
#include "libdragon.h"

#define DEGREES 57.29577951308232 /* in a radian */

SDL_Renderer *n64_renderer;
const int TRIFMT_TEX;

static color_t fill;
static struct {
    const sprite_t *sprite;
    int s0, t0, w, h;
    bool mirror_s, mirror_t;
} tiles[TILES];

sprite_t *sprite_load(const char *path)
{
    char name[64];
    const char *slash = strrchr(path, '/'), *base = slash ? slash + 1 : path, *dot = strchr(base, '.');
    snprintf(name, sizeof name, "%.*s", dot ? (int)(dot - base) : (int)strlen(base), base);
    size_t size;
    uint8_t *data = n64_read_sprite(name, &size);
    int w = size < 8 ? 0 : data[4] << 8 | data[5], h = size < 8 ? 0 : data[6] << 8 | data[7];
    if (!w || !h || memcmp(data, "RGBA", 4) || size != 8 + (size_t)w * h * 4)
        n64_bad_sprite(name);
    sprite_t *s = calloc(1, sizeof *s);
    uint8_t *solid = malloc((size_t)h);
    SDL_Texture *texture = SDL_CreateTexture(n64_renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
    if (!s || !solid || !texture)
        n64_bad_sprite(name);
    SDL_UpdateTexture(texture, NULL, data + 8, w * 4);
    for (int y = 0; y < h; y++) {
        solid[y] = 1;
        for (int x = 0; x < w; x++)
            if (data[8 + 4 * ((size_t)y * w + x) + 3] != 255)
                solid[y] = 0;
    }
    *s = (sprite_t){.width = w, .height = h, .texture = texture, .solid = solid, .data = data};
    return s;
}

void sprite_free(sprite_t *sprite)
{
    if (!sprite)
        return;
    SDL_DestroyTexture(sprite->texture);
    SDL_free(sprite->data);
    free(sprite->solid);
    free(sprite);
}

/* Rounds down, also left of 0. */
static int whole(float v)
{
    int i = (int)v;
    return i - (v < (float)i);
}

/* Copies a part, in its own size or not. In its own size the rows without a hole are copied as they are: that costs a quarter
 * of blending them. */
static void copy(const sprite_t *s, SDL_Rect from, SDL_Rect to)
{
    if (from.w <= 0 || from.h <= 0 || to.w <= 0 || to.h <= 0 || to.x >= display_get_width() || to.y >= display_get_height() ||
        to.x + to.w <= 0 || to.y + to.h <= 0)
        return;
    if (from.w != to.w || from.h != to.h) {
        SDL_SetTextureBlendMode(s->texture, SDL_BLENDMODE_BLEND);
        SDL_RenderCopy(n64_renderer, s->texture, &from, &to);
        return;
    }
    for (int y = 0, end; y < from.h; y = end) {
        const uint8_t solid = s->solid[from.y + y];
        for (end = y + 1; end < from.h && s->solid[from.y + end] == solid;)
            end++;
        SDL_Rect a = {from.x, from.y + y, from.w, end - y}, b = {to.x, to.y + y, to.w, end - y};
        SDL_SetTextureBlendMode(s->texture, solid ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
        SDL_RenderCopy(n64_renderer, s->texture, &a, &b);
    }
}

void rdpq_sprite_blit(sprite_t *sprite, float x, float y, const rdpq_blitparms_t *parms)
{
    static const rdpq_blitparms_t plain;
    const rdpq_blitparms_t *p = parms ? parms : &plain;
    const float kx = p->scale_x != 0 ? p->scale_x : 1, ky = p->scale_y != 0 ? p->scale_y : 1;
    SDL_Rect from = {p->s0, p->t0, p->width ? p->width : sprite->width - p->s0, p->height ? p->height : sprite->height - p->t0};
    SDL_Rect to = {whole(x - p->cx * kx), whole(y - p->cy * ky), (int)(from.w * kx), (int)(from.h * ky)};
    /* A smaller turn moves the edge of a picture of 32 pixels by less than half of one, and a turned copy costs three times as much. */
    if (fabsf(p->theta) < 1.0f / 32) {
        copy(sprite, from, to);
        return;
    }
    if (to.w <= 0 || to.h <= 0)
        return;
    const SDL_Point centre = {(int)(p->cx * kx), (int)(p->cy * ky)};
    SDL_SetTextureBlendMode(sprite->texture, SDL_BLENDMODE_BLEND);
    SDL_RenderCopyEx(n64_renderer, sprite->texture, &from, &to, p->theta * DEGREES, &centre, SDL_FLIP_NONE);
}

int rdpq_tex_upload_sub(rdpq_tile_t tile, const surface_t *surface, const rdpq_texparms_t *parms, int s0, int t0, int s1, int t1)
{
    tiles[tile].sprite = surface->sprite;
    tiles[tile].s0 = s0;
    tiles[tile].t0 = t0;
    tiles[tile].w = s1 - s0;
    tiles[tile].h = t1 - t0;
    tiles[tile].mirror_s = parms && parms->s.mirror;
    tiles[tile].mirror_t = parms && parms->t.mirror;
    return 0;
}

int rdpq_tex_upload(rdpq_tile_t tile, const surface_t *surface, const rdpq_texparms_t *parms)
{
    return rdpq_tex_upload_sub(tile, surface, parms, 0, 0, surface->sprite->width, surface->sprite->height);
}

int rdpq_sprite_upload(rdpq_tile_t tile, sprite_t *sprite, const rdpq_texparms_t *parms)
{
    const surface_t surface = {sprite};
    return rdpq_tex_upload(tile, &surface, parms);
}

const sprite_t *n64_tile_sprite(rdpq_tile_t tile)
{
    return tiles[tile].sprite;
}

/* Where texel v of a repeated side of n texels is (*at), and how many texels follow it in the same direction there. A mirrored
 * side goes texel by texel, which is slow: the games draw such tiles once, into a picture that they keep. */
static int side(int v, int n, bool mirror, int *at)
{
    const int turn = v >= 0 ? v / n : -((n - 1 - v) / n), rest = v - turn * n;
    *at = mirror && turn & 1 ? n - 1 - rest : rest;
    return mirror ? 1 : n - rest;
}

void rdpq_texture_rectangle(rdpq_tile_t tile, float x0, float y0, float x1, float y1, float s, float t)
{
    const int right = whole(x1), bottom = whole(y1);
    for (int y = whole(y0), v = (int)t - tiles[tile].t0, h; y < bottom; y += h, v += h) {
        int row;
        h = side(v, tiles[tile].h, tiles[tile].mirror_t, &row);
        h = h > bottom - y ? bottom - y : h;
        for (int x = whole(x0), u = (int)s - tiles[tile].s0, w; x < right; x += w, u += w) {
            int column;
            w = side(u, tiles[tile].w, tiles[tile].mirror_s, &column);
            w = w > right - x ? right - x : w;
            copy(tiles[tile].sprite, (SDL_Rect){tiles[tile].s0 + column, tiles[tile].t0 + row, w, h}, (SDL_Rect){x, y, w, h});
        }
    }
}

void rdpq_set_mode_fill(color_t color)
{
    fill = color;
}

void rdpq_fill_rectangle(float x0, float y0, float x1, float y1)
{
    const SDL_Rect r = {(int)x0, (int)y0, (int)x1 - (int)x0, (int)y1 - (int)y0};
    SDL_SetRenderDrawBlendMode(n64_renderer, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(n64_renderer, fill.r, fill.g, fill.b, 255);
    SDL_RenderFillRect(n64_renderer, &r);
}
